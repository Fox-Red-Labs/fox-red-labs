/* st_vctrl.c: a virtual STM32WB radio core on TI's BLE stack.
 *
 * ST's BLE applications call aci_* and hci_* functions that ST's own ble_*_aci.c turns into command bytes (opcode, parameters),
 * and read answers and events in ST's layout. st_tl.c carries those bytes here. This file runs each command on TI's host stack
 * (GAP, GATT, GATTServApp, BLEAppUtil) and answers in ST's layout: a Command Complete with the return parameters, and the events
 * ST's svc_ctl.c and app_ble.c wait for (connection complete, disconnection complete, attribute modified ...).
 *
 * ST numbers attributes itself (a service handle, a characteristic declaration handle, value = declaration + 1, client
 * characteristic configuration = declaration + 2). TI's GATTServApp builds one table per service and numbers it on its own. This file
 * keeps ST's numbers for everything ST's code sees and maps them to TI's tables, so ST's "handle + offset" arithmetic works.
 *
 * Runs in TI's BLE task (BLEAppUtil_invokeFunction). TI headers only; ST's types come from ble_types.h (pure declarations). */
#include <string.h>
#ifdef ST_VC_HOST_TEST                       /* test/vctrl_host.c: the same file on the Mac against a recording stand-in for TI's calls */
#include "test/ti_stub.h"
#else
#include "ti/ble/app_util/framework/bleapputil_api.h"
#include "ti/ble/stack_util/icall/app/icall.h"
#include "ti/ble/stack_util/icall/app/icall_ble_api.h"
#endif
#ifndef ST_VC_HOST_TEST
#include <ti/display/DisplayUart2.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <ti/drivers/Power.h>
#endif
#include "st_opcodes.h"
#include "st_vc.h"

/* ---- ST's wire layouts used here (see ble_types.h / ble_events.h in ST's middleware; offsets checked against them in st_vctrl_check.c) ---- */
#define ST_OK 0x00u
#define ST_ERR_UNKNOWN_CMD 0x01u
#define ST_ERR_INVALID 0x12u
#define ST_ERR_NOMEM 0x07u
#define ST_ERR_UNSUPPORTED 0x11u
#define ST_EVT_DISCONN 0x05u
#define ST_EVT_LE_META 0x3Eu
#define ST_EVT_VENDOR 0xFFu
#define ST_SUB_CONN_COMPLETE 0x01u
#define ST_SUB_CONN_UPDATE 0x03u
#define ST_VS_GATT_ATTR_MODIFIED 0x0C01u
#define ST_VS_GATT_WRITE_PERMIT_REQ 0x0C13u
#define ST_VS_GAP_PAIRING_COMPLETE 0x0401u
#define ST_VS_GAP_PASS_KEY_REQ 0x0402u
#define ST_VS_ATT_EXCHANGE_MTU_RESP 0x0C03u
#define ST_VS_L2CAP_CONN_UPDATE_RESP 0x0800u

#ifdef ST_VC_HOST_TEST
#define EV_STATIC                       /* the host test calls the event translators directly */
#else
#define EV_STATIC static
#endif
#define MAX_SVC 3u
#ifndef ST_MAX_CHR
#define ST_MAX_CHR 8u    /* ST's p2pServer adds 3 characteristics, its heart rate service 3; the table is static RAM */
#endif
#define MAX_CHR ST_MAX_CHR
#define GAP_SVC_HANDLE 0x0001u
#define GAP_NAME_DECL 0x0002u
#define GAP_APPEAR_DECL 0x0005u
#define FIRST_HANDLE 0x0010u

static inline uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

typedef struct {
    uint16_t stHandle;                 /* ST's service handle */
    uint8_t uuid[ATT_UUID_SIZE];       /* 128-bit form */
    uint8_t uuidLen;                   /* 2 or 16 on the wire */
    gattAttribute_t *tbl;
    uint16_t nAttr;
    uint8_t registered;
    gattAttrType_t decl;
    uint8_t first, count;              /* characteristic range in chr[] */
} Svc;

typedef struct {
    uint8_t svc;
    uint16_t stDecl;                   /* ST's declaration handle (value = +1, CCCD = +2) */
    uint8_t uuid[ATT_UUID_SIZE];
    uint8_t uuidLen;
    uint8_t props, evtMask, perms;
    uint16_t cap, len;
    uint8_t *val;
    gattCharCfg_t *cfg;                /* per-connection client configuration (notify/indicate) */
    uint16_t valIdx, cccdIdx;          /* indices into the service's TI table */
    uint8_t isVar;
} Chr;

static Svc svc[MAX_SVC];
static Chr chr[MAX_CHR];
static uint8_t nSvc, nChr;
static uint16_t nextHandle = FIRST_HANDLE;
static const uint8_t uuidBase[12] = { 0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00 };
static uint8_t stackUp, devAddr[6];
static uint16_t curConn = LINKDB_CONNHANDLE_INVALID;
uint32_t StVc_cnt[8];                       /* counters a debugger can read in any build: commands in, run, answered, answer failure code, events dropped, unknown commands, last opcode */
#define cmdCount StVc_cnt[0]
#define runCount StVc_cnt[1]
#define ansCount StVc_cnt[2]
#define ansFail StVc_cnt[3]
#define droppedEvents StVc_cnt[4]
#define unknownCmds StVc_cnt[5]
#define lastOp StVc_cnt[6]

