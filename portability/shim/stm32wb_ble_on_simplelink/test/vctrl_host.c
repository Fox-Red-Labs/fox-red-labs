/* test/vctrl_host.c: runs st_vctrl.c on the Mac. ST's own command serializers (ble_gap_aci.c, ble_gatt_aci.c, ble_hal_aci.c, ble_hci_le.c,
 * ble_l2cap_aci.c, unchanged) build the command bytes for the calls ST's p2pServer makes; hci_send_req hands them to st_vctrl.c; test/ti_stub.c
 * records what would reach TI's stack. Checks the wire-format parsing, the handle numbering, the advertising data and the events.
 *   python3 test/run_host_test.py   (builds with cc and runs; needs the scratch clone from fetch.sh) */
#include <stdio.h>
#include <string.h>
#include "ble_core.h"
#include "ble_const.h"
#include "ble_gap_aci.h"
#include "ble_gatt_aci.h"
#include "ble_hal_aci.h"
#include "ble_hci_le.h"
#include "ble_l2cap_aci.h"
#include "ble_events.h"
#include "ble_types.h"
#include "st_vc.h"
#include "test/ti_stub.h"

/* what st_vctrl.c sent up */
static uint8_t lastRsp[64]; static int lastRspLen;
static struct { uint8_t code; uint8_t p[100]; int n; } evs[16]; static int nEv;
void StTest_link(int up) { (void)up; }
void StCon_line(const char *t, uint32_t a, uint32_t b, uint32_t c) { (void)t; (void)a; (void)b; (void)c; }
int StTl_CmdComplete(uint16_t op, const uint8_t *r, uint8_t n) { (void)op; memcpy(lastRsp, r, n); lastRspLen = n; return 0; }
int StTl_BleEvent(uint8_t code, const uint8_t *p, uint8_t n) { if (nEv < 16) { evs[nEv].code = code; memcpy(evs[nEv].p, p, n); evs[nEv].n = n; nEv++; } return 0; }
void StApp_wake(void) {}
int hci_send_req(struct hci_request *r, uint8_t async)
{
    (void)async;
    lastRspLen = 0;
    StVc_post((uint16_t)((r->ogf << 10) | (r->ocf & 0x3ff)), (uint8_t)r->clen, (const uint8_t *)r->cparam);
    int n = lastRspLen < r->rlen ? lastRspLen : r->rlen;
    memcpy(r->rparam, lastRsp, n);
    return 0;
}

