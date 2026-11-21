/* SimpleLink MSP432P4 DriverLib on the LP-MSPM0G3507. See fr_msp432_mspm0.h and README.md. */
#include "fr_msp432_mspm0.h"
#include "ti_msp_dl_config.h"

/* ---- pin map: MSP432P401R LaunchPad kit pin -> LP-MSPM0G3507 pin ---- */
typedef struct { GPIO_Regs *g; int8_t pin; int8_t act_hi; } pm_t;   /* act_hi: pressed reads high on this board, so the shim flips level and edge */
static const pm_t PM[7][8] = {
  [0] = {{0}},
  [1] = { [0] = {GPIOA, 0, 0},          /* P1.0 red LED          -> PA0 LED1 */
          [1] = {GPIOA, 18, 1},         /* P1.1 button S1        -> PA18 S1 (active high on this board) */
          [2] = {GPIOA, 11, 0},         /* P1.2 UCA0RXD          -> PA11 UART0 RX (backchannel) */
          [3] = {GPIOA, 10, 0},         /* P1.3 UCA0TXD          -> PA10 UART0 TX (backchannel) */
          [4] = {GPIOB, 21, 0} },       /* P1.4 button S2        -> PB21 S2 */
  [2] = { [0] = {GPIOB, 26, 0}, [1] = {GPIOB, 27, 0}, [2] = {GPIOB, 22, 0},   /* P2.0 red, P2.1 green, P2.2 blue RGB -> PB26, PB27, PB22 */
          [4] = {GPIOA, 12, 0} },       /* P2.4 TA0.1 PWM out    -> PA12 TIMG0 C0 */
  [5] = { [5] = {GPIOA, 27, 0} },       /* P5.5 A0               -> PA27 ADC0 channel 0 */
};
#define PIN_OK(p, b) ((p) >= 1 && (p) <= 6 && PM[p][b].g)
static uint8_t g_edge[7];             /* per virtual port: bit set = virtual falling edge */
static uint8_t g_ie[7];               /* virtual interrupt-enable mask */

/* ---- believed MSP432 clock tree ---- */
static uint32_t g_dco = 3000000u, g_refo = 32768u;
static struct { uint8_t src; uint32_t div; } g_sig[6] = { {0,1}, {2,1} /*ACLK REFO*/, {3,1} /*MCLK DCO*/, {3,1} /*SMCLK*/, {3,1} /*HSMCLK*/, {2,1} /*BCLK*/ };
static uint32_t srcf(uint8_t s) { return s == CS_DCOCLK_SELECT ? g_dco : s == CS_REFOCLK_SELECT ? g_refo : s == CS_VLOCLK_SELECT ? 9400u : s == CS_MODOSC_SELECT ? 24000000u : 32768u; }
static uint32_t sigf(int s) { return srcf(g_sig[s].src) / g_sig[s].div; }
uint32_t CS_getMCLK(void) { return sigf(CS_MCLK); }   uint32_t CS_getSMCLK(void) { return sigf(CS_SMCLK); }
uint32_t CS_getHSMCLK(void) { return sigf(CS_HSMCLK); } uint32_t CS_getACLK(void) { return sigf(CS_ACLK); } uint32_t CS_getBCLK(void) { return sigf(CS_BCLK); }
bool CS_setDCOCenteredFrequency(uint32_t f) { g_dco = f; return true; }
void CS_setReferenceOscillatorFrequency(uint8_t f) { g_refo = f == CS_REFO_128KHZ ? 128000u : 32768u; }
void CS_initClockSignal(uint32_t sig, uint32_t src, uint32_t div) { if (sig >= 1 && sig <= 5) { g_sig[sig].src = (uint8_t)src; g_sig[sig].div = div ? div : 1; } }

static int g_init;
static void ens(void) { if (g_init) return; g_init = 1; fr_core_init(); SysTick->CTRL = 0; }   /* the core's 1 ms tick is off until the program asks for SysTick */
void WDT_A_holdTimer(void) { ens(); } void WDT_A_clearTimer(void) { ens(); }