/* ---- advertising ---- */
static uint8_t advType, advHandle, advExists, advRunning, ownAddrType;
static uint16_t advMin = 160, advMax = 160;
static uint8_t nameAd[32], nameAdLen, uuidAd[32], uuidAdLen, userAd[31], userAdLen, connRangeAd[6], connRangeLen;
static uint8_t advBuf[31], advLen, srBuf[31], srLen;
static GapAdv_params_t advParams;

/* ---- helpers to answer ---- */
static void answer(uint16_t op, uint8_t status, const uint8_t *r, uint8_t rlen)
{
    uint8_t b[16];
    if (rlen > 15u) rlen = 15u;
    b[0] = status;
    if (rlen) memcpy(&b[1], r, rlen);
    ansCount++;
    StCon_line("answer opcode/status/rlen", op, status, rlen);
    { int rc = StTl_CmdComplete(op, b, (uint8_t)(1u + rlen)); if (rc) ansFail = (uint32_t)(-rc); }
}
static uint8_t sc[96];                 /* one event is built at a time, in TI's BLE task */
static void ev(uint8_t code, const uint8_t *p, uint8_t n) { if (StTl_BleEvent(code, p, n)) droppedEvents++; }
/* vendor event: sc[0..1] is the event code, the caller has put the parameters at sc[2..] */
static void evVsBuilt(uint16_t ecode, uint8_t n)
{
    put16(sc, ecode);
    ev(ST_EVT_VENDOR, sc, (uint8_t)(n + 2u));
}

#if defined(ST_CONSOLE) && !defined(ST_VC_HOST_TEST)
extern DisplayUart2_Object displayUart2Object;        /* the example's display UART, opened by TI's menu module */
static SemaphoreHandle_t conMtx;                       /* one line at a time: the BLE task, ST's task and the test timer all write */
static StaticSemaphore_t conMtxBuf;
void StCon_write(const char *s, uint32_t n)
{
    if (!displayUart2Object.hUart) return;
    if (!conMtx) { taskENTER_CRITICAL(); if (!conMtx) conMtx = xSemaphoreCreateMutexStatic(&conMtxBuf); taskEXIT_CRITICAL(); }
    xSemaphoreTake(conMtx, portMAX_DELAY);
    UART2_write(displayUart2Object.hUart, s, n, NULL);
    xSemaphoreGive(conMtx);
}
#else
void StCon_write(const char *s, uint32_t n) { (void)s; (void)n; }
#endif

void StVc_stats(uint32_t v[8])
{
#ifndef ST_VC_HOST_TEST
    ICall_heapStats_t s;
    ICall_getHeapStats(&s);
    v[0] = s.totalSize; v[1] = s.totalFreeSize; v[2] = s.largestFreeSize;
#else
    v[0] = v[1] = v[2] = 0;
#endif
    v[6] = runCount; v[7] = ansCount | (ansFail << 16);
    v[3] = cmdCount; v[4] = droppedEvents; v[5] = unknownCmds | (lastOp << 16);
}

void StVc_getAddr(uint8_t a[6])
{
    memcpy(a, devAddr, 6);
}

/* ---- GATT: ST's characteristic model on TI's attribute tables ---- */
static Chr *chrByStHandle(uint16_t h) { for (uint8_t i = 0; i < nChr; i++) if (chr[i].stDecl == h) return &chr[i]; return NULL; }

static bStatus_t readCB(uint16_t connHandle, gattAttribute_t *pAttr, uint8_t *pValue, uint16_t *pLen, uint16_t offset, uint16_t maxLen, uint8_t method)
{
    (void)connHandle; (void)method;
    for (uint8_t i = 0; i < nChr; i++) {
        Chr *c = &chr[i];
        if (pAttr->pValue == c->val) {
            if (offset > c->len) return ATT_ERR_INVALID_OFFSET;
            *pLen = (uint16_t)((maxLen < (uint16_t)(c->len - offset)) ? maxLen : (c->len - offset));
            memcpy(pValue, c->val + offset, *pLen);
            return SUCCESS;
        }
    }
    return ATT_ERR_ATTR_NOT_FOUND;
}

static void sendAttrModified(uint16_t conn, uint16_t attrHandle, uint16_t off, const uint8_t *d, uint16_t n)
{
    uint8_t *b = &sc[2];
    if (n > 80u) n = 80u;
    put16(&b[0], conn); put16(&b[2], attrHandle); put16(&b[4], off); put16(&b[6], n);
    memcpy(&b[8], d, n);
    StCon_line("attr_modified handle/len/first_byte", attrHandle, n, n ? d[0] : 0);
    evVsBuilt(ST_VS_GATT_ATTR_MODIFIED, (uint8_t)(8u + n));
}

static void sendWritePermitReq(uint16_t conn, uint16_t attrHandle, const uint8_t *d, uint16_t n)    /* ACI_GATT_WRITE_PERMIT_REQ: Connection_Handle, Attribute_Handle, Data_Length, Data */
{
    uint8_t *b = &sc[2];
    if (n > 80u) n = 80u;
    put16(&b[0], conn); put16(&b[2], attrHandle); b[4] = (uint8_t)n;
    memcpy(&b[5], d, n);
    StCon_line("write_permit_req handle/len/first_byte", attrHandle, n, n ? d[0] : 0);
    evVsBuilt(ST_VS_GATT_WRITE_PERMIT_REQ, (uint8_t)(5u + n));
}

