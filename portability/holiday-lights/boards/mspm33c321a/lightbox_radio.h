/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * The light box's radio: TI's CC1407P host driver on the 2-GFSK 50 kbps profile at 915 MHz (the gfsk50 profile of
 * link/PROTOCOL.md), -5 dBm. The node listens in 250 ms receive windows and sends when something is queued. */
#ifndef LIGHTBOX_RADIO_H
#define LIGHTBOX_RADIO_H
#include <stdint.h>

#define LBR_RX_MAX 60u          /* longest packet kept: a command is at most 54 bytes */

enum { LBR_ABSENT = 0, LBR_UP = 1, LBR_FAILED = -1 };

/* From the board: milliseconds since power-on. */
extern uint32_t lb_millis(void);

typedef void (*lbr_rx_fn)(const uint8_t *pkt, unsigned n, int8_t rssi);

/* Probe for the radio (reset it, look for the ready level on POCI after chip select), then open the driver and store the
 * profile. Returns LBR_UP, LBR_ABSENT (nothing answers: the box runs without a radio) or LBR_FAILED. Takes about 2 s. */
int lbr_init(lbr_rx_fn rx);
/* Queue a packet to be sent `delay_ms` from now. Returns 0, or -1 when the queue is full or the radio is not up. */
int lbr_send(const uint8_t *pkt, unsigned n, uint32_t delay_ms);
/* Call from the main loop: delivers received packets to the callback, sends what is due, keeps a receive window open. */
void lbr_poll(void);
/* Counters for the console: sent, send failures, packets received, radio restarts. */
void lbr_stats(uint32_t *sent, uint32_t *failed, uint32_t *received, uint32_t *restarts);
int lbr_state(void);
#endif
