/* A small DLMS/COSEM electricity-meter server over HDLC on a UART, written against ST's HAL names. */
#ifndef METER_APP_H
#define METER_APP_H
#include <stdint.h>
#include "meter_port.h"

typedef struct {
  uint32_t rx_bytes, tx_bytes, frames_out, captures, store_errors, ic_saves;
  uint32_t energy_wh;            /* register 1.0.1.8.0.255 */
  uint32_t last_ic;              /* server invocation counter */
} meter_stats_t;

/* flash_base: first byte of the store (METER_STORE_PAGES pages). Call after HAL_UART_Init and HAL_RTC_Init. */
int  meter_init(UART_HandleTypeDef *uart, RTC_HandleTypeDef *rtc, uint32_t flash_base);
void meter_poll(void);                         /* call from the main loop; never blocks longer than about 2 ms */
void meter_set_sim_power_w(uint32_t watts);    /* stands in for the metrology front end */
void meter_set_capture_period_s(uint32_t s);   /* load profile period; 900 by default */
const meter_stats_t *meter_stats(void);
int  meter_keys_provisioned(void);             /* 1 when the key record in flash was valid (or the demo keys are built in) */
#endif
