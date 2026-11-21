/* See fr_core.h. */
#include "fr_core.h"
#include "ti_msp_dl_config.h"
#include "../stm32hal_on_mspm0/fr_pincm_g3507.h"

static volatile uint32_t g_ms;
__attribute__((weak)) void SysTick_Handler(void) { g_ms++; }
uint32_t fr_ms(void) { return g_ms; }
void fr_delay_ms(uint32_t ms) { uint32_t t0 = g_ms; while ((uint32_t)(g_ms - t0) < ms + 1u) { } }
void fr_delay_us(uint32_t us) { while (us--) delay_cycles(FR_CPUCLK_HZ / 1000000u); }

void fr_core_init(void) {
  static int done; if (done) return; done = 1;
  SYSCFG_DL_init();                                  /* the SysConfig default clock tree: 32 MHz */
  DL_GPIO_reset(GPIOA); DL_GPIO_reset(GPIOB);
  DL_GPIO_enablePower(GPIOA); DL_GPIO_enablePower(GPIOB);
  delay_cycles(16);
  SysTick_Config(FR_CPUCLK_HZ / 1000u);
}

int fr_pincm(GPIO_Regs *port, int pin) { return (port == GPIOA ? FR_PINCM_A[pin & 31] : FR_PINCM_B[pin & 31]) - 1; }
void fr_gpio_out(GPIO_Regs *port, int pin, int level) {
  int pc = fr_pincm(port, pin); if (pc < 0) return;
  if (level) DL_GPIO_setPins(port, 1u << pin); else DL_GPIO_clearPins(port, 1u << pin);
  DL_GPIO_initDigitalOutputFeatures(pc, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_NONE, DL_GPIO_DRIVE_STRENGTH_LOW, DL_GPIO_HIZ_DISABLE);
  DL_GPIO_enableOutput(port, 1u << pin);
  IOMUX->SECCFG.PINCM[pc] |= IOMUX_PINCM_INENA_ENABLE;            /* keep the input buffer on so a read-back works */
}
void fr_gpio_in(GPIO_Regs *port, int pin, int pull) {
  int pc = fr_pincm(port, pin); if (pc < 0) return;
  DL_GPIO_disableOutput(port, 1u << pin);
  DL_GPIO_initDigitalInputFeatures(pc, DL_GPIO_INVERSION_DISABLE,
      pull == 1 ? DL_GPIO_RESISTOR_PULL_UP : pull == 2 ? DL_GPIO_RESISTOR_PULL_DOWN : DL_GPIO_RESISTOR_NONE, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
}
void fr_gpio_edge(GPIO_Regs *port, int pin, int edge) {
  volatile uint32_t *pol = pin < 16 ? &port->POLARITY15_0 : &port->POLARITY31_16;
  int sh = (pin & 15) * 2;
  *pol = (*pol & ~(3u << sh)) | ((uint32_t)edge << sh);
  DL_GPIO_clearInterruptStatus(port, 1u << pin);
  DL_GPIO_enableInterrupt(port, 1u << pin);
}

void fr_uart0_init(const fr_uart_cfg_t *c) {
  DL_UART_Main_reset(UART0); DL_UART_Main_enablePower(UART0); delay_cycles(16);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UART0_TX);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22, IOMUX_PINCM22_PF_UART0_RX);
  static const DL_UART_Main_ClockConfig cc = { .clockSel = DL_UART_MAIN_CLOCK_BUSCLK, .divideRatio = DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
  DL_UART_Main_setClockConfig(UART0, &cc);
  DL_UART_Main_Config k = { .mode = DL_UART_MAIN_MODE_NORMAL, .direction = DL_UART_MAIN_DIRECTION_TX_RX, .flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE,
    .parity = c->parity == 1 ? DL_UART_MAIN_PARITY_EVEN : c->parity == 2 ? DL_UART_MAIN_PARITY_ODD : DL_UART_MAIN_PARITY_NONE,
    .wordLength = c->bits7 ? DL_UART_MAIN_WORD_LENGTH_7_BITS : DL_UART_MAIN_WORD_LENGTH_8_BITS,
    .stopBits = c->two_stop ? DL_UART_MAIN_STOP_BITS_TWO : DL_UART_MAIN_STOP_BITS_ONE };
  DL_UART_Main_init(UART0, &k);
  DL_UART_Main_setOversampling(UART0, DL_UART_OVERSAMPLING_RATE_16X);
  uint32_t baud = c->baud ? c->baud : 115200u;
  uint32_t x = (FR_CPUCLK_HZ * 4u + baud / 2u) / baud;          /* clk / (16 * baud) in 1/64 units */
  DL_UART_Main_setBaudRateDivisor(UART0, x >> 6, x & 63u);
  DL_UART_Main_enableFIFOs(UART0);
  DL_UART_Main_setRXFIFOThreshold(UART0, DL_UART_MAIN_RX_FIFO_LEVEL_ONE_ENTRY);
  DL_UART_Main_setTXFIFOThreshold(UART0, DL_UART_MAIN_TX_FIFO_LEVEL_EMPTY);
  if (c->loopback) DL_UART_Main_enableLoopbackMode(UART0);
  DL_UART_Main_enable(UART0);
}
void fr_uart0_put(uint8_t b) { while (DL_UART_Main_isTXFIFOFull(UART0)) { } DL_UART_Main_transmitData(UART0, b); }
int fr_uart0_get(uint8_t *b) { if (DL_UART_Main_isRXFIFOEmpty(UART0)) return 0; *b = DL_UART_Main_receiveData(UART0); return 1; }
void fr_uart0_flush(void) { while (DL_UART_Main_isBusy(UART0)) { } }

