/*
    ChibiOS port to the TI MSPM0G518x (Cortex-M0+). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/

/**
 * @file    TI/MSPM0/hal_serial_lld.c
 * @brief   MSPM0G518x UART (SERIAL) low level driver code.
 */

#include "hal.h"

#if (HAL_USE_SERIAL == TRUE) || defined(__DOXYGEN__)

#if (MSPM0_SERIAL_USE_UC0 == TRUE) || defined(__DOXYGEN__)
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

#if (MSPM0_SERIAL_USE_UC0 == TRUE) || defined(__DOXYGEN__)
OSAL_IRQ_HANDLER(MSPM0_UC0_HANDLER) {

  OSAL_IRQ_PROLOGUE();
  sd_lld_serve_interrupt(&SD1);
  OSAL_IRQ_EPILOGUE();
}
#endif

void sd_lld_init(void) {

#if MSPM0_SERIAL_USE_UC0 == TRUE
  sdObjectInit(&SD1);
  iqObjectInit(&SD1.iqueue, SD1.ib, sizeof SD1.ib, NULL, &SD1);
  oqObjectInit(&SD1.oqueue, SD1.ob, sizeof SD1.ob, notify1, &SD1);
  SD1.uart  = UC0;
  SD1.clock = MSPM0_UART_CLK;
  nvicEnableVector(MSPM0_UC0_NUMBER, MSPM0_SERIAL_UC0_PRIORITY);
#endif
}

void sd_lld_start(SerialDriver *sdp, const SerialConfig *config) {

  if (config == NULL) {
    config = &default_config;
  }

  DL_UART_disable(sdp->uart);
  {
    /* 16x oversampling: divisor = clock / (16 x speed), integer part and 6-bit fraction (rounded). */
    uint32_t d16 = 16U * config->speed;
    uint32_t ibrd = sdp->clock / d16;
    uint32_t fbrd = (((sdp->clock % d16) * 64U) + (d16 / 2U)) / d16;
    DL_UART_setOversampling(sdp->uart, DL_UART_OVERSAMPLING_RATE_16X);
    DL_UART_setBaudRateDivisor(sdp->uart, ibrd, fbrd);
  }
  DL_UART_enableFIFOs(sdp->uart);
  DL_UART_setRXFIFOThreshold(sdp->uart, DL_UART_RX_FIFO_LEVEL_ONE_ENTRY);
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
  UNICOMM_Inst_Regs *u = sdp->uart;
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
