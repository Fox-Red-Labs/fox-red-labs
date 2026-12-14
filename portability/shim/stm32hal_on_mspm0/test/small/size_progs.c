/* Four small programs for the size table (SIZES.md), each written twice: the STM32 HAL way (-DUSE_HAL, built against the layer) and the TI DriverLib way
   (no -DUSE_HAL, built without the layer by build_dl.sh). Same behaviour, same chip timer, same pins.
   -DPROG_BLINK, -DPROG_UART, -DPROG_TIMER or -DPROG_ADC picks one. Board: -DFR_BOARD_L1306 or -DFR_BOARD_C1104. */
#include <stdio.h>
#ifdef USE_HAL
#include "stm32_hal_mspm0.h"
#else
#include <ti/driverlib/driverlib.h>
#endif
#ifdef FR_BOARD_L1306
#define LED_PIN 0u              /* LED1 on PA0 */
#define DL_LED_PINCM IOMUX_PINCM1
#define DL_TIM TIMG4
#define DL_TIM_IRQn TIMG4_INT_IRQn
#define DL_TIM_IRQHandler TIMG4_IRQHandler
#define DL_UTX_PINCM IOMUX_PINCM9
#define DL_UTX_PF IOMUX_PINCM9_PF_UART0_TX
#define DL_URX_PINCM IOMUX_PINCM10
#define DL_URX_PF IOMUX_PINCM10_PF_UART0_RX
#else
#define LED_PIN 22u             /* LED1 on PA22 */
#define DL_LED_PINCM IOMUX_PINCM23
#define DL_TIM TIMA0
#define DL_TIM_IRQn TIMA0_INT_IRQn
#define DL_TIM_IRQHandler TIMA0_IRQHandler
#define DL_UTX_PINCM IOMUX_PINCM28
#define DL_UTX_PF IOMUX_PINCM28_PF_UART0_TX
#define DL_URX_PINCM IOMUX_PINCM27
#define DL_URX_PF IOMUX_PINCM27_PF_UART0_RX
#endif
volatile uint32_t sink;