void fr_spi1_init(const fr_spi_cfg_t *c) {
  DL_SPI_reset(SPI1); DL_SPI_enablePower(SPI1); delay_cycles(16);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM26, IOMUX_PINCM26_PF_SPI1_SCLK);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM25, IOMUX_PINCM25_PF_SPI1_PICO);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM24, IOMUX_PINCM24_PF_SPI1_POCI);
  static const DL_SPI_ClockConfig cc = { .clockSel = DL_SPI_CLOCK_BUSCLK, .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1 };
  DL_SPI_setClockConfig(SPI1, &cc);
  DL_SPI_Config k = { .mode = DL_SPI_MODE_CONTROLLER, .frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA0, .parity = DL_SPI_PARITY_NONE,
                      .dataSize = DL_SPI_DATA_SIZE_8, .bitOrder = c->lsb ? DL_SPI_BIT_ORDER_LSB_FIRST : DL_SPI_BIT_ORDER_MSB_FIRST, .chipSelectPin = DL_SPI_CHIP_SELECT_0 };
  if (!c->cpol && c->cpha) k.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA1;
  if (c->cpol && !c->cpha) k.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA0;
  if (c->cpol && c->cpha)  k.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA1;
  if (c->bits >= 4 && c->bits <= 16) k.dataSize = (DL_SPI_DATA_SIZE)(c->bits - 1u);
  DL_SPI_init(SPI1, &k);
  uint32_t baud = c->baud ? c->baud : 1000000u;                  /* f = clk / (2 * (SCR + 1)) */
  uint32_t scr = FR_CPUCLK_HZ / (2u * baud); scr = scr ? scr - 1u : 0u; if (scr > 1023u) scr = 1023u;
  DL_SPI_setBitRateSerialClockDivider(SPI1, scr);
  if (c->loopback) DL_SPI_enableLoopbackMode(SPI1);
  DL_SPI_enable(SPI1);
}
uint32_t fr_spi1_xfer(uint32_t tx) {
  DL_SPI_transmitData16(SPI1, (uint16_t)tx);
  while (DL_SPI_isRXFIFOEmpty(SPI1)) { }
  return DL_SPI_receiveData16(SPI1);
}

void fr_i2c1_init(uint32_t hz) {
  DL_I2C_reset(I2C1); DL_I2C_enablePower(I2C1); delay_cycles(16);
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM16, IOMUX_PINCM16_PF_I2C1_SDA, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM15, IOMUX_PINCM15_PF_I2C1_SCL, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_enableHiZ(IOMUX_PINCM16); DL_GPIO_enableHiZ(IOMUX_PINCM15);
  static const DL_I2C_ClockConfig cc = { .clockSel = DL_I2C_CLOCK_BUSCLK, .divideRatio = DL_I2C_CLOCK_DIVIDE_1 };
  DL_I2C_setClockConfig(I2C1, &cc);
  DL_I2C_disableAnalogGlitchFilter(I2C1);
  if (!hz) hz = 100000u;
  DL_I2C_setTimerPeriod(I2C1, (uint8_t)(FR_CPUCLK_HZ / (10u * hz) - 1u));
  DL_I2C_enableControllerClockStretching(I2C1);
  DL_I2C_setControllerTXFIFOThreshold(I2C1, DL_I2C_TX_FIFO_LEVEL_BYTES_1);
  DL_I2C_setControllerRXFIFOThreshold(I2C1, DL_I2C_RX_FIFO_LEVEL_BYTES_1);
  DL_I2C_enableController(I2C1);
}