/* ---- GPIO ---- */
#define EACH(port, pins, b) for (int b = 0; b < 8; b++) if (((pins) >> b & 1) && PIN_OK(port, b))
void GPIO_setAsOutputPin(uint_fast8_t p, uint_fast16_t m) { ens(); EACH(p, m, b) fr_gpio_out(PM[p][b].g, PM[p][b].pin, 0); }
static void inp(uint_fast8_t p, uint_fast16_t m, int vpull) { ens(); EACH(p, m, b) {
    int pull = vpull; if (PM[p][b].act_hi && vpull) pull = vpull == 1 ? 2 : 1;  /* a button that reads high when pressed idles low: the virtual pull-up is a pull-down */
    fr_gpio_in(PM[p][b].g, PM[p][b].pin, pull); } }
void GPIO_setAsInputPin(uint_fast8_t p, uint_fast16_t m) { inp(p, m, 0); }
void GPIO_setAsInputPinWithPullUpResistor(uint_fast8_t p, uint_fast16_t m) { inp(p, m, 1); }
void GPIO_setAsInputPinWithPullDownResistor(uint_fast8_t p, uint_fast16_t m) { inp(p, m, 2); }
void GPIO_setAsPeripheralModuleFunctionOutputPin(uint_fast8_t p, uint_fast16_t m, uint_fast8_t f) {
  ens(); (void)f;
  if (p == 2 && (m & GPIO_PIN4)) { DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM34, IOMUX_PINCM34_PF_TIMG0_CCP0);   /* P2.4 TA0.1 -> PA12 TIMG0 C0 */
    IOMUX->SECCFG.PINCM[33] |= IOMUX_PINCM_INENA_ENABLE; }                          /* input buffer on, so a debugger read of the port sees the pin */
}
void GPIO_setAsPeripheralModuleFunctionInputPin(uint_fast8_t p, uint_fast16_t m, uint_fast8_t f) { ens(); (void)p; (void)m; (void)f; }  /* UART pins are routed by UART_initModule; A0 stays analog */
void GPIO_setOutputHighOnPin(uint_fast8_t p, uint_fast16_t m) { EACH(p, m, b) DL_GPIO_setPins(PM[p][b].g, 1u << PM[p][b].pin); }
void GPIO_setOutputLowOnPin(uint_fast8_t p, uint_fast16_t m) { EACH(p, m, b) DL_GPIO_clearPins(PM[p][b].g, 1u << PM[p][b].pin); }
void GPIO_toggleOutputOnPin(uint_fast8_t p, uint_fast16_t m) { EACH(p, m, b) DL_GPIO_togglePins(PM[p][b].g, 1u << PM[p][b].pin); }
uint8_t GPIO_getInputPinValue(uint_fast8_t p, uint_fast16_t m) { EACH(p, m, b) { int v = DL_GPIO_readPins(PM[p][b].g, 1u << PM[p][b].pin) != 0; return (uint8_t)(v ^ PM[p][b].act_hi); } return 0; }
static void arm(uint_fast8_t p, int b) {   /* physical edge from the virtual one; rising = idle-to-press release on MSP432's active-low buttons */
  int vfall = g_edge[p] >> b & 1, fall = vfall ^ PM[p][b].act_hi;
  fr_gpio_edge(PM[p][b].g, PM[p][b].pin, fall ? 2 : 1);
}
void GPIO_interruptEdgeSelect(uint_fast8_t p, uint_fast16_t m, uint_fast8_t e) { EACH(p, m, b) { if (e) g_edge[p] |= 1u << b; else g_edge[p] &= ~(1u << b); if (g_ie[p] >> b & 1) arm(p, b); } }
void GPIO_enableInterrupt(uint_fast8_t p, uint_fast16_t m) { EACH(p, m, b) { g_ie[p] |= 1u << b; arm(p, b); } }
void GPIO_disableInterrupt(uint_fast8_t p, uint_fast16_t m) { EACH(p, m, b) { g_ie[p] &= ~(1u << b); DL_GPIO_disableInterrupt(PM[p][b].g, 1u << PM[p][b].pin); } }
void GPIO_clearInterruptFlag(uint_fast8_t p, uint_fast16_t m) { EACH(p, m, b) DL_GPIO_clearInterruptStatus(PM[p][b].g, 1u << PM[p][b].pin); }
uint_fast16_t GPIO_getInterruptStatus(uint_fast8_t p, uint_fast16_t m) { uint_fast16_t r = 0; EACH(p, m, b) if (DL_GPIO_getRawInterruptStatus(PM[p][b].g, 1u << PM[p][b].pin)) r |= 1u << b; return r; }
uint_fast16_t GPIO_getEnabledInterruptStatus(uint_fast8_t p) { uint_fast16_t r = 0; EACH(p, 0xFF, b) if (DL_GPIO_getEnabledInterruptStatus(PM[p][b].g, 1u << PM[p][b].pin)) r |= 1u << b; return r; }

