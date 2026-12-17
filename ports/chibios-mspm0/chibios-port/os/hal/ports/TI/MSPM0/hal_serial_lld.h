/*
    ChibiOS port to the TI MSPM0G518x (Cortex-M0+). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/

/**
 * @file    TI/MSPM0/hal_serial_lld.h
 * @brief   MSPM0G518x UART (SERIAL) low level driver header.
 *
 * SD1 is the UNICOMM block UC0 in UART mode (PA10 TX, PA11 RX, the LaunchPad kit's
 * back-channel; jumpers J101 in place). Pin mux, clock and power come from the SysConfig code; the
 * driver sets the baud rate, the FIFO levels and the interrupts.
 */

#ifndef HAL_SERIAL_LLD_H
#define HAL_SERIAL_LLD_H

#if (HAL_USE_SERIAL == TRUE) || defined(__DOXYGEN__)

#include <ti/driverlib/driverlib.h>

#define SERIAL_ADVANCED_BUFFERING_SUPPORT   TRUE

/** @brief UC0 as SD1. */
#if !defined(MSPM0_SERIAL_USE_UC0) || defined(__DOXYGEN__)
#define MSPM0_SERIAL_USE_UC0                 FALSE
#endif

#if !defined(MSPM0_SERIAL_UC0_PRIORITY) || defined(__DOXYGEN__)
#define MSPM0_SERIAL_UC0_PRIORITY            12
#endif

#if MSPM0_SERIAL_USE_UC0 && !defined(MSPM0_UC0_HANDLER)
#define MSPM0_UC0_HANDLER                    UC0_IRQHandler
#define MSPM0_UC0_NUMBER                     UC0_INT_IRQn
#endif

/** @brief Serial driver configuration structure. */
typedef struct hal_serial_config {
  /** @brief Bit rate. */
  uint32_t                  speed;
  /* End of the mandatory fields.*/
} SerialConfig;

#define _serial_driver_data                                                 \
  _base_asynchronous_channel_data                                           \
  /* Driver state.*/                                                        \
  sdstate_t                 state;                                          \
  /* Input queue.*/                                                         \
  input_queue_t             iqueue;                                         \
  /* Output queue.*/                                                        \
  output_queue_t            oqueue;                                         \
  /* Input circular buffer.*/                                               \
  uint8_t                   ib[SERIAL_BUFFERS_SIZE];                        \
  /* Output circular buffer.*/                                              \
  uint8_t                   ob[SERIAL_BUFFERS_SIZE];                        \
  /* End of the mandatory fields.*/                                         \
  /* UNICOMM block.*/                                                       \
  UNICOMM_Inst_Regs      *uart;                                          \
  /* Input clock of the block.*/                                            \
  uint32_t                  clock;

#if (MSPM0_SERIAL_USE_UC0 == TRUE) && !defined(__DOXYGEN__)
extern SerialDriver SD1;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void sd_lld_init(void);
  void sd_lld_start(SerialDriver *sdp, const SerialConfig *config);
  void sd_lld_stop(SerialDriver *sdp);
  void sd_lld_serve_interrupt(SerialDriver *sdp);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_SERIAL == TRUE */

#endif /* HAL_SERIAL_LLD_H */
