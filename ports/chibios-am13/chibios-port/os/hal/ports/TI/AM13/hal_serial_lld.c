/*
    ChibiOS port to the TI AM13E230 (Cortex-M33). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/

/**
 * @file    TI/AM13/hal_serial_lld.c
 * @brief   AM13E230 UART (SERIAL) low level driver code.
 */

#include "hal.h"

#if (HAL_USE_SERIAL == TRUE) || defined(__DOXYGEN__)

#if (AM13_SERIAL_USE_UC4 == TRUE) || defined(__DOXYGEN__)
SerialDriver SD1;
#endif

static const SerialConfig default_config = {
  SERIAL_DEFAULT_BITRATE
};

#define RX_INTS   (DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR)
#define ERR_INTS  (DL_UART_INTERRUPT_OVERRUN_ERROR  |                       \
                   DL_UART_INTERRUPT_BREAK_ERROR    |                       \
                   DL_UART_INTERRUPT_PARITY_ERROR   |                       \
                   DL_UART_INTERRUPT_FRAMING_ERROR  |                       \
                   DL_UART_INTERRUPT_NOISE_ERROR)

static void set_error(SerialDriver *sdp, uint32_t st) {
  eventflags_t sts = 0;

  if ((st & DL_UART_INTERRUPT_OVERRUN_ERROR) != 0U)
    sts |= SD_OVERRUN_ERROR;
  if ((st & DL_UART_INTERRUPT_PARITY_ERROR) != 0U)
    sts |= SD_PARITY_ERROR;
  if ((st & DL_UART_INTERRUPT_FRAMING_ERROR) != 0U)
    sts |= SD_FRAMING_ERROR;
  if ((st & DL_UART_INTERRUPT_NOISE_ERROR) != 0U)
    sts |= SD_NOISE_ERROR;
  if ((st & DL_UART_INTERRUPT_BREAK_ERROR) != 0U)
    sts |= SD_BREAK_DETECTED;
  osalSysLockFromISR();
  chnAddFlagsI(sdp, sts);
  osalSysUnlockFromISR();
}

/* Output queue got data: the transmit-FIFO-below-threshold interrupt fills the FIFO. */
static void notify1(io_queue_t *qp) {
  SerialDriver *sdp = (SerialDriver *)qp->q_link;

  DL_UART_enableInterrupt(sdp->uart, DL_UART_INTERRUPT_TX);
}

#if (AM13_SERIAL_USE_UC4 == TRUE) || defined(__DOXYGEN__)
OSAL_IRQ_HANDLER(AM13_UC4_HANDLER) {

  OSAL_IRQ_PROLOGUE();
  sd_lld_serve_interrupt(&SD1);
  OSAL_IRQ_EPILOGUE();
}
#endif

void sd_lld_init(void) {

#if AM13_SERIAL_USE_UC4 == TRUE
  sdObjectInit(&SD1);
  iqObjectInit(&SD1.iqueue, SD1.ib, sizeof SD1.ib, NULL, &SD1);
  oqObjectInit(&SD1.oqueue, SD1.ob, sizeof SD1.ob, notify1, &SD1);
  SD1.uart  = UC4_INST_PTR;
  SD1.clock = AM13_UNICOMM_CLK;
  nvicEnableVector(AM13_UC4_NUMBER, AM13_SERIAL_UC4_PRIORITY);
#endif
}

void sd_lld_start(SerialDriver *sdp, const SerialConfig *config) {

  if (config == NULL) {
    config = &default_config;
  }

  DL_UART_disable(sdp->uart);
  DL_UART_configBaudRate(sdp->uart, sdp->clock, config->speed);
  DL_UART_enableFIFOs(sdp->uart);
  DL_UART_setRXFIFOThreshold(sdp->uart, DL_UART_RX_FIFO_LEVEL_NOT_EMPTY);
  DL_UART_setTXFIFOThreshold(sdp->uart, DL_UART_TX_FIFO_LEVEL_1_2_EMPTY);
  DL_UART_setRXInterruptTimeout(sdp->uart, 15U);
  DL_UART_clearInterruptStatus(sdp->uart, RX_INTS | ERR_INTS | DL_UART_INTERRUPT_TX);
  DL_UART_enableInterrupt(sdp->uart, RX_INTS | ERR_INTS);
  DL_UART_enable(sdp->uart);
}

void sd_lld_stop(SerialDriver *sdp) {

  if (sdp->state == SD_READY) {
    DL_UART_disableInterrupt(sdp->uart, RX_INTS | ERR_INTS | DL_UART_INTERRUPT_TX);
    DL_UART_disable(sdp->uart);
  }
}

/**
 * @brief   Common IRQ handler.
 */
void sd_lld_serve_interrupt(SerialDriver *sdp) {
  DL_UNICOMM_Inst_Regs *u = sdp->uart;
  uint32_t st = DL_UART_getEnabledInterruptStatus(u, 0xFFFFFFFFU);

  DL_UART_clearInterruptStatus(u, st & (RX_INTS | ERR_INTS));

  if ((st & ERR_INTS) != 0U) {
    set_error(sdp, st);
  }

  /* Drain the receive FIFO (byte arrival or the receive timeout). */
  while (!DL_UART_isRXFIFOEmpty(u)) {
    uint8_t b = DL_UART_receiveData(u);
    osalSysLockFromISR();
    sdIncomingDataI(sdp, b);
    osalSysUnlockFromISR();
  }

  /* Refill the transmit FIFO from the output queue. */
  if ((st & DL_UART_INTERRUPT_TX) != 0U) {
    while (!DL_UART_isTXFIFOFull(u)) {
      msg_t b;

      osalSysLockFromISR();
      b = oqGetI(&sdp->oqueue);
      osalSysUnlockFromISR();
      if (b < MSG_OK) {
        osalSysLockFromISR();
        chnAddFlagsI(sdp, CHN_OUTPUT_EMPTY);
        osalSysUnlockFromISR();
        DL_UART_disableInterrupt(u, DL_UART_INTERRUPT_TX);
        break;
      }
      DL_UART_transmitData(u, (uint8_t)b);
    }
  }
}

#endif /* HAL_USE_SERIAL == TRUE */