/* ---- power, flash, FPU: accepted; the chip stays at 32 MHz and SLEEP0 is the only low-power state used ---- */
bool PCM_setPowerState(uint_fast8_t s) { ens(); (void)s; return true; }
static void sleep0(void) { SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk; __WFI(); }
bool PCM_gotoLPM0(void) { sleep0(); return true; }
bool PCM_gotoLPM0InterruptSafe(void) { sleep0(); return true; }
bool PCM_gotoLPM3(void) { sleep0(); return true; }              /* LPM3 is not entered: the same SLEEP0 wait */
bool FlashCtl_setWaitState(uint32_t b, uint32_t w) { (void)b; (void)w; return true; }
void FPU_enableModule(void) {} void FPU_enableLazyStacking(void) {}
bool SysCtl_enableSRAMBankRetention(uint32_t b) { (void)b; return true; }

/* ---- NVIC ---- */
bool Interrupt_enableMaster(void) { __enable_irq(); return true; }
bool Interrupt_disableMaster(void) { __disable_irq(); return true; }
static int nvic(uint32_t n) {
  switch (n) { case INT_PORT1: case INT_PORT2: case INT_PORT3: case INT_PORT4: case INT_PORT5: case INT_PORT6: return GPIOA_INT_IRQn;
    case INT_TA0_0: case INT_TA0_N: return TIMG0_INT_IRQn; case INT_TA1_0: case INT_TA1_N: return TIMG7_INT_IRQn;
    case INT_T32_INT1: return TIMG12_INT_IRQn; case INT_EUSCIA0: return UART0_INT_IRQn; case INT_ADC14: return ADC0_INT_IRQn; } return -1; }
void Interrupt_enableInterrupt(uint32_t n) { int q = nvic(n); if (q >= 0) { NVIC_ClearPendingIRQ((IRQn_Type)q); NVIC_EnableIRQ((IRQn_Type)q); } }
void Interrupt_disableInterrupt(uint32_t n) { int q = nvic(n); if (q >= 0) NVIC_DisableIRQ((IRQn_Type)q); }
void Interrupt_enableSleepOnIsrExit(void) { SCB->SCR |= SCB_SCR_SLEEPONEXIT_Msk; }
void Interrupt_disableSleepOnIsrExit(void) { SCB->SCR &= ~SCB_SCR_SLEEPONEXIT_Msk; }

/* ---- SysTick: a count believed to be MCLK ticks becomes the same time in real core clocks ---- */
void SysTick_enableModule(void) { ens(); SysTick->CTRL |= SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk; }
void SysTick_disableModule(void) { SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; }
void SysTick_setPeriod(uint32_t p) { uint64_t r = (uint64_t)p * FR_CPUCLK_HZ / CS_getMCLK(); if (r > 0x1000000u) r = 0x1000000u; if (r < 1) r = 1; SysTick->LOAD = (uint32_t)(r - 1); SysTick->VAL = 0; }
uint32_t SysTick_getValue(void) { return (uint32_t)((uint64_t)SysTick->VAL * CS_getMCLK() / FR_CPUCLK_HZ); }
void SysTick_enableInterrupt(void) { SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk; }
void SysTick_disableInterrupt(void) { SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk; }

