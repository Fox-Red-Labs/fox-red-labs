/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/* subg base case: application pieces shared between main.c and subg_base_app.c. */
#ifndef SUBG_BASE_APP_H_
#define SUBG_BASE_APP_H_

#ifdef __cplusplus
extern "C" {
#endif

/* FreeRTOS task: OpenThread with the CLI. */
void subg_base_thread_task(void *arg);

/* Create the BLE peripheral with this application's callbacks. */
void subg_base_ble_start(void);

#ifdef __cplusplus
}
#endif
#endif /* SUBG_BASE_APP_H_ */