static bStatus_t writeCB(uint16_t connHandle, gattAttribute_t *pAttr, uint8_t *pValue, uint16_t len, uint16_t offset, uint8_t method)
{
    (void)method;
    for (uint8_t i = 0; i < nChr; i++) {
        Chr *c = &chr[i];
        Svc *s = &svc[c->svc];
        if (pAttr == &s->tbl[c->cccdIdx] && c->cfg) {
            uint16_t allowed = (c->props & GATT_PROP_NOTIFY ? GATT_CLIENT_CFG_NOTIFY : 0) | (c->props & GATT_PROP_INDICATE ? GATT_CLIENT_CFG_INDICATE : 0);
            bStatus_t st = GATTServApp_ProcessCCCWriteReq(connHandle, pAttr, pValue, len, offset, allowed);
            if (st == SUCCESS) sendAttrModified(connHandle, (uint16_t)(c->stDecl + 2u), 0, pValue, len);   /* ST's stack reports every client configuration write, whatever the characteristic's event mask: ST's heart rate service waits for it with mask 0 */
            return st;
        }
        if (pAttr->pValue == c->val) {
            if (offset + len > c->cap) return ATT_ERR_INVALID_VALUE_SIZE;
            memcpy(c->val + offset, pValue, len);
            if (c->isVar || offset + len > c->len) c->len = (uint16_t)(offset + len);
            if (c->evtMask & 2u) sendWritePermitReq(connHandle, (uint16_t)(c->stDecl + 1u), pValue, len);   /* GATT_NOTIFY_WRITE_REQ_AND_WAIT_FOR_APPL_RESP: the write is accepted here and ST's application is told; its aci_gatt_permit_write answer cannot veto it (API-MAP.md) */
            else if (c->evtMask & 1u) sendAttrModified(connHandle, (uint16_t)(c->stDecl + 1u), offset, pValue, len);
            return SUCCESS;
        }
    }
    return ATT_ERR_ATTR_NOT_FOUND;
}
static const gattServiceCBs_t stCBs = { readCB, writeCB, NULL };

/* gattAttribute_t has const members: build one aside and copy it in */
static void setAttr(gattAttribute_t *dst, uint8_t tlen, const uint8_t *uuid, uint8_t perm, uint8_t *pv)
{
    gattAttribute_t t = { { tlen, uuid }, perm, 0, pv };
    memcpy(dst, &t, sizeof(t));
}

/* Build and register the TI table of every complete service. ST adds characteristics one call at a time; TI wants the table whole, so this runs
 * when the application first needs the GATT database on the air (advertising start). */
static uint8_t commitServices(void)
{
    for (uint8_t si = 0; si < nSvc; si++) {
        Svc *s = &svc[si];
        if (s->registered) continue;
        uint16_t n = 1;
        for (uint8_t k = 0; k < s->count; k++) { Chr *c = &chr[s->first + k]; n = (uint16_t)(n + 2u + ((c->props & (GATT_PROP_NOTIFY | GATT_PROP_INDICATE)) ? 1u : 0u)); }
        s->tbl = (gattAttribute_t *)ICall_malloc(sizeof(gattAttribute_t) * n);
        if (!s->tbl) return ST_ERR_NOMEM;
        memset(s->tbl, 0, sizeof(gattAttribute_t) * n);
        s->decl.len = s->uuidLen; s->decl.uuid = s->uuid;
        uint16_t i = 0;
        setAttr(&s->tbl[i++], ATT_BT_UUID_SIZE, primaryServiceUUID, GATT_PERMIT_READ, (uint8_t *)&s->decl);
        for (uint8_t k = 0; k < s->count; k++) {
            Chr *c = &chr[s->first + k];
            setAttr(&s->tbl[i++], ATT_BT_UUID_SIZE, characterUUID, GATT_PERMIT_READ, &c->props);
            uint8_t perm = 0;
            if (c->props & GATT_PROP_READ) perm |= GATT_PERMIT_READ;
            if (c->props & (GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP)) perm |= GATT_PERMIT_WRITE;
            if (c->perms & 0x04u) perm |= GATT_PERMIT_AUTHEN_READ;        /* ST: ATTR_PERMISSION_AUTHEN_READ (bit 2) */
            if (c->perms & 0x08u) perm |= GATT_PERMIT_AUTHEN_WRITE;
            if (c->perms & 0x10u) perm |= GATT_PERMIT_ENCRYPT_READ;
            if (c->perms & 0x20u) perm |= GATT_PERMIT_ENCRYPT_WRITE;
            c->valIdx = i;
            setAttr(&s->tbl[i++], c->uuidLen, c->uuid, perm, c->val);
            if (c->props & (GATT_PROP_NOTIFY | GATT_PROP_INDICATE)) {
                c->cfg = (gattCharCfg_t *)ICall_malloc(sizeof(gattCharCfg_t) * MAX_NUM_BLE_CONNS);
                if (!c->cfg) return ST_ERR_NOMEM;
                GATTServApp_InitCharCfg(LINKDB_CONNHANDLE_INVALID, c->cfg);
                c->cccdIdx = i;
                setAttr(&s->tbl[i++], ATT_BT_UUID_SIZE, clientCharCfgUUID, GATT_PERMIT_READ | GATT_PERMIT_WRITE, (uint8_t *)&c->cfg);
            }
        }
        s->nAttr = n;
        if (GATTServApp_RegisterService(s->tbl, n, GATT_MAX_ENCRYPT_KEY_SIZE, &stCBs) != SUCCESS) return ST_ERR_INVALID;
        s->registered = 1;
    }
    return ST_OK;
}