/* ---- timers: real divider chosen so one believed tick is one real tick of the same length; nearest ratio x prescale ---- */
static void divpick(uint32_t vrate, uint32_t *r, uint32_t *p) {
  uint32_t want = vrate ? (FR_CPUCLK_HZ + vrate / 2) / vrate : 1, best = 1, br = 1, bp = 1, be = 0xFFFFFFFFu;
  for (uint32_t rr = 1; rr <= 8; rr++) for (uint32_t pp = 1; pp <= 256; pp++) { uint32_t n = rr * pp, e = n > want ? n - want : want - n; if (e < be) { be = e; br = rr; bp = pp; best = n; } }
  (void)best; *r = br; *p = bp; }
static void tclk(GPTIMER_Regs *t, uint32_t vrate) {
  uint32_t r, p; divpick(vrate, &r, &p);
  DL_Timer_ClockConfig c = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = (DL_TIMER_CLOCK_DIVIDE)(r - 1), .prescale = (uint8_t)(p - 1) };
  DL_Timer_setClockConfig(t, &c);
}
static uint32_t tsrc(uint32_t s, uint32_t d) { return (s == TIMER_A_CLOCKSOURCE_ACLK ? CS_getACLK() : CS_getSMCLK()) / (d ? d : 1); }
static GPTIMER_Regs *ta(uint32_t b) { return b ? (GPTIMER_Regs *)TIMG7 : (GPTIMER_Regs *)TIMG0; }
static void tpower(GPTIMER_Regs *t) { DL_Timer_reset(t); DL_Timer_enablePower(t); delay_cycles(16); }
void Timer_A_configureUpMode(uint32_t b, const Timer_A_UpModeConfig *c) {
  ens(); GPTIMER_Regs *t = ta(b); tpower(t); tclk(t, tsrc(c->clockSource, c->clockSourceDivider));
  DL_Timer_TimerConfig k = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = c->timerPeriod, .startTimer = DL_TIMER_STOP, .genIntermInt = DL_TIMER_INTERM_INT_DISABLED, .counterVal = 0 };
  DL_Timer_initTimerMode(t, &k);
  DL_Timer_clearInterruptStatus(t, DL_TIMER_INTERRUPT_ZERO_EVENT);
  if (c->captureCompareInterruptEnable_CCR0_CCIE) DL_Timer_enableInterrupt(t, DL_TIMER_INTERRUPT_ZERO_EVENT);   /* the CCR0 event is the period event */
  DL_Timer_enableClock(t);
}
void Timer_A_startCounter(uint32_t b, uint_fast16_t mode) { if (mode != TIMER_A_STOP_MODE) DL_Timer_startCounter(ta(b)); else DL_Timer_stopCounter(ta(b)); }
void Timer_A_stopTimer(uint32_t b) { DL_Timer_stopCounter(ta(b)); }
void Timer_A_clearTimer(uint32_t b) { (void)b; }
void Timer_A_clearCaptureCompareInterrupt(uint32_t b, uint_fast16_t r) { (void)r; DL_Timer_clearInterruptStatus(ta(b), DL_TIMER_INTERRUPT_ZERO_EVENT); }
void Timer_A_generatePWM(uint32_t b, const Timer_A_PWMConfig *c) {
  ens(); GPTIMER_Regs *t = ta(b); static uint8_t up[2];
  uint32_t cc = c->compareRegister == TIMER_A_CAPTURECOMPARE_REGISTER_1 ? 0 : c->compareRegister == TIMER_A_CAPTURECOMPARE_REGISTER_2 ? 1 : 0;   /* CCR1 is the timer's first output */
  if (!up[b]) {
    up[b] = 1; tpower(t); tclk(t, tsrc(c->clockSource, c->clockSourceDivider));
    DL_Timer_PWMConfig k = { .period = c->timerPeriod, .pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN, .isTimerWithFourCC = false, .startTimer = DL_TIMER_STOP };
    DL_Timer_initPWMMode(t, &k);
    DL_Timer_setCounterControl(t, DL_TIMER_CZC_CCCTL0_ZCOND, DL_TIMER_CAC_CCCTL0_ACOND, DL_TIMER_CLC_CCCTL0_LCOND);
    DL_Timer_setCaptureCompareOutCtl(t, DL_TIMER_CC_OCTL_INIT_VAL_LOW, DL_TIMER_CC_OCTL_INV_OUT_DISABLED, DL_TIMER_CC_OCTL_SRC_FUNCVAL, (DL_TIMER_CC_INDEX)cc);
    DL_Timer_setCaptCompUpdateMethod(t, DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, (DL_TIMER_CC_INDEX)cc);
    DL_Timer_enableClock(t);
    DL_Timer_setCCPDirection(t, cc ? DL_TIMER_CC1_OUTPUT : DL_TIMER_CC0_OUTPUT);
    DL_GPIO_enableOutput(GPIOA, 1u << 12);
    DL_Timer_setCaptureCompareValue(t, c->timerPeriod - c->dutyCycle, (DL_TIMER_CC_INDEX)cc);   /* this timer's output is high until the compare value; Timer_A RESET_SET is high for dutyCycle ticks */
    DL_Timer_startCounter(t);
  } else DL_Timer_setCaptureCompareValue(t, c->timerPeriod - c->dutyCycle, (DL_TIMER_CC_INDEX)cc);
}

