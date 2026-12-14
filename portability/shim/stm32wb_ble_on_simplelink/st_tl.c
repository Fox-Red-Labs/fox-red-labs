/* st_tl.c: ST's transport layer (tl.h) on a TI chip. On an STM32WB the application core talks to the radio core through a mailbox
 * (IPCC): commands go down, events come up. Here the radio core is TI's BLE stack on the same chip, so this file keeps ST's calls
 * (TL_BLE_SendCmd, TL_SYS_SendCmd, TL_MM_EvtDone, the event queues ST's hci_tl.c and shci_tl.c fill) and moves the commands
 * to st_vctrl.c, which runs them on TI's stack. Everything above this file is ST's code unchanged: ble_*_aci.c builds the
 * command bytes, hci_tl.c queues the answers, svc_ctl.c hands events to the services.
 *
 * Built with the layer's force-included header, in the project's include folders, like the application files. */
#include "app_common.h"
#include "tl.h"
#include "shci.h"
#include "shci_tl.h"
#include "hci_tl.h"
#include "stm_list.h"
#include "stm32_seq.h"
#include "st_vc.h"

#define EVT_PAYLOAD_MAX 96u
#ifndef ST_EVT_COUNT
#define ST_EVT_COUNT 4u    /* events in flight between TI's task and ST's sequencer task */
#endif
#define EVT_COUNT ST_EVT_COUNT

typedef union {
    TL_EvtPacket_t pkt;
    uint8_t raw[sizeof(TL_PacketHeader_t) + 3u + EVT_PAYLOAD_MAX];
} EvtBuf;

static EvtBuf evtPool[EVT_COUNT] __attribute__((aligned(4)));
static volatile uint32_t evtUsed;                      /* bit n set: buffer n is out */
static void (*bleEvtCb)(TL_EvtPacket_t *);
static void (*sysCmdEvtCb)(TL_EvtPacket_t *);
static void (*sysUserEvtCb)(TL_EvtPacket_t *);
static TL_CmdPacket_t *bleCmdBuf, *sysCmdBuf;

/* shci.c reads ST's mailbox reference table to learn the firmware version: these tables carry the answer a coprocessor would. */
static MB_DeviceInfoTable_t devInfo;
static MB_RefTable_t refTable;
FLASH_TypeDef FR_FLASH;
IPCC_TypeDef FR_IPCC;
uint32_t FR_MB_RefTableAddr(void) { return (uint32_t)&refTable; }

/* Command responses (Command Complete, Command Status) are never returned to the pool: in ST's mailbox they sit in the command buffer, and ST's hci_tl.c and
 * shci_tl.c take them off their queue without calling TL_MM_EvtDone. One outstanding command at a time (ST's send is synchronous), so one packet each. */
static EvtBuf bleRsp, sysRsp;

static TL_EvtPacket_t *evt_alloc(void)
{
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    for (uint32_t i = 0; i < EVT_COUNT; i++)
        if (!(evtUsed & (1u << i))) { evtUsed |= 1u << i; __set_PRIMASK(pm); memset(&evtPool[i], 0, sizeof(evtPool[i])); return &evtPool[i].pkt; }
    __set_PRIMASK(pm);
    return NULL;
}

void TL_MM_EvtDone(TL_EvtPacket_t *hcievt)
{
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    for (uint32_t i = 0; i < EVT_COUNT; i++)
        if (hcievt == &evtPool[i].pkt) evtUsed &= ~(1u << i);
    __set_PRIMASK(pm);
}

/* One event up to ST's code: from any task. type is TL_BLEEVT_PKT_TYPE or TL_SYSEVT_PKT_TYPE (0x04 / 0x12); sys: 1 for the system channel. */
static int evt_send(uint8_t type, uint8_t evtcode, const uint8_t *payload, uint8_t len, int sys, int cmdEvt)
{
    if (len > EVT_PAYLOAD_MAX) return -2;
    TL_EvtPacket_t *e;
    if (cmdEvt && sys) { memset(&sysRsp, 0, sizeof(sysRsp)); e = &sysRsp.pkt; }
    else if (!sys && (evtcode == TL_BLEEVT_CC_OPCODE || evtcode == TL_BLEEVT_CS_OPCODE)) { memset(&bleRsp, 0, sizeof(bleRsp)); e = &bleRsp.pkt; }
    else e = evt_alloc();
    if (!e) return -3;                                 /* pool empty: the event is dropped; st_vctrl.c counts it */
    e->evtserial.type = type;
    e->evtserial.evt.evtcode = evtcode;
    e->evtserial.evt.plen = len;
    memcpy(e->evtserial.evt.payload, payload, len);
    void (*cb)(TL_EvtPacket_t *) = sys ? (cmdEvt ? sysCmdEvtCb : sysUserEvtCb) : bleEvtCb;
    if (!cb) { TL_MM_EvtDone(e); return -4; }
    cb(e);
    StApp_wake();
    return 0;
}