static uint8_t doAddService(const uint8_t *p, uint8_t n, uint8_t *r, uint8_t *rlen)
{
    if (n < 4 || nSvc >= MAX_SVC) return ST_ERR_NOMEM;
    Svc *s = &svc[nSvc];
    memset(s, 0, sizeof(*s));
    uint8_t t = p[0];
    uint8_t ul = (t == 2) ? 16u : 2u;
    if (n < 1u + ul + 2u) return ST_ERR_INVALID;
    uint8_t tmp[16];
    memcpy(tmp, &p[1], ul);
    if (t == 1) { s->uuid[0] = tmp[0]; s->uuid[1] = tmp[1]; s->uuidLen = 2; } else { memcpy(s->uuid, tmp, 16); s->uuidLen = 16; }
    s->stHandle = nextHandle++;
    s->first = nChr; s->count = 0;
    put16(r, s->stHandle); *rlen = 2;
    nSvc++;
    return ST_OK;
}

static uint8_t doAddChar(const uint8_t *p, uint8_t n, uint8_t *r, uint8_t *rlen)
{
    if (n < 4) return ST_ERR_INVALID;
    uint16_t sh = le16(p);
    Svc *s = NULL; uint8_t si = 0;
    for (uint8_t i = 0; i < nSvc; i++) if (svc[i].stHandle == sh) { s = &svc[i]; si = i; }
    if (!s || si != (uint8_t)(nSvc - 1u) || nChr >= MAX_CHR) return ST_ERR_INVALID;     /* characteristics join the newest service, as ST's applications add them */
    uint8_t t = p[2], ul = (t == 2) ? 16u : 2u;
    if (n < 3u + ul + 7u) return ST_ERR_INVALID;
    Chr *c = &chr[nChr];
    memset(c, 0, sizeof(*c));
    c->svc = si;
    if (t == 1) { c->uuid[0] = p[3]; c->uuid[1] = p[4]; c->uuidLen = 2; } else { memcpy(c->uuid, &p[3], 16); c->uuidLen = 16; }
    const uint8_t *q = &p[3u + ul];
    c->cap = le16(q); c->props = q[2]; c->perms = q[3]; c->evtMask = q[4]; c->isVar = q[6];
    StCon_line("add_char nChr/cap/props", nChr, c->cap, c->props);
    if (c->cap == 0 || c->cap > 244u) return ST_ERR_INVALID;
    c->val = (uint8_t *)ICall_malloc(c->cap);
    if (!c->val) return ST_ERR_NOMEM;
    StCon_line("add_char malloc ok", (uint32_t)(uintptr_t)c->val, 0, 0);
    memset(c->val, 0, c->cap);
    c->len = c->isVar ? 0 : c->cap;
    c->stDecl = nextHandle;
    nextHandle = (uint16_t)(nextHandle + 2u + ((c->props & (GATT_PROP_NOTIFY | GATT_PROP_INDICATE)) ? 1u : 0u));
    s->count++; nChr++;
    put16(r, c->stDecl); *rlen = 2;
    return ST_OK;
}

static uint8_t doUpdateChar(const uint8_t *p, uint8_t n)
{
    if (n < 6) return ST_ERR_INVALID;
    uint16_t sh = le16(p), ch = le16(p + 2);
    uint8_t off = p[4], len = p[5];
    if (n < 6u + len) return ST_ERR_INVALID;
    if (sh == GAP_SVC_HANDLE) {                                    /* ST's GAP service: device name and appearance live in TI's GGS */
        if (ch == GAP_NAME_DECL) return GGS_SetParameter(GGS_DEVICE_NAME_ATT, len, (void *)&p[6]) == SUCCESS ? ST_OK : ST_ERR_INVALID;
        if (ch == GAP_APPEAR_DECL && len == 2) { uint16_t ap = le16(&p[6]); return GGS_SetParameter(GGS_APPEARANCE_ATT, 2, &ap) == SUCCESS ? ST_OK : ST_ERR_INVALID; }   /* a 16-bit read of an odd address is a hard fault on the Cortex-M0+: copy first */
        return ST_OK;
    }
    Chr *c = chrByStHandle(ch);
    if (!c || (uint16_t)(off + len) > c->cap) return ST_ERR_INVALID;
    memcpy(c->val + off, &p[6], len);
    if (c->isVar || (uint16_t)(off + len) > c->len) c->len = (uint16_t)(off + len);
    if (c->cfg && svc[c->svc].registered)            /* ST sends the notification or indication itself when the client enabled it */
        GATTServApp_ProcessCharCfg(c->cfg, c->val, FALSE, svc[c->svc].tbl, svc[c->svc].nAttr, INVALID_TASK_ID, readCB);
    return ST_OK;
}

