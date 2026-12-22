/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg_ble_svc: see subg_ble_svc.h. TI BLE5-Stack (ICall) GATT server API.
 */
#include "subg_ble_svc.h"

#include <string.h>

#include <icall.h>
#include "icall_ble_api.h"

/* 73756267-xxxx-4253-6261-736530303031, least significant byte first (a placeholder base). */
#define SUBG_UUID(x)                                                                              \
    {                                                                                             \
        0x31, 0x30, 0x30, 0x30, 0x65, 0x73, 0x61, 0x62, 0x53, 0x42, LO_UINT16(x), HI_UINT16(x),   \
            0x67, 0x62, 0x75, 0x73                                                                \
    }

static CONST uint8_t sServUuid[ATT_UUID_SIZE]    = SUBG_UUID(0x0001);
static CONST uint8_t sStateUuid[ATT_UUID_SIZE]   = SUBG_UUID(0x0002);
static CONST uint8_t sControlUuid[ATT_UUID_SIZE] = SUBG_UUID(0x0003);

static CONST gattAttrType_t sService = {ATT_UUID_SIZE, sServUuid};

static uint8_t sStateProps   = GATT_PROP_READ;
static uint8_t sControlProps = GATT_PROP_WRITE;
static uint8_t sStateVal[SUBG_BLE_SVC_STATE_MAX];
static uint8_t sControlVal[SUBG_BLE_SVC_CONTROL_MAX];

static subg_ble_svc_cbs_t sCbs;

static gattAttribute_t sAttrTbl[] = {
    /* Service declaration */
    {{ATT_BT_UUID_SIZE, primaryServiceUUID}, GATT_PERMIT_READ, 0, (uint8_t *)&sService},
    /* state: declaration, value */
    {{ATT_BT_UUID_SIZE, characterUUID}, GATT_PERMIT_READ, 0, &sStateProps},
    {{ATT_UUID_SIZE, sStateUuid}, GATT_PERMIT_READ, 0, sStateVal},
    /* control: declaration, value */
    {{ATT_BT_UUID_SIZE, characterUUID}, GATT_PERMIT_READ, 0, &sControlProps},
    {{ATT_UUID_SIZE, sControlUuid}, GATT_PERMIT_WRITE, 0, sControlVal},
};

static bStatus_t readAttrCB(uint16_t connHandle, gattAttribute_t *pAttr, uint8_t *pValue, uint16_t *pLen,
                            uint16_t offset, uint16_t maxLen, uint8_t method)
{
    (void)connHandle;
    (void)method;

    if (pAttr->type.len == ATT_UUID_SIZE && memcmp(pAttr->type.uuid, sStateUuid, ATT_UUID_SIZE) == 0)
    {
        uint8_t  buf[SUBG_BLE_SVC_STATE_MAX];
        uint16_t len = 0;

        if (sCbs.read_state != NULL)
        {
            len = sCbs.read_state(buf);
        }
        if (len > SUBG_BLE_SVC_STATE_MAX)
        {
            len = SUBG_BLE_SVC_STATE_MAX;
        }
        if (offset > len)
        {
            return ATT_ERR_INVALID_OFFSET;
        }
        len -= offset;
        if (len > maxLen)
        {
            len = maxLen;
        }
        memcpy(pValue, buf + offset, len);
        *pLen = len;
        return SUCCESS;
    }

    *pLen = 0;
    return ATT_ERR_ATTR_NOT_FOUND;
}

static bStatus_t writeAttrCB(uint16_t connHandle, gattAttribute_t *pAttr, uint8_t *pValue, uint16_t len,
                             uint16_t offset, uint8_t method)
{
    (void)connHandle;
    (void)method;

    if (pAttr->type.len == ATT_UUID_SIZE && memcmp(pAttr->type.uuid, sControlUuid, ATT_UUID_SIZE) == 0)
    {
        if (offset != 0)
        {
            return ATT_ERR_ATTR_NOT_LONG;
        }
        if (len == 0 || len > SUBG_BLE_SVC_CONTROL_MAX)
        {
            return ATT_ERR_INVALID_VALUE_SIZE;
        }
        memcpy(sControlVal, pValue, len);
        if (sCbs.on_control != NULL)
        {
            sCbs.on_control(sControlVal, len);
        }
        return SUCCESS;
    }

    return ATT_ERR_ATTR_NOT_FOUND;
}

static CONST gattServiceCBs_t sServiceCBs = {readAttrCB, writeAttrCB, NULL};

uint8_t subg_ble_svc_add(const subg_ble_svc_cbs_t *cbs)
{
    if (cbs != NULL)
    {
        sCbs = *cbs;
    }
    return GATTServApp_RegisterService(sAttrTbl, GATT_NUM_ATTRS(sAttrTbl), GATT_MAX_ENCRYPT_KEY_SIZE,
                                       &sServiceCBs);
}