#ifdef USE_HAL
static void led_init(void) { GPIO_InitTypeDef g = {0}; g.Pin = 1u << LED_PIN; g.Mode = GPIO_MODE_OUTPUT_PP; HAL_GPIO_Init(GPIOA, &g); }
static void led_toggle(void) { HAL_GPIO_TogglePin(GPIOA, 1u << LED_PIN); }
static UART_HandleTypeDef huart;
static void uart_init(void) { huart.Instance = USART2; huart.Init.BaudRate = 115200; huart.Init.WordLength = UART_WORDLENGTH_8B; huart.Init.StopBits = UART_STOPBITS_1; huart.Init.Parity = UART_PARITY_NONE; huart.Init.Mode = UART_MODE_TX_RX; HAL_UART_Init(&huart); }
int fputc(int ch, FILE *f) { (void)f; HAL_UART_Transmit(&huart, (uint8_t *)&ch, 1, HAL_MAX_DELAY); return ch; }
__attribute__((weak)) int fputs(const char *s, FILE *f) { (void)f; while (*s) fputc(*s++, 0); return 0; }
static TIM_HandleTypeDef htim;
#ifdef PROG_TIMER
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; led_toggle(); }
#endif
static void tim_start(void) { htim.Instance = TIM2; htim.Init.Prescaler = 3199; htim.Init.Period = 9999; htim.Init.CounterMode = TIM_COUNTERMODE_UP; HAL_TIM_Base_Init(&htim); HAL_TIM_Base_Start_IT(&htim); }
static ADC_HandleTypeDef hadc;
static uint32_t adc_read(void) {
  ADC_ChannelConfTypeDef c = {0};
  hadc.Instance = ADC1; HAL_ADC_Init(&hadc);
  c.Channel = ADC_CHANNEL_TEMPSENSOR; c.Rank = 1; c.SamplingTime = ADC_SAMPLETIME_DEFAULT; HAL_ADC_ConfigChannel(&hadc, &c);
  HAL_ADC_Start(&hadc); HAL_ADC_PollForConversion(&hadc, 100); return HAL_ADC_GetValue(&hadc);
}
#define DELAY(ms) HAL_Delay(ms)
#define SYS_INIT() do { SYSCFG_DL_init(); HAL_Init(); } while (0)
#else
#include "ti_msp_dl_config.h"
static void led_init(void) { DL_GPIO_reset(GPIOA); DL_GPIO_enablePower(GPIOA); delay_cycles(16); DL_GPIO_initDigitalOutput(DL_LED_PINCM); DL_GPIO_enableOutput(GPIOA, 1u << LED_PIN); }
static void led_toggle(void) { DL_GPIO_togglePins(GPIOA, 1u << LED_PIN); }
static void uart_init(void) {
  DL_UART_Main_reset(UART0); DL_UART_Main_enablePower(UART0); delay_cycles(16);
  DL_GPIO_initPeripheralOutputFunction(DL_UTX_PINCM, DL_UTX_PF); DL_GPIO_initPeripheralInputFunction(DL_URX_PINCM, DL_URX_PF);
  static const DL_UART_Main_ClockConfig cc = { .clockSel = DL_UART_MAIN_CLOCK_BUSCLK, .divideRatio = DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
  DL_UART_Main_setClockConfig(UART0, &cc);
  static const DL_UART_Main_Config c = { .mode = DL_UART_MAIN_MODE_NORMAL, .direction = DL_UART_MAIN_DIRECTION_TX_RX, .flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE, .parity = DL_UART_MAIN_PARITY_NONE, .wordLength = DL_UART_MAIN_WORD_LENGTH_8_BITS, .stopBits = DL_UART_MAIN_STOP_BITS_ONE };
  DL_UART_Main_init(UART0, &c); DL_UART_Main_setOversampling(UART0, DL_UART_OVERSAMPLING_RATE_16X);
  uint32_t x = (CPUCLK_FREQ * 4u + 115200u / 2u) / 115200u; DL_UART_Main_setBaudRateDivisor(UART0, x >> 6, x & 63u);
  DL_UART_Main_enableFIFOs(UART0); DL_UART_Main_enable(UART0);
}
__attribute__((weak)) int fputc(int ch, FILE *f) { (void)f; DL_UART_Main_transmitDataBlocking(UART0, (uint8_t)ch); return ch; }
__attribute__((weak)) int fputs(const char *s, FILE *f) { (void)f; while (*s) fputc(*s++, 0); return 0; }
static void tim_start(void) {
  DL_Timer_reset(DL_TIM); DL_Timer_enablePower(DL_TIM); delay_cycles(16);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 255 };
  DL_Timer_setClockConfig(DL_TIM, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 12499, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(DL_TIM, &tc);
  DL_Timer_enableInterrupt(DL_TIM, DL_TIMER_INTERRUPT_ZERO_EVENT); NVIC_EnableIRQ(DL_TIM_IRQn);
  DL_Timer_enableClock(DL_TIM); DL_Timer_startCounter(DL_TIM);
}
void DL_TIM_IRQHandler(void) { if (DL_Timer_getPendingInterrupt(DL_TIM) == DL_TIMER_IIDX_ZERO) led_toggle(); }
static uint32_t adc_read(void) {
  DL_ADC12_reset(ADC0); DL_ADC12_enablePower(ADC0); delay_cycles(16);
  DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(ADC0, &cc);
  DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0, 11, DL_ADC12_REFERENCE_VOLTAGE_VDDA, DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
  DL_ADC12_setSampleTime0(ADC0, 1600);
  DL_ADC12_initSeqSample(ADC0, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, DL_ADC12_TRIG_SRC_SOFTWARE, DL_ADC12_SEQ_START_ADDR_00, 0, DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
  DL_ADC12_enableConversions(ADC0); DL_ADC12_startConversion(ADC0);
  while (DL_ADC12_getStatus(ADC0) & ADC12_STATUS_BUSY_ACTIVE) { }
  return DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0);
}
#define DELAY(ms) delay_cycles((CPUCLK_FREQ / 1000u) * (ms))
#define SYS_INIT() SYSCFG_DL_init()
#endif

int main(void) {
  SYS_INIT();
  led_init();
#if defined(PROG_BLINK)
  for (;;) { led_toggle(); DELAY(500); }
#elif defined(PROG_UART)
  uart_init();
#if !defined(USE_HAL) && defined(DL_STRING_LOOP)
  for (;;) { for (const char *q = "Hello from the small board\r\n"; *q; q++) DL_UART_Main_transmitDataBlocking(UART0, (uint8_t)*q); led_toggle(); DELAY(500); }
#else
  for (;;) { printf("Hello from the small board\r\n"); led_toggle(); DELAY(500); }
#endif
#elif defined(PROG_TIMER)
  tim_start();
  for (;;) { __WFI(); }
#elif defined(PROG_ADC)
  for (;;) { sink = adc_read(); led_toggle(); DELAY(500); }
#endif
}
