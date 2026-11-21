/* TivaWare driverlib calls on MSPM0 DriverLib for the LP-MSPM0G3507. See fr_tiva_mspm0.h for the pin and clock map. */
#include "fr_tiva_mspm0.h"
#include <stdio.h>
#include "ti_msp_dl_config.h"

#define HW_HZ 32000000u
static uint32_t g_vclk = 16000000u;      /* the clock the Tiva code believes it runs at */
static uint32_t g_pwmdiv = 1;
volatile uint32_t fr_nvic_active;
fr_tm4c_gpio_shadow_t fr_tm4c_portf;
volatile uint32_t fr_tm4c_rcgc;

/* the processor is brought up before main(): the Tiva examples never call a board set-up routine */
__attribute__((constructor)) static void fr_tiva_boot(void) { fr_core_init(); }

/* ---- pin map ---- */
typedef struct { GPIO_Regs *port; int8_t pin; uint8_t invert; } fr_pm_t;
static fr_pm_t fr_map(uint32_t base, int bit) {
  fr_pm_t n = { 0, -1, 0 };
  switch (base) {
    case GPIO_PORTF_BASE:
      switch (bit) { case 0: n.port = GPIOB; n.pin = 21; break; case 1: n.port = GPIOB; n.pin = 26; break; case 2: n.port = GPIOB; n.pin = 22; break;
                     case 3: n.port = GPIOB; n.pin = 27; break; case 4: n.port = GPIOA; n.pin = 18; n.invert = 1; break; }
      break;
    case GPIO_PORTE_BASE:
      switch (bit) { case 1: n.port = GPIOB; n.pin = 0; break; case 2: n.port = GPIOB; n.pin = 1; break; case 3: n.port = GPIOB; n.pin = 4; break; case 7: n.port = GPIOA; n.pin = 27; break; }
      break;
    case GPIO_PORTB_BASE: if (bit == 6) { n.port = GPIOA; n.pin = 12; } break;
    default: break;
  }
  return n;
}
void GPIOPinTypeGPIOOutput(uint32_t base, uint8_t pins) {
  for (int i = 0; i < 8; i++) if (pins & (1u << i)) { fr_pm_t m = fr_map(base, i); if (m.pin >= 0) fr_gpio_out(m.port, m.pin, 0); }
}
void GPIOPinTypeGPIOInput(uint32_t base, uint8_t pins) {
  for (int i = 0; i < 8; i++) if (pins & (1u << i)) { fr_pm_t m = fr_map(base, i); if (m.pin >= 0) fr_gpio_in(m.port, m.pin, m.invert ? 2 : 1); }
}
void GPIODirModeSet(uint32_t base, uint8_t pins, uint32_t mode) {
  if (mode == GPIO_DIR_MODE_OUT) GPIOPinTypeGPIOOutput(base, pins); else if (mode == GPIO_DIR_MODE_IN) GPIOPinTypeGPIOInput(base, pins);
}
void GPIOPadConfigSet(uint32_t base, uint8_t pins, uint32_t strength, uint32_t pinType) {
  (void)strength;
  for (int i = 0; i < 8; i++) if (pins & (1u << i)) {
    fr_pm_t m = fr_map(base, i); if (m.pin < 0) continue;
    int pc = fr_pincm(m.port, m.pin);
    if (pinType == GPIO_PIN_TYPE_STD_WPU) DL_GPIO_initDigitalInputFeatures(pc, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    else if (pinType == GPIO_PIN_TYPE_STD_WPD) DL_GPIO_initDigitalInputFeatures(pc, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  }
}
void GPIOPinWrite(uint32_t base, uint8_t pins, uint8_t val) {
  for (int i = 0; i < 8; i++) if (pins & (1u << i)) {
    fr_pm_t m = fr_map(base, i); if (m.pin < 0) continue;
    if (val & (1u << i)) DL_GPIO_setPins(m.port, 1u << m.pin); else DL_GPIO_clearPins(m.port, 1u << m.pin);
  }
}
int32_t GPIOPinRead(uint32_t base, uint8_t pins) {
  int32_t r = 0;
  for (int i = 0; i < 8; i++) if (pins & (1u << i)) {
    fr_pm_t m = fr_map(base, i); if (m.pin < 0) continue;
    int lvl = DL_GPIO_readPins(m.port, 1u << m.pin) ? 1 : 0;
    if (m.invert) lvl = !lvl;
    if (lvl) r |= 1 << i;
  }
  return r;
}
void GPIOPinTypeUART(uint32_t base, uint8_t pins) { (void)base; (void)pins; }   /* UART0 routes PA10 and PA11 when it is configured */
void GPIOPinTypeADC(uint32_t base, uint8_t pins) {
  for (int i = 0; i < 8; i++) if (pins & (1u << i)) { fr_pm_t m = fr_map(base, i); if (m.pin == 27 && m.port == GPIOA) DL_GPIO_initPeripheralAnalogFunction(IOMUX_PINCM60); }
}
static int g_pwm_pin;
void GPIOPinTypePWM(uint32_t base, uint8_t pins) { (void)base; g_pwm_pin = (pins & GPIO_PIN_6) ? 1 : 0; }
void GPIOPinConfigure(uint32_t cfg) { (void)cfg; }

/* ---- SysCtl ---- */
void SysCtlPeripheralEnable(uint32_t p) { (void)p; }   /* ports and peripherals are powered where they are first configured */
bool SysCtlPeripheralReady(uint32_t p) { (void)p; return true; }
void SysCtlClockSet(uint32_t cfg) {
  uint32_t src = (cfg & 0x800u) ? 16000000u : 200000000u;          /* BYPASS set: the 16 MHz crystal; clear: PLL, 200 MHz after its divide by 2 */
  uint32_t div = ((cfg & 0x07C00000u) == 0x07800000u) ? 1u : (((cfg >> 23) & 0xFu) + 1u);   /* SYSDIV_1 has bit 22 clear; SYSDIV_2..16 count from 1 */
  g_vclk = src / div;
}
uint32_t SysCtlClockGet(void) { return g_vclk; }
void SysCtlDelay(uint32_t n) {                                       /* three cycles of the Tiva clock per count */
  uint64_t cyc = ((uint64_t)n * 3u * HW_HZ) / g_vclk;
  while (cyc > 0x40000000u) { delay_cycles(0x40000000u); cyc -= 0x40000000u; }
  if (cyc) delay_cycles((uint32_t)cyc);
}
void SysCtlPWMClockSet(uint32_t cfg) { g_pwmdiv = (cfg == 0) ? 1u : (1u << (((cfg >> 17) & 7u))); }
void SysCtlReset(void) { NVIC_SystemReset(); }
void SysCtlSleep(void) { __WFI(); }

/* ---- interrupts: Tiva handler names are resolved here, the way the Tiva start-up file bound them ---- */
extern void IntGPIOa(void) __attribute__((weak));
extern void IntGPIOb(void) __attribute__((weak));
extern void IntGPIOc(void) __attribute__((weak));
extern void Timer0IntHandler(void) __attribute__((weak));
extern void Timer1IntHandler(void) __attribute__((weak));
extern void UARTIntHandler(void) __attribute__((weak));
extern void PWM0IntHandler(void) __attribute__((weak));
#define RUN(h, bit) do { fr_nvic_active |= (bit); if (h) h(); fr_nvic_active &= ~(uint32_t)(bit); } while (0)
void GROUP0_IRQHandler(void) { RUN(IntGPIOa, 1u); }
void GROUP1_IRQHandler(void) { RUN(IntGPIOb, 2u); }
void TIMG8_IRQHandler(void)  { RUN(IntGPIOc, 4u); }
void TIMG6_IRQHandler(void)  { RUN(Timer0IntHandler, 0); }
void TIMG7_IRQHandler(void)  { RUN(Timer1IntHandler, 0); }
void UART3_IRQHandler(void)  { RUN(UARTIntHandler, 0); }   /* the Tiva UART handler runs here, one level below the FIFO drain in UART0_IRQHandler */
void TIMG0_IRQHandler(void)  { RUN(PWM0IntHandler, 0); }
static int irq_of(uint32_t i) {
  switch (i) { case INT_GPIOA: return 0; case INT_GPIOB: return 1; case INT_GPIOC: return 2; case INT_UART0: return UART0_INT_IRQn;
    case INT_TIMER0A: return TIMG6_INT_IRQn; case INT_TIMER1A: return TIMG7_INT_IRQn; case INT_PWM0_0: return TIMG0_INT_IRQn; default: return -1; }
}
bool IntMasterEnable(void) { uint32_t p = __get_PRIMASK(); __enable_irq(); return p != 0; }
bool IntMasterDisable(void) { uint32_t p = __get_PRIMASK(); __disable_irq(); return p != 0; }
void IntEnable(uint32_t i) { int n = irq_of(i); if (n >= 0) NVIC_EnableIRQ((IRQn_Type)n); if (i == INT_UART0) { NVIC_SetPriority(UART0_INT_IRQn, 0); NVIC_SetPriority(UART3_INT_IRQn, 1); NVIC_EnableIRQ(UART3_INT_IRQn); } }
void IntDisable(uint32_t i) { int n = irq_of(i); if (n >= 0) NVIC_DisableIRQ((IRQn_Type)n); }
void IntPrioritySet(uint32_t i, uint8_t pri) { int n = irq_of(i); if (n >= 0) NVIC_SetPriority((IRQn_Type)n, pri >> 6); }   /* eight Tiva levels onto four */

/* ---- SysTick ---- */
void SysTickEnable(void) { SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk; }
void SysTickDisable(void) { SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; }
void SysTickPeriodSet(uint32_t period) {
  uint64_t hw = ((uint64_t)period * HW_HZ) / g_vclk; if (hw > 0x1000000u) hw = 0x1000000u;
  SysTick->LOAD = (uint32_t)hw - 1u; SysTick->VAL = 0;
}
uint32_t SysTickPeriodGet(void) { return (uint32_t)(((uint64_t)SysTick->LOAD + 1u) * g_vclk / HW_HZ); }
uint32_t SysTickValueGet(void) { return (uint32_t)((uint64_t)SysTick->VAL * g_vclk / HW_HZ); }
void SysTickIntEnable(void) { SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk; }
void SysTickIntDisable(void) { SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk; }

/* Register-level labs (blinky): port F shadow registers are copied to the pins every millisecond. Replaces the 1 ms counter tick of fr_core. */
void SysTick_Handler(void) {
  fr_tm4c_gpio_shadow_t *f = &fr_tm4c_portf;
  uint32_t act = f->DIR & f->DEN;
  for (int i = 0; i < 5; i++) {
    if (!((f->DEN >> i) & 1u)) continue;
    fr_pm_t m = fr_map(GPIO_PORTF_BASE, i); if (m.pin < 0) continue;
    if ((act >> i) & 1u) {
      static uint8_t cfg;
      if (!((cfg >> i) & 1u)) { cfg |= 1u << i; fr_gpio_out(m.port, m.pin, (f->DATA >> i) & 1u); }
      if ((f->DATA >> i) & 1u) DL_GPIO_setPins(m.port, 1u << m.pin); else DL_GPIO_clearPins(m.port, 1u << m.pin);
    } else {
      static uint8_t cfgi;
      if (!((cfgi >> i) & 1u)) { cfgi |= 1u << i; fr_gpio_in(m.port, m.pin, m.invert ? 2 : 1); }
      int lvl = DL_GPIO_readPins(m.port, 1u << m.pin) ? 1 : 0; if (m.invert) lvl = !lvl;
      if (lvl) f->DATA |= 1u << i; else f->DATA &= ~(1u << i);
    }
  }
}

/* ---- UART0 ---- */
static uint32_t dl_to_ui(uint32_t d);
#define dl_to_ui_fwd dl_to_ui
static fr_uart_cfg_t g_ucfg = { 115200, 0, 0, 0, 0 };
static int g_uart_up;
void UARTConfigSetExpClk(uint32_t base, uint32_t clk, uint32_t baud, uint32_t cfg) {
  (void)base; (void)clk;
  g_ucfg.baud = baud; g_ucfg.bits7 = ((cfg & 0x60u) == 0x40u); g_ucfg.two_stop = (cfg & 0x08u) ? 1 : 0;
  g_ucfg.parity = ((cfg & 0x86u) == 0x06u) ? 1 : ((cfg & 0x86u) == 0x02u) ? 2 : 0;
  fr_uart0_init(&g_ucfg); g_uart_up = 1;
}
void UARTEnable(uint32_t base) { (void)base; if (!g_uart_up) { fr_uart0_init(&g_ucfg); g_uart_up = 1; } }
void UARTDisable(uint32_t base) { (void)base; }
void UARTClockSourceSet(uint32_t base, uint32_t s) { (void)base; (void)s; }
void UARTFIFOEnable(uint32_t base) { (void)base; }
void UARTFIFOLevelSet(uint32_t base, uint32_t tx, uint32_t rx) { (void)base; (void)tx; (void)rx; }
/* The MSPM0 UART receive FIFO holds 4 bytes, the Tiva one 16, and a Tiva handler may spend a millisecond per byte. UART0's own interrupt therefore only drains the FIFO
 * into a 128-byte ring, and the Tiva handler runs from a second, lower-priority interrupt (UART3's vector, which nothing else uses). */
static volatile uint8_t g_rx[128]; static volatile uint8_t g_rh, g_rt; static volatile uint32_t g_ustat, g_umask;
static void rx_pull(void) { while (!DL_UART_Main_isRXFIFOEmpty(UART0)) { uint8_t c = DL_UART_Main_receiveData(UART0); uint8_t n = (g_rh + 1u) & 127u; if (n != g_rt) { g_rx[g_rh] = c; g_rh = n; } } }
void UART0_IRQHandler(void) {
  uint32_t st = DL_UART_Main_getEnabledInterruptStatus(UART0, 0xFFFFFFFFu);
  rx_pull(); DL_UART_Main_clearInterruptStatus(UART0, st);
  g_ustat |= dl_to_ui_fwd(st); NVIC_SetPriority(UART0_INT_IRQn, 0); NVIC_SetPriority(UART3_INT_IRQn, 1); NVIC_SetPendingIRQ(UART3_INT_IRQn);
}
bool UARTCharsAvail(uint32_t base) { (void)base; __disable_irq(); rx_pull(); bool r = g_rh != g_rt; __enable_irq(); return r; }
bool UARTSpaceAvail(uint32_t base) { (void)base; return !DL_UART_Main_isTXFIFOFull(UART0); }
int32_t UARTCharGetNonBlocking(uint32_t base) { (void)base; if (!UARTCharsAvail(0)) return -1; uint8_t c = g_rx[g_rt]; g_rt = (g_rt + 1u) & 127u; return c; }
int32_t UARTCharGet(uint32_t base) { (void)base; int32_t c; while ((c = UARTCharGetNonBlocking(0)) < 0) { } return c; }
/* the MSPM0 UART transmit FIFO holds 4 bytes, the Tiva one 16: a "non-blocking" put waits for room instead of dropping the byte, so a 16-byte burst still arrives whole */
bool UARTCharPutNonBlocking(uint32_t base, uint8_t c) { (void)base; fr_uart0_put(c); return true; }
void UARTCharPut(uint32_t base, uint8_t c) { (void)base; fr_uart0_put(c); }
static uint32_t ui_to_dl(uint32_t f) { uint32_t m = 0; if (f & UART_INT_RX) m |= DL_UART_MAIN_INTERRUPT_RX; if (f & UART_INT_RT) m |= DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR;
  if (f & UART_INT_TX) m |= DL_UART_MAIN_INTERRUPT_TX; if (f & UART_INT_OE) m |= DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR; return m; }
static uint32_t dl_to_ui(uint32_t d) { uint32_t m = 0; if (d & DL_UART_MAIN_INTERRUPT_RX) m |= UART_INT_RX; if (d & DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR) m |= UART_INT_RT;
  if (d & DL_UART_MAIN_INTERRUPT_TX) m |= UART_INT_TX; if (d & DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR) m |= UART_INT_OE; return m; }
void UARTIntEnable(uint32_t base, uint32_t f) { (void)base; g_umask |= f; DL_UART_Main_enableInterrupt(UART0, ui_to_dl(f)); }
void UARTIntDisable(uint32_t base, uint32_t f) { (void)base; g_umask &= ~f; DL_UART_Main_disableInterrupt(UART0, ui_to_dl(f)); }
uint32_t UARTIntStatus(uint32_t base, bool masked) { (void)base; return masked ? (g_ustat & g_umask) : g_ustat; }
void UARTIntClear(uint32_t base, uint32_t f) { (void)base; g_ustat &= ~f; }

/* ---- Timer0 -> TIMG6, Timer1 -> TIMG7 ---- */
static GPTIMER_Regs *tim_of(uint32_t base) { return base == TIMER0_BASE ? TIMG6 : TIMG7; }
static uint32_t g_tload[2];
static void tim_clock(GPTIMER_Regs *t, uint32_t vticks, uint32_t vclk, uint32_t *hwload) {
  uint64_t hw = ((uint64_t)vticks * HW_HZ) / vclk; if (hw < 1) hw = 1;
  uint32_t D = (uint32_t)((hw + 65534u) / 65535u); if (D < 1) D = 1; if (D > 2048u) D = 2048u;
  uint32_t div = 1, pre = D; if (D > 256u) { div = 8; pre = (D + 7u) / 8u; }
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = (DL_TIMER_CLOCK_DIVIDE)(div - 1u), .prescale = (uint8_t)(pre - 1u) };
  DL_Timer_setClockConfig(t, &cc);
  *hwload = (uint32_t)(hw / (div * pre)); if (*hwload < 1) *hwload = 1; if (*hwload > 65535u) *hwload = 65535u;
}
void TimerConfigure(uint32_t base, uint32_t cfg) {
  GPTIMER_Regs *t = tim_of(base); (void)cfg;
  DL_Timer_reset(t); DL_Timer_enablePower(t); delay_cycles(16);
}
void TimerLoadSet(uint32_t base, uint32_t timer, uint32_t value) {
  (void)timer; GPTIMER_Regs *t = tim_of(base); uint32_t hw;
  g_tload[base == TIMER1_BASE] = value;
  tim_clock(t, value + 1u, g_vclk, &hw);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = hw - 1u, .startTimer = DL_TIMER_STOP, .genIntermInt = DL_TIMER_INTERM_INT_DISABLED, .counterVal = 0 };
  DL_Timer_initTimerMode(t, &tc);
}
uint32_t TimerLoadGet(uint32_t base, uint32_t timer) { (void)timer; return g_tload[base == TIMER1_BASE]; }
void TimerEnable(uint32_t base, uint32_t timer) { (void)timer; DL_Timer_startCounter(tim_of(base)); }
void TimerDisable(uint32_t base, uint32_t timer) { (void)timer; DL_Timer_stopCounter(tim_of(base)); }
void TimerIntEnable(uint32_t base, uint32_t f) { if (f & TIMER_TIMA_TIMEOUT) DL_Timer_enableInterrupt(tim_of(base), DL_TIMER_INTERRUPT_ZERO_EVENT); }
void TimerIntDisable(uint32_t base, uint32_t f) { if (f & TIMER_TIMA_TIMEOUT) DL_Timer_disableInterrupt(tim_of(base), DL_TIMER_INTERRUPT_ZERO_EVENT); }
uint32_t TimerIntStatus(uint32_t base, bool masked) { GPTIMER_Regs *t = tim_of(base);
  return (masked ? DL_Timer_getEnabledInterruptStatus(t, DL_TIMER_INTERRUPT_ZERO_EVENT) : DL_Timer_getRawInterruptStatus(t, DL_TIMER_INTERRUPT_ZERO_EVENT)) ? TIMER_TIMA_TIMEOUT : 0; }