/* Timer32 on TIMG12 (32-bit, no prescaler): counts run at 32 MHz / ratio, and the believed count is scaled to that rate, so 128000 ticks of a 128 kHz clock stay one second */
static uint32_t t32_vrate = 3000000u, t32_cnt, t32_ratio = 1;
static uint32_t t32_real(void) { return FR_CPUCLK_HZ / t32_ratio; }
void Timer32_initModule(uint32_t t, uint32_t pre, uint32_t res, uint32_t mode) { ens(); (void)t; (void)res; (void)mode;
  t32_vrate = CS_getMCLK() / pre; uint32_t want = (FR_CPUCLK_HZ + t32_vrate / 2) / t32_vrate;   /* slowest real tick that is not slower than the believed one */
  t32_ratio = want > 8 ? 8 : want ? want : 1;
  DL_Timer_reset(TIMG12); DL_Timer_enablePower(TIMG12); delay_cycles(16);
  DL_Timer_ClockConfig c = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = (DL_TIMER_CLOCK_DIVIDE)(t32_ratio - 1), .prescale = 0 };
  DL_Timer_setClockConfig(TIMG12, &c); }
void Timer32_setCount(uint32_t t, uint32_t c) { (void)t; t32_cnt = c; if (DL_Timer_isRunning(TIMG12)) DL_Timer_setLoadValue(TIMG12, (uint32_t)((uint64_t)c * t32_real() / t32_vrate)); }
void Timer32_enableInterrupt(uint32_t t) { (void)t; DL_Timer_enableInterrupt(TIMG12, DL_TIMER_INTERRUPT_ZERO_EVENT); }
void Timer32_disableInterrupt(uint32_t t) { (void)t; DL_Timer_disableInterrupt(TIMG12, DL_TIMER_INTERRUPT_ZERO_EVENT); }
void Timer32_clearInterruptFlag(uint32_t t) { (void)t; DL_Timer_clearInterruptStatus(TIMG12, DL_TIMER_INTERRUPT_ZERO_EVENT); }
uint32_t Timer32_getValue(uint32_t t) { (void)t; return (uint32_t)((uint64_t)DL_Timer_getTimerCount(TIMG12) * t32_vrate / t32_real()); }
void Timer32_startTimer(uint32_t t, bool one) { (void)t;
  DL_Timer_stopCounter(TIMG12);
  DL_Timer_TimerConfig k = { .timerMode = one ? DL_TIMER_TIMER_MODE_ONE_SHOT : DL_TIMER_TIMER_MODE_PERIODIC, .period = (uint32_t)((uint64_t)t32_cnt * t32_real() / t32_vrate), .startTimer = DL_TIMER_STOP, .genIntermInt = DL_TIMER_INTERM_INT_DISABLED, .counterVal = 0 };
  DL_Timer_initTimerMode(TIMG12, &k); DL_Timer_enableClock(TIMG12); DL_Timer_startCounter(TIMG12); }