/* A BLE event (plain HCI event layout: code, length, parameters) from st_vctrl.c. */
int StTl_BleEvent(uint8_t evtcode, const uint8_t *payload, uint8_t len) { return evt_send(TL_BLEEVT_PKT_TYPE, evtcode, payload, len, 0, 0); }

/* The answer to a command: Command Complete, number of commands 1, the command code, then the return parameters (status first). */
int StTl_CmdComplete(uint16_t opcode, const uint8_t *rparams, uint8_t rlen)
{
    uint8_t b[3u + 16u];
    if (rlen > 16u) rlen = 16u;
    b[0] = 1; b[1] = (uint8_t)opcode; b[2] = (uint8_t)(opcode >> 8);
    memcpy(&b[3], rparams, rlen);
    return evt_send(TL_BLEEVT_PKT_TYPE, TL_BLEEVT_CC_OPCODE, b, (uint8_t)(3u + rlen), 0, 0);
}

int32_t TL_BLE_Init(void *pConf)
{
    TL_BLE_InitConf_t *c = (TL_BLE_InitConf_t *)pConf;
    bleEvtCb = c->IoBusEvtCallBack;
    bleCmdBuf = (TL_CmdPacket_t *)c->p_cmdbuffer;
    return 0;
}

int32_t TL_BLE_SendCmd(uint8_t *buffer, uint16_t size)
{
    (void)buffer; (void)size;
    StVc_post(bleCmdBuf->cmdserial.cmd.cmdcode, bleCmdBuf->cmdserial.cmd.plen, bleCmdBuf->cmdserial.cmd.payload);
    return 0;
}

int32_t TL_BLE_SendAclData(uint8_t *buffer, uint16_t size) { (void)buffer; (void)size; return 0; }

int32_t TL_SYS_Init(void *pConf)
{
    TL_SYS_InitConf_t *c = (TL_SYS_InitConf_t *)pConf;
    sysCmdEvtCb = c->IoBusCallBackCmdEvt;
    sysUserEvtCb = c->IoBusCallBackUserEvt;
    sysCmdBuf = (TL_CmdPacket_t *)c->p_cmdbuffer;
    return 0;
}

/* System commands (SHCI): the radio core's housekeeping (start the stack with these buffer sizes, configure events). TI's stack is
 * configured by SysConfig, so every one is accepted and answered with status 0. */
int32_t TL_SYS_SendCmd(uint8_t *buffer, uint16_t size)
{
    (void)buffer; (void)size;
    uint8_t b[3u + 1u];
    uint16_t op = sysCmdBuf->cmdserial.cmd.cmdcode;
    b[0] = 1; b[1] = (uint8_t)op; b[2] = (uint8_t)(op >> 8); b[3] = 0;
    evt_send(TL_BLEEVT_PKT_TYPE, TL_BLEEVT_CC_OPCODE, b, sizeof(b), 1, 1);
    return 0;
}

void TL_Init(void)
{
    memset(&refTable, 0, sizeof(refTable));
    memset(&devInfo, 0, sizeof(devInfo));
    refTable.p_device_info_table = &devInfo;
    devInfo.WirelessFwInfoTable.Version = (1u << 24) | (0u << 16) | (0u << 8);      /* the firmware version words ST's applications print: 0.0.0 here, TI's stack is not ST's */
    FR_FLASH.IPCCBR = 0;
}

void TL_MM_Init(TL_MM_Config_t *p_Config) { (void)p_Config; }
void TL_TRACES_Init(void) {}

/* "Radio core boots": waits until TI's stack is up (st_main.c), then sends the system ready event ST's applications start on. */
void TL_Enable(void)
{
    StApp_waitStackUp();
    uint8_t b[2u + 4u];
    b[0] = (uint8_t)SHCI_SUB_EVT_CODE_READY; b[1] = (uint8_t)(SHCI_SUB_EVT_CODE_READY >> 8);
    uint32_t rsp = WIRELESS_FW_RUNNING;
    memcpy(&b[2], &rsp, 4);
    evt_send(TL_SYSEVT_PKT_TYPE, TL_BLEEVT_VS_OPCODE, b, sizeof(b), 1, 0);
}
