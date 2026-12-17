// Copyright 2026 Fox Red Labs
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Test features of the LP-MSPM0G5187 keyboard:
//  - a deferred executor types FRL_TEST_STRING and Enter by itself (no hands) once the host has configured the device, then again every 3 s;
//  - raw HID command 0x01 echoes the packet, 0x02 returns counters (uptime, matrix scan rate, echoes, strings typed, key state), 0x03 types now.
#include "quantum.h"
#include "deferred_exec.h"
#include "raw_hid.h"
#include "usb_device_state.h"
#include "matrix.h"
#include "timer.h"
#include "eeprom.h"

#ifndef FRL_TEST_STRING
#    define FRL_TEST_STRING "FOXRED-G5187-QMK-TEST"
#endif

static uint32_t echoes;
static uint32_t typed;
static uint32_t cfg_ms;      // uptime when the host first configured the device
static uint32_t loops;       // passes through the main loop
static bool     type_now;
static uint32_t boots;       // boot counter kept in the wear-leveling EEPROM
#define BOOT_COUNTER_ADDR 500
static deferred_token type_token;

static uint32_t type_cb(uint32_t trigger_time, void *cb_arg) {
    (void)trigger_time;
    (void)cb_arg;
    if (usb_device_state_get_configure_state() != USB_DEVICE_STATE_CONFIGURED) {
        return 50; // not configured yet: look again in 50 ms
    }
    if (cfg_ms == 0) {
        cfg_ms = timer_read32();
        return 500; // give the host a moment to open the device
    }
    SEND_STRING(FRL_TEST_STRING "\n");
    typed++;
    return 3000;
}

void keyboard_post_init_kb(void) {
    boots = eeprom_read_dword((const uint32_t *)BOOT_COUNTER_ADDR) + 1;
    eeprom_update_dword((uint32_t *)BOOT_COUNTER_ADDR, boots);
    type_token = defer_exec(10, type_cb, NULL);
    keyboard_post_init_user();
}

void housekeeping_task_kb(void) {
    loops++;
    if (type_now) {
        type_now = false;
        SEND_STRING(FRL_TEST_STRING "\n");
        typed++;
    }
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

void raw_hid_receive(uint8_t *data, uint8_t length) {
    switch (data[0]) {
        case 0x01: // echo, with the packet counter written into bytes 1..4 of the reply is not done: the reply is the packet as it came
            echoes++;
            raw_hid_send(data, length);
            break;
        case 0x02: { // counters
            uint8_t r[32] = {0x02};
            put32(&r[1], timer_read32());
            put32(&r[5], get_matrix_scan_rate());
            put32(&r[9], echoes);
            put32(&r[13], typed);
            put32(&r[17], cfg_ms);
            put32(&r[21], loops);
            r[25] = (uint8_t)matrix_get_row(0);
            put32(&r[26], boots);
            raw_hid_send(r, sizeof r);
            break;
        }
        case 0x04: { // EEPROM write: [1]=offset (0..255 + 0x100 * [2]), [3]=length (<= 24), bytes from [4]
            uint16_t off = data[1] | (data[2] << 8);
            uint8_t  len = data[3] <= 24 ? data[3] : 24;
            if (off + len <= 496) eeprom_update_block(&data[4], (void *)(uintptr_t)off, len); else len = 0;
            data[3] = len;
            raw_hid_send(data, length);
            break;
        }
        case 0x05: { // EEPROM read, same fields; the reply carries the bytes from [4]
            uint16_t off = data[1] | (data[2] << 8);
            uint8_t  len = data[3] <= 24 ? data[3] : 24;
            if (off + len <= 496) eeprom_read_block(&data[4], (const void *)(uintptr_t)off, len); else len = 0;
            data[3] = len;
            raw_hid_send(data, length);
            break;
        }
        case 0x03:
            type_now = true;
            raw_hid_send(data, length);
            break;
        default:
            raw_hid_send(data, length);
            break;
    }
}

// There is no ROM-boot-loader jump on this port: a "reset to bootloader" key resets the chip.
void bootloader_jump(void) {
    NVIC_SystemReset();
}