void Timer32_haltTimer(uint32_t t) { (void)t; DL_Timer_stopCounter(TIMG12); }

/* ---- UART: EUSCI_A0 is UART0 on PA10/PA11; baud rate is worked out from the believed clock and divider ---- */
bool UART_initModule(uint32_t m, const eUSCI_UART_ConfigV1 *c) {
  (void)m; ens();
  uint32_t clk = c->selectClockSource == EUSCI_A_UART_CLOCKSOURCE_ACLK ? CS_getACLK() : CS_getSMCLK(), baud;
  if (c->overSampling) baud = (uint32_t)((uint64_t)clk * 16 / (16u * (c->clockPrescalar * 16u + c->firstModReg)) );   /* clk / (16 * (BRDIV + BRF/16)) */
  else baud = clk / (c->clockPrescalar ? c->clockPrescalar : 1);
  fr_uart_cfg_t k = { .baud = baud, .parity = c->parity == EUSCI_A_UART_ODD_PARITY ? 2 : c->parity == EUSCI_A_UART_EVEN_PARITY ? 1 : 0, .two_stop = (uint8_t)c->numberofStopBits, .bits7 = c->dataLength == EUSCI_A_UART_7_BIT_LEN };
  fr_uart0_init(&k); return true; }
void UART_enableModule(uint32_t m) { (void)m; } void UART_disableModule(uint32_t m) { (void)m; }
void UART_enableInterrupt(uint32_t m, uint_fast8_t k) { (void)m; if (k & EUSCI_A_UART_RECEIVE_INTERRUPT) DL_UART_Main_enableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_RX); }
void UART_disableInterrupt(uint32_t m, uint_fast8_t k) { (void)m; if (k & EUSCI_A_UART_RECEIVE_INTERRUPT) DL_UART_Main_disableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_RX); }
uint_fast8_t UART_getEnabledInterruptStatus(uint32_t m) { (void)m; return DL_UART_Main_getEnabledInterruptStatus(UART0, DL_UART_MAIN_INTERRUPT_RX) ? EUSCI_A_UART_RECEIVE_INTERRUPT_FLAG : 0; }
uint_fast8_t UART_getInterruptStatus(uint32_t m, uint8_t k) { (void)m; uint_fast8_t r = 0; if ((k & 1) && !DL_UART_Main_isRXFIFOEmpty(UART0)) r |= 1; if ((k & 2) && !DL_UART_Main_isTXFIFOFull(UART0)) r |= 2; return r; }
void UART_clearInterruptFlag(uint32_t m, uint_fast8_t k) { (void)m; if (k & 1) DL_UART_Main_clearInterruptStatus(UART0, DL_UART_MAIN_INTERRUPT_RX); }
void UART_transmitData(uint32_t m, uint_fast8_t d) { (void)m; fr_uart0_put((uint8_t)d); }
uint8_t UART_receiveData(uint32_t m) { (void)m; uint8_t b = 0; fr_uart0_get(&b); return b; }

/* ---- ADC14 on ADC0: 12 bits, result shifted up two so a 14-bit program's scale holds; reference is the supply ---- */
static uint32_t a_chan, a_mem;
bool ADC14_enableModule(void) { ens(); DL_ADC12_reset(ADC0); DL_ADC12_enablePower(ADC0); delay_cycles(16); return true; }
bool ADC14_initModule(uint32_t s, uint32_t pre, uint32_t div, uint32_t mask) { (void)s; (void)pre; (void)div; (void)mask;
  DL_ADC12_ClockConfig c = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(ADC0, &c); return true; }
bool ADC14_configureSingleSampleMode(uint32_t mem, bool rep) { (void)rep; (void)mem;   /* one conversion per trigger; the program triggers again itself */
  DL_ADC12_initSingleSample(ADC0, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, DL_ADC12_TRIG_SRC_SOFTWARE, DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED); return true; }