/* ---- advertising ---- */
static void composeAdv(void)
{
    uint8_t u = 0;
    advLen = 0; srLen = 0;
    advBuf[advLen++] = 2; advBuf[advLen++] = 0x01; advBuf[advLen++] = 0x06;      /* flags: LE general discoverable, no BR/EDR, as ST's stack adds */
    if (nameAdLen && advLen + nameAdLen <= 31u) { memcpy(&advBuf[advLen], nameAd, nameAdLen); advLen = (uint8_t)(advLen + nameAdLen); }
    else if (nameAdLen && srLen + nameAdLen <= 31u) { memcpy(&srBuf[srLen], nameAd, nameAdLen); srLen = (uint8_t)(srLen + nameAdLen); }
    if (uuidAdLen) {
        if (advLen + uuidAdLen <= 31u) { memcpy(&advBuf[advLen], uuidAd, uuidAdLen); advLen = (uint8_t)(advLen + uuidAdLen); u = 1; }
        if (!u && srLen + uuidAdLen <= 31u) { memcpy(&srBuf[srLen], uuidAd, uuidAdLen); srLen = (uint8_t)(srLen + uuidAdLen); }
    }
    if (userAdLen) {
        if (advLen + userAdLen <= 31u) { memcpy(&advBuf[advLen], userAd, userAdLen); advLen = (uint8_t)(advLen + userAdLen); }
        else if (srLen + userAdLen <= 31u) { memcpy(&srBuf[srLen], userAd, userAdLen); srLen = (uint8_t)(srLen + userAdLen); }
    }
    if (connRangeLen && srLen + connRangeLen <= 31u) { memcpy(&srBuf[srLen], connRangeAd, connRangeLen); srLen = (uint8_t)(srLen + connRangeLen); }
}

static uint8_t advStopDestroy(void)
{
    if (advExists) {
        BLEAppUtil_advStop(advHandle);                 /* an error here means the set already ended (a connection ended it) */
        BLEAppUtil_advDestroy(advHandle, BLEAPPUTIL_ADV_FREE_OPTION_DONT_FREE);
        advExists = 0;
    }
    advRunning = 0;
    return ST_OK;
}

static uint8_t advStart(void)
{
    uint8_t st = commitServices();
    if (st != ST_OK) return st;
    advStopDestroy();
    composeAdv();
    memset(&advParams, 0, sizeof(advParams));
    advParams.eventProps = (uint16_t)(GAP_ADV_PROP_LEGACY | (advType == 3 ? 0u : GAP_ADV_PROP_SCANNABLE) | (advType == 2 || advType == 3 ? 0u : GAP_ADV_PROP_CONNECTABLE));
    advParams.primIntMin = advMin; advParams.primIntMax = advMax;
    advParams.primChanMap = GAP_ADV_CHAN_ALL;
    advParams.peerAddrType = PEER_ADDRTYPE_PUBLIC_OR_PUBLIC_ID;
    advParams.filterPolicy = GAP_ADV_AL_POLICY_ANY_REQ;
    advParams.txPower = GAP_ADV_TX_POWER_NO_PREFERENCE;
    advParams.primPhy = GAP_ADV_PRIM_PHY_1_MBPS; advParams.secPhy = GAP_ADV_SEC_PHY_1_MBPS;
    BLEAppUtil_AdvInit_t init = { advLen, advBuf, srLen, srBuf, &advParams };
    if (BLEAppUtil_initAdvSet(&advHandle, &init) != SUCCESS) return ST_ERR_INVALID;
    BLEAppUtil_AdvStart_t go = { GAP_ADV_ENABLE_OPTIONS_USE_MAX, 0 };
    if (BLEAppUtil_advStart(advHandle, &go) != SUCCESS) return ST_ERR_INVALID;
    advExists = 1; advRunning = 1;
    StCon_line("adv_started adv_len/scan_rsp_len/interval_units", advLen, srLen, advMin);
    return ST_OK;
}

static uint8_t doSetDiscoverable(const uint8_t *p, uint8_t n)
{
    /* Advertising_Type(1) Interval_Min(2) Interval_Max(2) Own_Address_Type(1) Filter_Policy(1) Local_Name_Length(1) Local_Name[]
       Service_Uuid_length(1) Service_Uuid_List[] Conn_Interval_Min(2) Conn_Interval_Max(2) */
    if (n < 8) return ST_ERR_INVALID;
    advType = p[0]; advMin = le16(p + 1); advMax = le16(p + 3); ownAddrType = p[5];
    uint8_t nl = p[7], i = 8;
    nameAdLen = 0; uuidAdLen = 0; connRangeLen = 0;
    if (n < i + nl + 1u) return ST_ERR_INVALID;
    if (nl > 0 && nl < 30u) { nameAd[0] = nl; memcpy(&nameAd[1], &p[i], nl); nameAdLen = (uint8_t)(nl + 1u); }
    i = (uint8_t)(i + nl);
    uint8_t ul = p[i++];
    if (n < i + ul + 4u) return ST_ERR_INVALID;
    if (ul > 0 && ul < 30u) { uuidAd[0] = ul; memcpy(&uuidAd[1], &p[i], ul); uuidAdLen = (uint8_t)(ul + 1u); }
    i = (uint8_t)(i + ul);
    uint16_t cmin = le16(p + i), cmax = le16(p + i + 2);
    if (cmin && cmax) { connRangeAd[0] = 5; connRangeAd[1] = 0x12; put16(&connRangeAd[2], cmin); put16(&connRangeAd[4], cmax); connRangeLen = 6; }
    if (advMin < 32u) advMin = 32u;
    if (advMax < advMin) advMax = advMin;
    return advStart();
}