void TimerIntClear(uint32_t base, uint32_t f) { if (f & TIMER_TIMA_TIMEOUT) DL_Timer_clearInterruptStatus(tim_of(base), DL_TIMER_INTERRUPT_ZERO_EVENT); }

/* ---- ADC0 sequence 3, step 0, channel 0 (PA27), 12 bits ---- */
void ADCSequenceConfigure(uint32_t base, uint32_t seq, uint32_t trig, uint32_t pri) {
  (void)base; (void)seq; (void)trig; (void)pri;
  DL_ADC12_reset(ADC0); DL_ADC12_enablePower(ADC0); delay_cycles(16);
  static const DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, .divideRatio = DL_ADC12_CLOCK_DIVIDE_1 };
  DL_ADC12_setClockConfig(ADC0, &cc);
  DL_ADC12_initSingleSample(ADC0, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, DL_ADC12_TRIG_SRC_SOFTWARE,
                            DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
}
void ADCSequenceStepConfigure(uint32_t base, uint32_t seq, uint32_t step, uint32_t cfg) {
  (void)base; (void)seq; (void)step; (void)cfg;
  DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0, DL_ADC12_INPUT_CHAN_0, DL_ADC12_REFERENCE_VOLTAGE_VDDA, DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0,
                               DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
  DL_ADC12_setSampleTime0(ADC0, 500);
}
void ADCSequenceEnable(uint32_t base, uint32_t seq) { (void)base; (void)seq; DL_ADC12_enableConversions(ADC0); }
void ADCSequenceDisable(uint32_t base, uint32_t seq) { (void)base; (void)seq; DL_ADC12_disableConversions(ADC0); }
void ADCProcessorTrigger(uint32_t base, uint32_t seq) { (void)base; (void)seq; DL_ADC12_startConversion(ADC0); }
uint32_t ADCIntStatus(uint32_t base, uint32_t seq, bool masked) { (void)base; (void)seq; (void)masked; return DL_ADC12_getRawInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED) ? 1u : 0u; }
void ADCIntClear(uint32_t base, uint32_t seq) { (void)base; (void)seq; DL_ADC12_clearInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED); }
int32_t ADCSequenceDataGet(uint32_t base, uint32_t seq, uint32_t *buf) { (void)base; (void)seq; buf[0] = DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0); return 1; }