bool ADC14_configureConversionMemory(uint32_t mem, uint32_t ref, uint32_t in, bool diff) { (void)ref; (void)diff; a_mem = mem; a_chan = in;
  DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0, DL_ADC12_INPUT_CHAN_0, DL_ADC12_REFERENCE_VOLTAGE_VDDA, DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED,
     DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED); return true; }
bool ADC14_enableSampleTimer(uint32_t m) { (void)m; DL_ADC12_setSampleTime0(ADC0, 500); return true; }
bool ADC14_enableConversion(void) { DL_ADC12_enableConversions(ADC0); return true; }
bool ADC14_toggleConversionTrigger(void) { DL_ADC12_enableConversions(ADC0); DL_ADC12_startConversion(ADC0); return true; }
void ADC14_enableInterrupt(uint_fast64_t m) { if (m & ADC_INT0) { DL_ADC12_clearInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED); DL_ADC12_enableInterrupt(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED); } }
uint_fast64_t ADC14_getEnabledInterruptStatus(void) { return DL_ADC12_getEnabledInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED) ? ADC_INT0 : 0; }
void ADC14_clearInterruptFlag(uint_fast64_t m) { if (m & ADC_INT0) DL_ADC12_clearInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED); }
uint16_t ADC14_getResult(uint32_t mem) { (void)mem; return (uint16_t)(DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0) << 2); }

/* ---- MSPM0 vectors -> MSP432 handler names; a handler the program does not define is skipped ---- */
#define W __attribute__((weak))
void PORT1_IRQHandler(void) W; void PORT2_IRQHandler(void) W; void PORT3_IRQHandler(void) W; void PORT4_IRQHandler(void) W; void PORT5_IRQHandler(void) W; void PORT6_IRQHandler(void) W;
void TA0_0_IRQHandler(void) W; void TA0_N_IRQHandler(void) W; void TA1_0_IRQHandler(void) W; void TA1_N_IRQHandler(void) W;
void T32_INT1_IRQHandler(void) W; void EUSCIA0_IRQHandler(void) W; void ADC14_IRQHandler(void) W;
void GROUP1_IRQHandler(void) {
  void (*h[7])(void) = { 0, PORT1_IRQHandler, PORT2_IRQHandler, PORT3_IRQHandler, PORT4_IRQHandler, PORT5_IRQHandler, PORT6_IRQHandler };
  for (int p = 1; p <= 6; p++) if (g_ie[p] && GPIO_getEnabledInterruptStatus(p)) { if (h[p]) h[p](); else GPIO_clearInterruptFlag(p, 0xFF); }
  for (int p = 1; p <= 6; p++) for (int b = 0; b < 8; b++) if (PM[p][b].g && !(g_ie[p] >> b & 1)) DL_GPIO_clearInterruptStatus(PM[p][b].g, 1u << PM[p][b].pin);
}
void TIMG0_IRQHandler(void) { DL_Timer_clearInterruptStatus(TIMG0, DL_TIMER_INTERRUPT_ZERO_EVENT); if (TA0_0_IRQHandler) TA0_0_IRQHandler(); }
void TIMG7_IRQHandler(void) { DL_Timer_clearInterruptStatus(TIMG7, DL_TIMER_INTERRUPT_ZERO_EVENT); if (TA1_0_IRQHandler) TA1_0_IRQHandler(); }
void TIMG12_IRQHandler(void) { if (T32_INT1_IRQHandler) T32_INT1_IRQHandler(); else Timer32_clearInterruptFlag(0); }
void UART0_IRQHandler(void) { if (EUSCIA0_IRQHandler) EUSCIA0_IRQHandler(); else DL_UART_Main_clearInterruptStatus(UART0, 0xFFFFFFFFu); }
void ADC0_IRQHandler(void) { if (ADC14_IRQHandler) ADC14_IRQHandler(); else DL_ADC12_clearInterruptStatus(ADC0, 0xFFFFFFFFu); }
