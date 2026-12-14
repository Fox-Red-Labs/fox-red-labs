/* test/ti_stub.h: the TI declarations st_vctrl.c uses, as a recording stand-in, so the file can run on the Mac against ST's own command serializers
 * (test/vctrl_host.c). Only the names and field layouts the file touches; the semantics are "record what was asked". */
#ifndef TI_STUB_H
#define TI_STUB_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t uint8; typedef uint16_t uint16; typedef uint32_t uint32; typedef int8_t int8; typedef uint8_t bStatus_t; typedef uint32_t uint32_t_;
#define SUCCESS 0
#define FAILURE 1
#define TRUE 1
#define FALSE 0
#define ATT_UUID_SIZE 16
#define ATT_BT_UUID_SIZE 2
#define ATT_ERR_INVALID_OFFSET 0x07
#define ATT_ERR_ATTR_NOT_FOUND 0x0A
#define ATT_ERR_INVALID_VALUE_SIZE 0x0D
#define GATT_PERMIT_READ 0x01
#define GATT_PERMIT_WRITE 0x02
#define GATT_PERMIT_AUTHEN_READ 0x04
#define GATT_PERMIT_AUTHEN_WRITE 0x08
#define GATT_PERMIT_ENCRYPT_READ 0x40
#define GATT_PERMIT_ENCRYPT_WRITE 0x80
#define GATT_MAX_ENCRYPT_KEY_SIZE 16
#define GATT_PROP_READ 0x02
#define GATT_PROP_WRITE_NO_RSP 0x04
#define GATT_PROP_WRITE 0x08
#define GATT_PROP_NOTIFY 0x10
#define GATT_PROP_INDICATE 0x20
#define GATT_CLIENT_CFG_NOTIFY 0x0001
#define GATT_CLIENT_CFG_INDICATE 0x0002
#define LINKDB_CONNHANDLE_INVALID 0xFFFF
#define INVALID_TASK_ID 0xFF
#define MAX_NUM_BLE_CONNS 1
#define GAP_PROFILE_PERIPHERAL 0x04
#define GGS_DEVICE_NAME_ATT 0
#define GGS_APPEARANCE_ATT 1
#define GAPBOND_MITM_PROTECTION 0x402
#define GAPBOND_IO_CAPABILITIES 0x403
#define GAPBOND_BONDING_ENABLED 0x406
#define GAPBOND_ERASE_ALLBONDS 0x409
#define GAPBOND_SECURE_CONNECTION 0x411
#define BV(n) (1u << (n))
#define GAP_ADV_PROP_CONNECTABLE BV(0)
#define GAP_ADV_PROP_SCANNABLE BV(1)
#define GAP_ADV_PROP_LEGACY BV(4)
#define GAP_ADV_CHAN_ALL 7
#define PEER_ADDRTYPE_PUBLIC_OR_PUBLIC_ID 0
#define GAP_ADV_AL_POLICY_ANY_REQ 0
#define GAP_ADV_TX_POWER_NO_PREFERENCE 127
#define GAP_ADV_PRIM_PHY_1_MBPS 1
#define GAP_ADV_SEC_PHY_1_MBPS 1
#define GAP_ADV_ENABLE_OPTIONS_USE_MAX 0
#define BLEAPPUTIL_ADV_FREE_OPTION_DONT_FREE 0
#define BLEAPPUTIL_GAP_CONN_TYPE 1
#define BLEAPPUTIL_LINK_ESTABLISHED_EVENT BV(0)
#define BLEAPPUTIL_LINK_TERMINATED_EVENT BV(2)
#define BLEAPPUTIL_LINK_PARAM_UPDATE_EVENT BV(4)
#define BLEAPPUTIL_LINK_PARAM_UPDATE_REJECT_EVENT BV(6)
#define B_ADDR_LEN 6
typedef struct { uint8_t len; const uint8_t *uuid; } gattAttrType_t;
typedef struct { gattAttrType_t type; uint8_t permissions; uint16_t handle; uint8_t *const pValue; } gattAttribute_t;
typedef struct { uint16_t connHandle; uint8_t value; } gattCharCfg_t;
typedef bStatus_t (*pfnGATTReadAttrCB_t)(uint16_t, gattAttribute_t *, uint8_t *, uint16_t *, uint16_t, uint16_t, uint8_t);
typedef bStatus_t (*pfnGATTWriteAttrCB_t)(uint16_t, gattAttribute_t *, uint8_t *, uint16_t, uint16_t, uint8_t);
typedef bStatus_t (*pfnGATTAuthorizeAttrCB_t)(uint16_t, gattAttribute_t *, uint8_t);
typedef struct { pfnGATTReadAttrCB_t pfnReadAttrCB; pfnGATTWriteAttrCB_t pfnWriteAttrCB; pfnGATTAuthorizeAttrCB_t pfnAuthorizeAttrCB; } gattServiceCBs_t;
extern const uint8_t primaryServiceUUID[2], characterUUID[2], clientCharCfgUUID[2];
typedef struct { uint8_t pad[4]; } osal_event_hdr_t;
typedef struct { osal_event_hdr_t hdr; uint8_t opcode; uint8_t devAddrType; uint8_t devAddr[6]; uint16_t connectionHandle; uint8_t connRole; uint16_t connInterval, connLatency, connTimeout; uint8_t clockAccuracy; } gapEstLinkReqEvent_t;
typedef struct { osal_event_hdr_t hdr; uint8_t opcode; uint16_t connectionHandle; uint8_t reason; } gapTerminateLinkEvent_t;
typedef struct { osal_event_hdr_t hdr; uint8_t opcode; uint8_t status; uint16_t connectionHandle, connInterval, connLatency, connTimeout; } gapLinkUpdateEvent_t;
typedef struct { uint16_t connectionHandle, intervalMin, intervalMax, connLatency, connTimeout; } gapUpdateLinkParamReq_t;
typedef struct { uint16_t eventProps; uint32_t primIntMin, primIntMax; uint8_t primChanMap, peerAddrType, peerAddr[6], filterPolicy; int8_t txPower; uint8_t primPhy, secPhy, sid, zeroDelay; } GapAdv_params_t;
typedef struct { uint16_t advDataLen; uint8_t *advData; uint16_t scanRespDataLen; uint8_t *scanRespData; GapAdv_params_t *advParam; } BLEAppUtil_AdvInit_t;
typedef struct { int enableOptions; uint16_t durationOrMaxEvents; } BLEAppUtil_AdvStart_t;
typedef struct { uint8_t pad; } BLEAppUtil_msgHdr_t;
typedef void (*EventHandler_t)(uint32_t event, BLEAppUtil_msgHdr_t *pMsgData);
typedef struct { int handlerType; EventHandler_t pEventHandler; uint32_t eventMask; } BLEAppUtil_EventHandler_t;
typedef uint32_t uint32;
typedef void (*InvokeFromBLEAppUtilContext_t)(char *pData);
void *ICall_malloc(uint32_t n); void ICall_free(void *p);
bStatus_t BLEAppUtil_registerEventHandler(BLEAppUtil_EventHandler_t *h);
bStatus_t BLEAppUtil_invokeFunction(InvokeFromBLEAppUtilContext_t cb, char *pData);
bStatus_t BLEAppUtil_initAdvSet(uint8_t *h, const BLEAppUtil_AdvInit_t *init);
bStatus_t BLEAppUtil_advStart(uint8_t h, const BLEAppUtil_AdvStart_t *s);
bStatus_t BLEAppUtil_advStop(uint8_t h);
bStatus_t BLEAppUtil_advDestroy(uint8_t h, int opt);
bStatus_t GATTServApp_RegisterService(gattAttribute_t *a, uint16_t n, uint8_t k, const gattServiceCBs_t *cb);
void GATTServApp_InitCharCfg(uint16_t c, gattCharCfg_t *t);
bStatus_t GATTServApp_ProcessCharCfg(gattCharCfg_t *t, uint8_t *v, uint8_t auth, gattAttribute_t *a, uint16_t n, uint8_t task, pfnGATTReadAttrCB_t rd);
bStatus_t GATTServApp_ProcessCCCWriteReq(uint16_t c, gattAttribute_t *a, uint8_t *v, uint16_t len, uint16_t off, uint16_t valid);
bStatus_t GGS_SetParameter(uint8_t p, uint8_t len, void *v);
bStatus_t GAP_TerminateLinkReq(uint16_t c, uint8_t reason);
bStatus_t GAP_UpdateLinkParamReq(gapUpdateLinkParamReq_t *p);
bStatus_t GAPBondMgr_SetParameter(uint16_t p, uint8_t len, void *v);
bStatus_t GAPBondMgr_PasscodeRsp(uint16_t connectionHandle, uint8_t status, uint32_t passcode);
uint8_t *GAP_GetDevAddress(uint8_t real);
#endif
