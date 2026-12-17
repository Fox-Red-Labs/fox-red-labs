/*
    ChibiOS port to the TI AM13E230 (Cortex-M33). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/

/**
 * @file    TI/AM13/hal_serial_lld.h
 * @brief   AM13E230 UART (SERIAL) low level driver header.
 *
 * SD1 is the UNICOMM block UC4 in UART mode (PA0 TX, PA1 RX, the LaunchPad kit's
 * back-channel). Pin mux, clock and power come from the SysConfig code; the
 * driver sets the baud rate, the FIFO levels and the interrupts.
 */

#ifndef HAL_SERIAL_LLD_H
#define HAL_SERIAL_LLD_H

#if (HAL_USE_SERIAL == TRUE) || defined(__DOXYGEN__)

#include "device.h"
#include "dl_unicommuart.h"

#define SERIAL_ADVANCED_BUFFERING_SUPPORT   TRUE

/** @brief UC4 as SD1. */
#if !defined(AM13_SERIAL_USE_UC4) || defined(__DOXYGEN__)
#define AM13_SERIAL_USE_UC4                 FALSE
#endif

#if !defined(AM13_SERIAL_UC4_PRIORITY) || defined(__DOXYGEN__)
#define AM13_SERIAL_UC4_PRIORITY            12
#endif

#if AM13_SERIAL_USE_UC4 && !defined(AM13_UC4_HANDLER)
#define AM13_UC4_HANDLER                    UC4_IRQHandler
#define AM13_UC4_NUMBER                     UC4_INT_IRQn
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
  DL_UNICOMM_Inst_Regs      *uart;                                          \
  /* Input clock of the block.*/                                            \
  uint32_t                  clock;

#if (AM13_SERIAL_USE_UC4 == TRUE) && !defined(__DOXYGEN__)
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
