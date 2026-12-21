/* LP-MSPM0C1104: 24 MHz (TI example gpio_toggle_output). This chip's SysTick reads 0 and ignores writes (checked with the
 * debugger), so the timer is TIMG8, a free-running 16-bit up counter on the CPU clock. A TIMG8 read is a peripheral
 * register read, not the core's own register, so its cost is not the cost of a SysTick read on the other boards. */
#define TIMER_TIMG8 1
#define DELAY_CHECK 1
#define SPARE_IRQ I2C0_INT_IRQn /* line 24, unused here */
#define IRQ_HANDLER I2C0_IRQHandler
#define CYC() (TIMG8->COUNTERREGS.CTR & 0xFFFFu)
#define TIMER_NOW() CYC()
static void bench_timer_start(void)
{
	static const DL_TimerG_ClockConfig ccfg = {.clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0};
	static const DL_TimerG_TimerConfig tcfg = {.period = 0xFFFF, .timerMode = DL_TIMER_TIMER_MODE_PERIODIC_UP, .startTimer = DL_TIMER_START};
	DL_TimerG_reset(TIMG8);
	DL_TimerG_enablePower(TIMG8);
	delay_cycles(32);
	DL_TimerG_setClockConfig(TIMG8, (DL_TimerG_ClockConfig *) &ccfg);
	DL_TimerG_initTimerMode(TIMG8, (DL_TimerG_TimerConfig *) &tcfg);
	DL_TimerG_startCounter(TIMG8);
}
static inline uint32_t bench_cycles(void) { return CYC(); }
#define TOG_PORT GPIOA /* PA2, USER_TEST_PIN, already an output in the SysConfig file */
#define TOG_PIN DL_GPIO_PIN_2
#define TOG_SETUP() DL_GPIO_clearPins(GPIOA, DL_GPIO_PIN_2)
#define CLKSTATUS_READ() (tm.clkstatus = 0) /* not read on this chip */
#define END_IDLE() __WFI()