/* TI stand-ins */
const uint8_t primaryServiceUUID[2] = { 0x00, 0x28 }, characterUUID[2] = { 0x03, 0x28 }, clientCharCfgUUID[2] = { 0x02, 0x29 };
void *ICall_malloc(uint32_t n) { return calloc(1, n); }
void ICall_free(void *p) { free(p); }
static BLEAppUtil_EventHandler_t *connHandler;
bStatus_t BLEAppUtil_registerEventHandler(BLEAppUtil_EventHandler_t *h) { connHandler = h; return 0; }
bStatus_t BLEAppUtil_invokeFunction(InvokeFromBLEAppUtilContext_t cb, char *d) { cb(d); return 0; }
static uint8_t advData[31], scanRsp[31], advDataLen, scanRspLen, advStarts, advDestroys; static uint16_t advProps;
bStatus_t BLEAppUtil_initAdvSet(uint8_t *h, const BLEAppUtil_AdvInit_t *i) { *h = 0; advDataLen = (uint8_t)i->advDataLen; memcpy(advData, i->advData, i->advDataLen); scanRspLen = (uint8_t)i->scanRespDataLen; memcpy(scanRsp, i->scanRespData, i->scanRespDataLen); advProps = i->advParam->eventProps; return 0; }
bStatus_t BLEAppUtil_advStart(uint8_t h, const BLEAppUtil_AdvStart_t *s) { (void)h; (void)s; advStarts++; return 0; }
bStatus_t BLEAppUtil_advStop(uint8_t h) { (void)h; return 0; }
bStatus_t BLEAppUtil_advDestroy(uint8_t h, int o) { (void)h; (void)o; advDestroys++; return 0; }
static gattAttribute_t *tbl[4]; static uint16_t tblN[4]; static int nTbl; static const gattServiceCBs_t *cbs;
bStatus_t GATTServApp_RegisterService(gattAttribute_t *a, uint16_t n, uint8_t k, const gattServiceCBs_t *cb) { (void)k; tbl[nTbl] = a; tblN[nTbl++] = n; cbs = cb; return 0; }
void GATTServApp_InitCharCfg(uint16_t c, gattCharCfg_t *t) { (void)c; (void)t; }
static int notifies;
bStatus_t GATTServApp_ProcessCharCfg(gattCharCfg_t *t, uint8_t *v, uint8_t a, gattAttribute_t *at, uint16_t n, uint8_t task, pfnGATTReadAttrCB_t rd) { (void)t; (void)v; (void)a; (void)at; (void)n; (void)task; (void)rd; notifies++; return 0; }
bStatus_t GATTServApp_ProcessCCCWriteReq(uint16_t c, gattAttribute_t *a, uint8_t *v, uint16_t len, uint16_t off, uint16_t valid) { (void)c; (void)a; (void)v; (void)len; (void)off; (void)valid; return 0; }
static char ggsName[24]; static uint8_t ggsNameLen;
bStatus_t GGS_SetParameter(uint8_t p, uint8_t len, void *v) { if (p == GGS_DEVICE_NAME_ATT) { memcpy(ggsName, v, len); ggsNameLen = len; } return 0; }
static uint16_t termConn, updConn;
bStatus_t GAP_TerminateLinkReq(uint16_t c, uint8_t r) { (void)r; termConn = c; return 0; }
bStatus_t GAP_UpdateLinkParamReq(gapUpdateLinkParamReq_t *p) { updConn = p->connectionHandle; return 0; }
static uint16_t pkConn; static uint32_t pkCode;
bStatus_t GAPBondMgr_PasscodeRsp(uint16_t c, uint8_t st, uint32_t code) { (void)st; pkConn = c; pkCode = code; return 0; }
void StVc_evMtu(uint16_t, uint16_t); void StVc_evPairingComplete(uint16_t, uint8_t); void StVc_evPassKeyReq(uint16_t); void StVc_evL2capUpdateResp(uint16_t, uint16_t);
bStatus_t GAPBondMgr_SetParameter(uint16_t p, uint8_t len, void *v) { (void)p; (void)len; (void)v; return 0; }
uint8_t *GAP_GetDevAddress(uint8_t real) { static uint8_t a[6] = { 1, 2, 3, 4, 5, 6 }; (void)real; return a; }

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    uint16_t gap, nameH, appH, sh, c1, c2;
    uint8_t p2pSvc[16] = { 0x8f, 0xe5, 0xb3, 0xd5, 0x2e, 0x7f, 0x4a, 0x98, 0x2a, 0x48, 0x7a, 0xcc, 0x40, 0xfe, 0x00, 0x00 };
    uint8_t ledU[16] = { 0x19, 0xed, 0x82, 0xae, 0xed, 0x21, 0x4c, 0x9d, 0x41, 0x45, 0x22, 0x8e, 0x41, 0xfe, 0x00, 0x00 };
    uint8_t btnU[16] = { 0x19, 0xed, 0x82, 0xae, 0xed, 0x21, 0x4c, 0x9d, 0x41, 0x45, 0x22, 0x8e, 0x42, 0xfe, 0x00, 0x00 };
    uint8_t manuf[14] = { 13, 0xFF, 0x01, 0x80, 0xE1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    const uint8_t name[] = { 0x09, 'P', '2', 'P', 'S', 'R', 'V', '1' };
    BLEAppUtil_msgHdr_t dummy;
    uint8_t d2[2] = { 0, 1 };

    StVc_stackUp();
    CHECK(connHandler != NULL, "connection handler registered");
    CHECK(hci_reset() == 0, "hci_reset");
    CHECK(aci_gatt_init() == 0, "aci_gatt_init");
    CHECK(aci_gap_init(0x01, 0, 7, &gap, &nameH, &appH) == 0 && gap == 1 && nameH == 2 && appH == 5, "aci_gap_init handles %u %u %u", gap, nameH, appH);
    CHECK(aci_gatt_update_char_value(gap, nameH, 0, 7, (uint8_t *)"P2PSRV1") == 0 && ggsNameLen == 7 && !memcmp(ggsName, "P2PSRV1", 7), "device name reaches GGS");
    CHECK(aci_gatt_add_service(UUID_TYPE_128, (Service_UUID_t *)p2pSvc, PRIMARY_SERVICE, 8, &sh) == 0, "add service");
    CHECK(aci_gatt_add_char(sh, UUID_TYPE_128, (Char_UUID_t *)ledU, 2, CHAR_PROP_WRITE_WITHOUT_RESP | CHAR_PROP_READ, ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE, 10, 1, &c1) == 0, "add LED char");
    CHECK(aci_gatt_add_char(sh, UUID_TYPE_128, (Char_UUID_t *)btnU, 2, CHAR_PROP_NOTIFY, ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE, 10, 1, &c2) == 0, "add button char");
    CHECK(c2 == c1 + 2 && c1 == sh + 1, "ST handle numbering: service %u, LED %u, button %u", sh, c1, c2);
    CHECK(aci_gap_set_discoverable(ADV_IND, 0x80, 0xa0, 0, 0, sizeof(name), (uint8_t *)name, 0, NULL, 0, 0) == 0, "set discoverable");
    CHECK(advStarts == 1 && nTbl == 1 && tblN[0] == 1 + 2 + 3, "advertising started, one TI table of %u attributes", tblN[0]);
    CHECK(advDataLen == 3 + 9 && advData[3] == 8 && advData[4] == 0x09 && !memcmp(&advData[5], "P2PSRV1", 7), "advertising data: flags then the name");
    CHECK(aci_gap_update_adv_data(sizeof(manuf), manuf) == 0 && advDataLen == 3 + 9 + 14 && advStarts == 2 && advDestroys >= 1, "update adv data restarts the set, %u bytes", advDataLen);
    CHECK((advProps & GAP_ADV_PROP_CONNECTABLE) && (advProps & GAP_ADV_PROP_SCANNABLE), "ADV_IND is connectable and scannable");
    CHECK(aci_gatt_update_char_value(sh, c2, 0, 2, d2) == 0 && notifies == 1, "update of the notify characteristic triggers the TI notification path");
    /* a client writes the LED characteristic: TI's write callback, then ST's attribute-modified event */
    uint8_t w[2] = { 0x00, 0x01 };
    gattAttribute_t *ledVal = &tbl[0][2];
    CHECK(cbs->pfnWriteAttrCB(1, ledVal, w, 2, 0, 0) == 0, "TI write callback accepts");
    CHECK(nEv == 1 && evs[0].code == 0xFF && evs[0].p[0] == 0x01 && evs[0].p[1] == 0x0C, "event 0xFF with code 0x0C01");
    aci_gatt_attribute_modified_event_rp0 *am = (aci_gatt_attribute_modified_event_rp0 *)&evs[0].p[2];
    CHECK(am->Connection_Handle == 1 && am->Attr_Handle == c1 + 1 && am->Attr_Data_Length == 2 && am->Attr_Data[1] == 1, "attribute modified: conn %u attr %u len %u", am->Connection_Handle, am->Attr_Handle, am->Attr_Data_Length);
    gattAttribute_t *cccd = &tbl[0][5];
    uint8_t on[2] = { 1, 0 };
    cbs->pfnWriteAttrCB(1, cccd, on, 2, 0, 0);
    am = (aci_gatt_attribute_modified_event_rp0 *)&evs[1].p[2];
    CHECK(nEv == 2 && am->Attr_Handle == c2 + 2 && am->Attr_Data_Length == 2 && am->Attr_Data[0] == 1, "client configuration write: attr %u (button %u + 2)", am->Attr_Handle, c2);
    /* connection and disconnection events */
    gapEstLinkReqEvent_t ce; memset(&ce, 0, sizeof(ce)); ce.connectionHandle = 0x0001; ce.connRole = GAP_PROFILE_PERIPHERAL; ce.devAddrType = 1; memcpy(ce.devAddr, "\xA1\xA2\xA3\xA4\xA5\xA6", 6); ce.connInterval = 24; ce.connLatency = 0; ce.connTimeout = 200; ce.clockAccuracy = 3;
    connHandler->pEventHandler(BLEAPPUTIL_LINK_ESTABLISHED_EVENT, (BLEAppUtil_msgHdr_t *)&ce);
    CHECK(nEv == 3 && evs[2].code == 0x3E && evs[2].p[0] == 0x01, "LE meta, connection complete");
    hci_le_connection_complete_event_rp0 *cc = (hci_le_connection_complete_event_rp0 *)&evs[2].p[1];
    CHECK(cc->Status == 0 && cc->Connection_Handle == 1 && cc->Role == 1 && cc->Peer_Address_Type == 1 && cc->Peer_Address[0] == 0xA1 && cc->Conn_Interval == 24 && cc->Supervision_Timeout == 200, "connection complete fields");
    CHECK(aci_l2cap_connection_parameter_update_req(1, 6, 12, 0, 200) == 0 && updConn == 1, "connection update request reaches TI");
    gapTerminateLinkEvent_t te; memset(&te, 0, sizeof(te)); te.connectionHandle = 1; te.reason = 0x13;
    connHandler->pEventHandler(BLEAPPUTIL_LINK_TERMINATED_EVENT, (BLEAppUtil_msgHdr_t *)&te);
    hci_disconnection_complete_event_rp0 *dc = (hci_disconnection_complete_event_rp0 *)&evs[3].p[0];
    CHECK(nEv == 4 && evs[3].code == 0x05 && dc->Status == 0 && dc->Connection_Handle == 1 && dc->Reason == 0x13, "disconnection complete");
    /* advertising again after the disconnection, as ST's app_ble.c does */
    CHECK(aci_gap_set_non_discoverable() == 0, "set non discoverable");
    CHECK(aci_gap_set_discoverable(ADV_IND, 0x640, 0xfa0, 0, 0, sizeof(name), (uint8_t *)name, 0, NULL, 0, 0) == 0 && advStarts == 3, "restart advertising");
    CHECK(aci_gap_terminate(1, 0x13) == 0 && termConn == 1, "terminate reaches TI");
    uint8_t phyT, phyR; CHECK(hci_le_read_phy(1, &phyT, &phyR) == 0 && phyT == 1 && phyR == 1, "read phy answers 1M");
    CHECK(aci_gap_set_io_capability(0) == 0 && aci_gap_set_authentication_requirement(1, 1, 1, 0, 8, 16, 0, 0, 0) == 0, "security parameters");
    /* the events added by the board run: MTU exchange, pairing complete, passkey request, connection update answer, and the passkey response command */
    nEv = 0;
    StVc_evMtu(1, 65);
    CHECK(nEv == 1 && evs[0].code == 0xFF && evs[0].p[0] == 0x03 && evs[0].p[1] == 0x0C && evs[0].p[2] == 1 && evs[0].p[4] == 65 && evs[0].n == 6, "ACI_ATT_EXCHANGE_MTU_RESP (0x0C03): conn 1, MTU 65");
    StVc_evPairingComplete(1, 0);
    CHECK(nEv == 2 && evs[1].p[0] == 0x01 && evs[1].p[1] == 0x04 && evs[1].p[4] == 0 && evs[1].n == 6, "ACI_GAP_PAIRING_COMPLETE (0x0401): status 0 on success");
    StVc_evPairingComplete(1, 8);
    CHECK(nEv == 3 && evs[2].p[4] == 2 && evs[2].p[5] == 8, "pairing failed: ST status 2, reason carries TI's code");
    StVc_evPassKeyReq(1);
    CHECK(nEv == 4 && evs[3].p[0] == 0x02 && evs[3].p[1] == 0x04 && evs[3].p[2] == 1 && evs[3].n == 4, "ACI_GAP_PASS_KEY_REQ (0x0402)");
    StVc_evL2capUpdateResp(1, 1);
    CHECK(nEv == 5 && evs[4].p[0] == 0x00 && evs[4].p[1] == 0x08 && evs[4].p[4] == 1, "ACI_L2CAP_CONNECTION_UPDATE_RESP (0x0800): result 1 when refused");
    CHECK(aci_gap_pass_key_resp(1, 123456) == 0 && pkConn == 1 && pkCode == 123456, "aci_gap_pass_key_resp reaches TI's passcode response with 123456");
    /* a characteristic with event mask 2 (write request, wait for the application): the write is accepted and ACI_GATT_WRITE_PERMIT_REQ (0x0C13) carries it */
    {
        uint16_t sh2, cw; uint8_t u16[2] = { 0x39, 0x2A };
        CHECK(aci_gatt_add_service(UUID_TYPE_16, (Service_UUID_t *)p2pSvc, PRIMARY_SERVICE, 4, &sh2) == 0, "second service");
        CHECK(aci_gatt_add_char(sh2, UUID_TYPE_16, (Char_UUID_t *)u16, 1, CHAR_PROP_WRITE, ATTR_PERMISSION_NONE, GATT_NOTIFY_WRITE_REQ_AND_WAIT_FOR_APPL_RESP, 10, 0, &cw) == 0, "write-permit characteristic");
        CHECK(aci_gap_set_discoverable(ADV_IND, 0x80, 0xa0, 0, 0, sizeof(name), (uint8_t *)name, 0, NULL, 0, 0) == 0 && nTbl == 2, "second table registered");
        nEv = 0;
        uint8_t one = 1;
        CHECK(tbl[1] && cbs->pfnWriteAttrCB(1, &tbl[1][2], &one, 1, 0, 0) == 0 && nEv == 1 && evs[0].p[0] == 0x13 && evs[0].p[1] == 0x0C && evs[0].p[2] == 1 && evs[0].p[4] == cw + 1 && evs[0].p[6] == 1 && evs[0].p[7] == 1, "write request with wait: ACI_GATT_WRITE_PERMIT_REQ, attribute %u, data 01", cw + 1);
        CHECK(aci_gatt_permit_write(1, cw + 1, 0, 0, 1, &one) == 0, "aci_gatt_permit_write is answered");
    }
    (void)dummy;
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
