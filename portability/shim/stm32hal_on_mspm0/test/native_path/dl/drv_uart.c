/* Logger driver on DriverLib: UART0 on PA10 (TX) and PA11 (RX), 115200 8N1, blocking transmit. */
#include "ti_msp_dl_config.h"
#include "../drv.h"
static uint32_t total;
void log_init(void) {
  DL_UART_Main_reset(UART0); DL_UART_Main_enablePower(UART0); delay_cycles(16);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UART0_TX);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22, IOMUX_PINCM22_PF_UART0_RX);
  static const DL_UART_Main_ClockConfig cc = { .clockSel = DL_UART_MAIN_CLOCK_BUSCLK, .divideRatio = DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
  DL_UART_Main_setClockConfig(UART0, &cc);
  static const DL_UART_Main_Config c = { .mode = DL_UART_MAIN_MODE_NORMAL, .direction = DL_UART_MAIN_DIRECTION_TX_RX, .flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE,
                                         .parity = DL_UART_MAIN_PARITY_NONE, .wordLength = DL_UART_MAIN_WORD_LENGTH_8_BITS, .stopBits = DL_UART_MAIN_STOP_BITS_ONE };
  DL_UART_Main_init(UART0, &c);
  DL_UART_Main_configBaudRate(UART0, CPUCLK_FREQ, 115200);   /* ULPCLK runs at the CPU clock in SysConfig's default clock set-up */
  DL_UART_Main_enableFIFOs(UART0);
  DL_UART_Main_enable(UART0);
}
int log_write(const char *s, uint16_t n) {
  DL_UART_Main_clearInterruptStatus(UART0, DL_UART_MAIN_INTERRUPT_EOT_DONE);
  for (uint16_t i = 0; i < n; i++) {
    uint32_t spin = 0;
    while (DL_UART_Main_isTXFIFOFull(UART0)) if (++spin > 2000000u) return 1;
    DL_UART_Main_transmitData(UART0, (uint8_t)s[i]);
  }
  uint32_t spin = 0;
  while (!DL_UART_Main_getRawInterruptStatus(UART0, DL_UART_MAIN_INTERRUPT_EOT_DONE)) if (++spin > 2000000u) return 1;
  total += n; return 0;
}
uint32_t log_total(void) { return total; }