static uint8_t doUpdateAdvData(const uint8_t *p, uint8_t n)
{
    if (n < 1u || n < 1u + p[0] || p[0] > 31u) return ST_ERR_INVALID;
    userAdLen = p[0];
    memcpy(userAd, &p[1], userAdLen);
    if (advRunning) return advStart();
    return ST_OK;
}

static uint8_t doDeleteAdType(uint8_t type)
{
    uint8_t out[31], o = 0;
    for (uint8_t i = 0; i + 1u < userAdLen;) { uint8_t l = (uint8_t)(userAd[i] + 1u); if (userAd[i + 1u] != type && i + l <= userAdLen) { memcpy(&out[o], &userAd[i], l); o = (uint8_t)(o + l); } i = (uint8_t)(i + l); }
    memcpy(userAd, out, o); userAdLen = o;
    if (type == 0x09 || type == 0x08) nameAdLen = 0;
    if (advRunning) return advStart();
    return ST_OK;
}

EV_STATIC void StVc_evL2capUpdateResp(uint16_t conn, uint16_t result);

/* ---- connection events from TI ---- */
static void connEvent(uint32 event, BLEAppUtil_msgHdr_t *pMsg)
{
    uint8_t b[24];
    switch (event) {
    case BLEAPPUTIL_LINK_ESTABLISHED_EVENT: {
        gapEstLinkReqEvent_t *e = (gapEstLinkReqEvent_t *)pMsg;
        curConn = e->connectionHandle;
        StTest_link(1);
        StCon_line("link_up conn_handle/interval/latency", e->connectionHandle, e->connInterval, e->connLatency);
        advRunning = 0;                                            /* a connection ends a connectable advertising set; the set is destroyed when ST starts advertising again */
        b[0] = 0; put16(&b[1], e->connectionHandle); b[3] = (e->connRole == GAP_PROFILE_PERIPHERAL) ? 1u : 0u;   /* ST: role 1 = peripheral */
        b[4] = e->devAddrType; memcpy(&b[5], e->devAddr, 6);
        put16(&b[11], e->connInterval); put16(&b[13], e->connLatency); put16(&b[15], e->connTimeout); b[17] = e->clockAccuracy;
        { uint8_t m[19]; m[0] = ST_SUB_CONN_COMPLETE; memcpy(&m[1], b, 18); ev(ST_EVT_LE_META, m, 19); }
        break; }
    case BLEAPPUTIL_LINK_TERMINATED_EVENT: {
        gapTerminateLinkEvent_t *e = (gapTerminateLinkEvent_t *)pMsg;
        curConn = LINKDB_CONNHANDLE_INVALID;
        StTest_link(0);
        StCon_line("link_down conn_handle/reason", e->connectionHandle, e->reason, 0);
        b[0] = 0; put16(&b[1], e->connectionHandle); b[3] = e->reason;
        ev(ST_EVT_DISCONN, b, 4);
        break; }
    case BLEAPPUTIL_LINK_PARAM_UPDATE_EVENT: {
        gapLinkUpdateEvent_t *e = (gapLinkUpdateEvent_t *)pMsg;
        uint8_t m[10];
        m[0] = ST_SUB_CONN_UPDATE; m[1] = e->status; put16(&m[2], e->connectionHandle); put16(&m[4], e->connInterval); put16(&m[6], e->connLatency); put16(&m[8], e->connTimeout);
        ev(ST_EVT_LE_META, m, 10);
        StCon_line("link_param_update interval/latency/timeout", e->connInterval, e->connLatency, e->connTimeout);
        StVc_evL2capUpdateResp(e->connectionHandle, e->status == 0 ? 0u : 1u);
        break; }
    case BLEAPPUTIL_LINK_PARAM_UPDATE_REJECT_EVENT: {              /* the central refused: ST's application waits for this answer before it asks again */
        gapLinkUpdateEvent_t *e = (gapLinkUpdateEvent_t *)pMsg;
        StCon_line("link_param_rejected conn/status", e->connectionHandle, e->status, 0);
        StVc_evL2capUpdateResp(e->connectionHandle, 1u);
        break; }
    default: break;
    }
}
/* ---- more events from TI, as ST's vendor events (ST's applications handle these in SVCCTL_App_Notification) ---- */
EV_STATIC void StVc_evMtu(uint16_t conn, uint16_t mtu)                     /* ACI_ATT_EXCHANGE_MTU_RESP: Connection_Handle, Server_RX_MTU */
{
    put16(&sc[2], conn); put16(&sc[4], mtu);
    StCon_line("mtu_exchanged conn/mtu", conn, mtu, 0);
    evVsBuilt(ST_VS_ATT_EXCHANGE_MTU_RESP, 4);
}
EV_STATIC void StVc_evPairingComplete(uint16_t conn, uint8_t tiStatus)    /* ACI_GAP_PAIRING_COMPLETE: Connection_Handle, Status (0 success, 1 timeout, 2 failed), Reason */
{
    put16(&sc[2], conn); sc[4] = (tiStatus == 0) ? 0u : 2u; sc[5] = (tiStatus == 0) ? 0u : tiStatus;
    StCon_line("pairing_complete conn/ti_status/st_status", conn, tiStatus, sc[4]);
    evVsBuilt(ST_VS_GAP_PAIRING_COMPLETE, 4);
}
EV_STATIC void StVc_evPassKeyReq(uint16_t conn)                            /* ACI_GAP_PASS_KEY_REQ: Connection_Handle */
{
    put16(&sc[2], conn);
    StCon_line("passkey_requested conn", conn, 0, 0);
    evVsBuilt(ST_VS_GAP_PASS_KEY_REQ, 2);
}
EV_STATIC void StVc_evL2capUpdateResp(uint16_t conn, uint16_t result)     /* ACI_L2CAP_CONNECTION_UPDATE_RESP: Connection_Handle, Result (0 accepted) */
{
    put16(&sc[2], conn); put16(&sc[4], result);
    evVsBuilt(ST_VS_L2CAP_CONN_UPDATE_RESP, 4);
}
#ifndef ST_VC_HOST_TEST
static void gattEvent(uint32 event, BLEAppUtil_msgHdr_t *pMsg)
{
    gattMsgEvent_t *g = (gattMsgEvent_t *)pMsg;
    if (event == BLEAPPUTIL_ATT_MTU_UPDATED_EVENT && g->method == ATT_MTU_UPDATED_EVENT) StVc_evMtu(g->connHandle, g->msg.mtuEvt.MTU);
}
static void pairEvent(uint32 event, BLEAppUtil_msgHdr_t *pMsg)
{
    BLEAppUtil_PairStateData_t *p = (BLEAppUtil_PairStateData_t *)pMsg;
    (void)event;
    if (p->state == BLEAPPUTIL_PAIRING_STATE_COMPLETE) StVc_evPairingComplete(p->connHandle, p->status);
}
static void passcodeEvent(uint32 event, BLEAppUtil_msgHdr_t *pMsg)
{
    BLEAppUtil_PasscodeData_t *p = (BLEAppUtil_PasscodeData_t *)pMsg;
    (void)event;
    StVc_evPassKeyReq(p->connHandle);
}
static BLEAppUtil_EventHandler_t gattHandler = { .handlerType = BLEAPPUTIL_GATT_TYPE, .pEventHandler = gattEvent, .eventMask = BLEAPPUTIL_ATT_MTU_UPDATED_EVENT };
static BLEAppUtil_EventHandler_t pairHandler = { .handlerType = BLEAPPUTIL_PAIR_STATE_TYPE, .pEventHandler = pairEvent, .eventMask = BLEAPPUTIL_PAIRING_STATE_COMPLETE };
static BLEAppUtil_EventHandler_t passHandler = { .handlerType = BLEAPPUTIL_PASSCODE_TYPE, .pEventHandler = passcodeEvent, .eventMask = 0 };
#endif
static BLEAppUtil_EventHandler_t connHandler = {
    .handlerType = BLEAPPUTIL_GAP_CONN_TYPE, .pEventHandler = connEvent,
    .eventMask = BLEAPPUTIL_LINK_ESTABLISHED_EVENT | BLEAPPUTIL_LINK_TERMINATED_EVENT | BLEAPPUTIL_LINK_PARAM_UPDATE_EVENT | BLEAPPUTIL_LINK_PARAM_UPDATE_REJECT_EVENT };

