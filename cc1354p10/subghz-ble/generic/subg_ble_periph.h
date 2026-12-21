/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg_ble_periph: a minimal BLE peripheral on TI's BLE5-Stack (host and
 * controller on chip, ICall, FreeRTOS): one connectable legacy advertising
 * set, one connection, the subg_ble_svc GATT service. It registers the BLE
 * stack with subg_dmm before the stack opens the radio and reports its state
 * (advertising, connecting, connected) to the sharing policy.
 *
 * Generic layer: no Thread, no application code.
 */
#ifndef SUBG_BLE_PERIPH_H_
#define SUBG_BLE_PERIPH_H_

#include <stdbool.h>
#include <stdint.h>

#include "subg_ble_svc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    SUBG_BLE_EVT_READY = 0,    /* stack initialised, address known */
    SUBG_BLE_EVT_ADV_ON,       /* controller reports advertising started */
    SUBG_BLE_EVT_ADV_OFF,      /* controller reports advertising stopped */
    SUBG_BLE_EVT_CONNECTED,    /* arg = connection interval, 1.25 ms units */
    SUBG_BLE_EVT_PARAM_UPDATE, /* arg = connection interval, 1.25 ms units */
    SUBG_BLE_EVT_DISCONNECTED, /* arg = HCI reason */
    SUBG_BLE_EVT_ERROR,        /* arg = (step << 8) | stack status */
} subg_ble_evt_t;

typedef struct
{
    bool advertise_at_start; /* start advertising as soon as the stack is ready */
    bool readvertise;        /* advertise again after a disconnect */
    /* Called in the BLE application task. May be NULL. */
    void (*on_event)(subg_ble_evt_t evt, uint32_t arg);
    subg_ble_svc_cbs_t svc;
} subg_ble_periph_cfg_t;

typedef struct
{
    bool     ready;
    bool     adv_wanted;
    bool     adv_on;
    bool     connected;
    uint16_t conn_interval; /* 1.25 ms units, 0 when not connected */
    uint8_t  addr[6];       /* identity address, least significant byte first */
    uint32_t adv_starts;    /* GAP_EVT_ADV_START_AFTER_ENABLE count */
    uint32_t connects;
    uint32_t disconnects;
    uint8_t  last_disc_reason;
    uint32_t errors;
} subg_ble_periph_status_t;

/* Create the BLE application task. Call from main() before the scheduler
 * starts, after subg_dmm_open(). */
void subg_ble_periph_start(const subg_ble_periph_cfg_t *cfg);

/* Ask for advertising on or off. May be called from any task. */
void subg_ble_periph_advertise(bool on);

/* Ask to drop the connection, if any. May be called from any task. */
void subg_ble_periph_disconnect(void);

void subg_ble_periph_get_status(subg_ble_periph_status_t *out);

/* Start-up order with the other stack (compiled with
 * SUBG_BLE_STACK_BEFORE_THREAD, otherwise returns at once). The other stack's
 * task calls this once, after its platform layer is up (drivers open, random
 * number driver initialised) and before it starts its own stack. It returns
 * when the BLE stack task has finished TI's stack set-up (stack_main's
 * critical section), or after 3 s whatever happened. See README.md, "Start-up". */
void subg_ble_periph_wait_stack_up(void);

#ifdef __cplusplus
}
#endif
#endif /* SUBG_BLE_PERIPH_H_ */