/* ---- PWM0 generator 0 output 0 -> TIMG0 CC0 on PA12; ticks are PWM-clock ticks (system clock / SysCtlPWMClockSet divide) ---- */
static uint32_t g_pperiod = 64000, g_pwidth = 1, g_phw, g_phw_div_pre;
static void pwm_apply(void) {
  uint32_t vpwm = g_vclk / g_pwmdiv, hwp;
  tim_clock(TIMG0, g_pperiod, vpwm, &hwp); g_phw = hwp;
  uint64_t cc = ((uint64_t)g_pwidth * hwp) / g_pperiod;
  DL_Timer_setLoadValue(TIMG0, hwp - 1u);
  DL_Timer_setCaptureCompareValue(TIMG0, (uint32_t)(hwp > cc ? hwp - cc : 0), DL_TIMER_CC_0_INDEX);
}
void PWMGenConfigure(uint32_t base, uint32_t gen, uint32_t cfg) {
  (void)base; (void)gen; (void)cfg;
  DL_Timer_reset(TIMG0); DL_Timer_enablePower(TIMG0); delay_cycles(16);
  uint32_t hwp; tim_clock(TIMG0, g_pperiod, g_vclk / g_pwmdiv, &hwp);
  DL_Timer_PWMConfig pc = { .period = hwp - 1u, .pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN, .isTimerWithFourCC = false, .startTimer = DL_TIMER_STOP };
  DL_Timer_initPWMMode(TIMG0, &pc);
  DL_Timer_setCaptureCompareOutCtl(TIMG0, DL_TIMER_CC_OCTL_INIT_VAL_LOW, DL_TIMER_CC_OCTL_INV_OUT_DISABLED, DL_TIMER_CC_OCTL_SRC_FUNCVAL, DL_TIMER_CC_0_INDEX);
  DL_Timer_setCaptureCompareValue(TIMG0, hwp, DL_TIMER_CC_0_INDEX);
}
void PWMGenPeriodSet(uint32_t base, uint32_t gen, uint32_t period) { (void)base; (void)gen; g_pperiod = period; pwm_apply(); }
uint32_t PWMGenPeriodGet(uint32_t base, uint32_t gen) { (void)base; (void)gen; return g_pperiod; }
void PWMPulseWidthSet(uint32_t base, uint32_t out, uint32_t w) { (void)base; (void)out; g_pwidth = w; pwm_apply(); }
uint32_t PWMPulseWidthGet(uint32_t base, uint32_t out) { (void)base; (void)out; return g_pwidth; }
void PWMGenEnable(uint32_t base, uint32_t gen) { (void)base; (void)gen; DL_Timer_startCounter(TIMG0); }
void PWMGenDisable(uint32_t base, uint32_t gen) { (void)base; (void)gen; DL_Timer_stopCounter(TIMG0); }
void PWMOutputState(uint32_t base, uint32_t outs, bool en) {
  (void)base; (void)outs;
  if (en && g_pwm_pin) DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM34, IOMUX_PINCM34_PF_TIMG0_CCP0);
  if (en) DL_GPIO_enableOutput(GPIOA, 1u << 12);
}
void PWMIntEnable(uint32_t base, uint32_t g) { (void)base; (void)g; }
void PWMGenIntTrigEnable(uint32_t base, uint32_t gen, uint32_t trig) { (void)base; (void)gen; if (trig & PWM_INT_CNT_LOAD) DL_Timer_enableInterrupt(TIMG0, DL_TIMER_INTERRUPT_LOAD_EVENT); }
void PWMGenIntClear(uint32_t base, uint32_t gen, uint32_t i) { (void)base; (void)gen; (void)i; DL_Timer_clearInterruptStatus(TIMG0, DL_TIMER_INTERRUPT_LOAD_EVENT); }