void StVc_stackUp(void)
{
    if (stackUp) return;
#if defined(ST_NO_STANDBY) && !defined(ST_VC_HOST_TEST)
    Power_setConstraint(PowerLPF3_DISALLOW_STANDBY);
#endif
    BLEAppUtil_registerEventHandler(&connHandler);
#ifndef ST_VC_HOST_TEST
    BLEAppUtil_registerEventHandler(&gattHandler);
    BLEAppUtil_registerEventHandler(&pairHandler);
    BLEAppUtil_registerEventHandler(&passHandler);
#endif
    memcpy(devAddr, GAP_GetDevAddress(FALSE), 6);
    stackUp = 1;
}

/* ---- command interpreter ---- */
static void run(uint16_t op, uint8_t plen, const uint8_t *p)
{
    uint8_t r[48], rl = 0, st = ST_OK;
    switch (op) {
    case OP_hci_reset:
        advStopDestroy(); break;
    case OP_aci_hal_write_config_data:
    case OP_aci_hal_set_tx_power_level:
    case OP_aci_hal_set_radio_activity_mask:
    case OP_aci_gatt_init:
    case OP_aci_gap_configure_filter_accept_list:
    case OP_aci_gap_allow_rebond:
    case OP_aci_gap_peripheral_security_req:
    case OP_hci_le_set_default_phy:
    case OP_hci_le_set_phy:
    case OP_aci_gatt_confirm_indication:
    case OP_aci_gatt_permit_write:
    case OP_aci_gatt_permit_read:
    case OP_aci_gap_numeric_comparison_value_confirm_yesno:
    case OP_aci_gatt_store_db:
    case OP_aci_gatt_exchange_config:
    case OP_hci_le_set_data_length:
        break;                                                     /* accepted: TI's stack is configured by SysConfig; see API-MAP.md */
    case OP_aci_gap_set_io_capability:                              /* ST and TI use the Bluetooth SIG's numbers for IO capability, MITM and secure connections */
        if (plen >= 1) { uint8_t v = p[0]; GAPBondMgr_SetParameter(GAPBOND_IO_CAPABILITIES, sizeof(v), &v); }
        break;
    case OP_aci_gap_set_authentication_requirement:
        if (plen >= 3) {
            uint8_t bond = p[0] ? TRUE : FALSE, mitm = p[1] ? TRUE : FALSE, sc = p[2];
            GAPBondMgr_SetParameter(GAPBOND_BONDING_ENABLED, sizeof(bond), &bond);
            GAPBondMgr_SetParameter(GAPBOND_MITM_PROTECTION, sizeof(mitm), &mitm);
            GAPBondMgr_SetParameter(GAPBOND_SECURE_CONNECTION, sizeof(sc), &sc);
        }
        break;
    case OP_aci_gap_pass_key_resp:                                  /* Connection_Handle(2), Pass_Key(4) */
        if (plen < 6) { st = ST_ERR_INVALID; break; }
        st = GAPBondMgr_PasscodeRsp(le16(p), SUCCESS, (uint32_t)le16(p + 2) | ((uint32_t)le16(p + 4) << 16)) == SUCCESS ? ST_OK : ST_ERR_INVALID;
        break;
    case OP_aci_gap_clear_security_db:
        GAPBondMgr_SetParameter(GAPBOND_ERASE_ALLBONDS, 0, NULL); break;
    case OP_aci_hal_read_config_data:
        r[0] = 6; memcpy(&r[1], devAddr, 6); rl = 7; break;
    case OP_aci_gap_init:
        if (plen < 3) { st = ST_ERR_INVALID; break; }
        put16(&r[0], GAP_SVC_HANDLE); put16(&r[2], GAP_NAME_DECL); put16(&r[4], GAP_APPEAR_DECL); rl = 6; break;
    case OP_aci_gatt_add_service: st = doAddService(p, plen, r, &rl); break;
    case OP_aci_gatt_add_char: st = doAddChar(p, plen, r, &rl); break;
    case OP_aci_gatt_update_char_value: st = doUpdateChar(p, plen); break;
    case OP_aci_gap_set_discoverable: st = doSetDiscoverable(p, plen); break;
    case OP_aci_gap_set_non_discoverable: st = advStopDestroy(); break;
    case OP_aci_gap_update_adv_data: st = doUpdateAdvData(p, plen); break;
    case OP_aci_gap_delete_ad_type: st = plen >= 1 ? doDeleteAdType(p[0]) : ST_ERR_INVALID; break;
    case OP_hci_le_read_phy:
        if (plen < 2) { st = ST_ERR_INVALID; break; }
        r[0] = p[0]; r[1] = p[1]; r[2] = 1; r[3] = 1; rl = 4; break;
    case OP_aci_gap_terminate:
        if (plen < 3) { st = ST_ERR_INVALID; break; }
        st = GAP_TerminateLinkReq(le16(p), p[2]) == SUCCESS ? ST_OK : ST_ERR_INVALID; break;
    case OP_aci_l2cap_connection_parameter_update_req: {
        gapUpdateLinkParamReq_t u;
        if (plen < 10) { st = ST_ERR_INVALID; break; }
        memset(&u, 0, sizeof(u));
        u.connectionHandle = le16(p); u.intervalMin = le16(p + 2); u.intervalMax = le16(p + 4); u.connLatency = le16(p + 6); u.connTimeout = le16(p + 8);
        st = GAP_UpdateLinkParamReq(&u) == SUCCESS ? ST_OK : ST_ERR_INVALID;
        StCon_line("conn_update_req conn/min/max", u.connectionHandle, u.intervalMin, u.intervalMax);
        break; }
    default:
        unknownCmds++; st = ST_ERR_UNKNOWN_CMD; break;
    }
    answer(op, st, r, rl);
}

typedef struct { uint16_t op; uint8_t plen; uint8_t p[1]; } Msg;
static void runMsg(char *d)
{
    Msg *m = (Msg *)d;
    runCount++;
    StCon_line("run_op opcode/plen", m->op, m->plen, 0);
    run(m->op, m->plen, m->p);
    /* no free here: TI's BLEAppUtil frees the data after the callback returns (bleapputil_process.c); the layer freed it a second time before the board run */
}

void StVc_post(uint16_t opcode, uint8_t plen, const uint8_t *params)
{
    cmdCount++; lastOp = opcode;
    Msg *m = (Msg *)ICall_malloc(sizeof(Msg) + plen);
    if (!m) { answer(opcode, ST_ERR_NOMEM, NULL, 0); return; }
    m->op = opcode; m->plen = plen; memcpy(m->p, params, plen);
    if (BLEAppUtil_invokeFunction(runMsg, (char *)m) != SUCCESS) { answer(opcode, ST_ERR_NOMEM, NULL, 0); }       /* on failure BLEAppUtil has freed m already */
}