/* ---- utils/uartstdio ---- */
static bool g_echo = true;
void UARTStdioConfig(uint32_t port, uint32_t baud, uint32_t src) { (void)port; (void)src; g_ucfg.baud = baud; fr_uart0_init(&g_ucfg); g_uart_up = 1; }
int UARTwrite(const char *b, uint32_t len) { for (uint32_t i = 0; i < len; i++) { if (b[i] == '\n') fr_uart0_put('\r'); fr_uart0_put((uint8_t)b[i]); } return (int)len; }
void UARTvprintf(const char *fmt, va_list ap) { char buf[160]; int n = vsnprintf(buf, sizeof buf, fmt, ap); if (n > (int)sizeof buf - 1) n = sizeof buf - 1; if (n > 0) UARTwrite(buf, (uint32_t)n); }
void UARTprintf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); UARTvprintf(fmt, ap); va_end(ap); }
unsigned char UARTgetc(void) { return (unsigned char)UARTCharGet(0); }
int UARTgets(char *buf, uint32_t len) {
  uint32_t n = 0;
  for (;;) { unsigned char c = UARTgetc();
    if (c == '\b' && n) { n--; if (g_echo) UARTwrite("\b \b", 3); }
    else if (c == '\r' || c == '\n') { buf[n] = 0; if (g_echo) UARTwrite("\n", 1); return (int)n; }
    else if (c >= ' ' && n + 1 < len) { buf[n++] = (char)c; if (g_echo) fr_uart0_put(c); } }
}
int UARTPeek(unsigned char c) { (void)c; return -1; }
void UARTFlushTx(bool d) { (void)d; fr_uart0_flush(); }
void UARTFlushRx(void) { while (UARTCharGetNonBlocking(0) >= 0) { } }
int UARTRxBytesAvail(void) { UARTCharsAvail(0); return (g_rh - g_rt) & 127; }
int UARTTxBytesFree(void) { return 63; }
void UARTEchoSet(bool e) { g_echo = e; }
