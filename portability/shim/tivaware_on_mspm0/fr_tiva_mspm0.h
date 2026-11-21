/* TivaWare Peripheral Driver Library (the driverlib, inc and utils headers) on MSPM0 DriverLib: thin shim for the LP-MSPM0G3507.
 *
 * Force-include this header and link fr_tiva_mspm0.c plus ../mspm0_core/fr_core.c. Lab code written for the EK-TM4C123GXL LaunchPad
 * development kit stays as written. Names, flag values and call shapes follow the public TivaWare headers; behaviour follows MSPM0 hardware, and
 * every place where the two differ is a row in data/porting/apis/tivaware.json and this folder's README. Not TI TivaWare code: no TivaWare source is copied.
 *
 * Board map (EK-TM4C123GXL name -> LP-MSPM0G3507 pin): PF1 red LED -> PB26, PF2 blue LED -> PB22, PF3 green LED -> PB27,
 * PF4 SW1 -> PA18 (S1, active high: reads are inverted so a press reads 0 as on the Tiva kit), PF0 SW2 -> PB21 (S2, active low),
 * UART0 PA0 RX / PA1 TX -> UART0 PA11 RX / PA10 TX (the XDS110 backchannel), PB6 M0PWM0 -> PA12 (TIMG0 CC0), PE7 AIN0 -> PA27 (ADC0 channel 0),
 * PE1..PE3 (plain outputs in the interrupts example) -> PB0, PB1, PB4. Timer0 -> TIMG6, Timer1 -> TIMG7, PWM0 generator 0 -> TIMG0.
 * The processor stays at 32 MHz; SysCtlClockSet records the clock the Tiva code asked for, and every call that takes or returns a clock
 * (SysCtlClockGet, SysCtlDelay, TimerLoadSet, SysTickPeriodSet, PWMGenPeriodSet) is scaled so the wall-clock times match.
 */
#ifndef FR_TIVA_MSPM0_H
#define FR_TIVA_MSPM0_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include "fr_core.h"

#ifdef __cplusplus
extern "C" {
#endif
#define FR_TIVA_MSPM0 1
#define TARGET_IS_TM4C123_RB1 1
#define PART_TM4C123GH6PM 1

/* ---- inc/hw_types.h ---- */
#define HWREG(x)  (*((volatile uint32_t *)(x)))
#define HWREGH(x) (*((volatile uint16_t *)(x)))
#define HWREGB(x) (*((volatile uint8_t *)(x)))
/* Cortex-M0+ has no bit-band alias. A bit of a RAM word is a one-bit field of the same word, so HWREGBITW(&word, 3) ^= 1 and a plain read still work;
 * the bit number must be a literal. Bit-banding a peripheral register is not covered. */
typedef struct { uint32_t b0:1, b1:1, b2:1, b3:1, b4:1, b5:1, b6:1, b7:1, b8:1, b9:1, b10:1, b11:1, b12:1, b13:1, b14:1, b15:1,
  b16:1, b17:1, b18:1, b19:1, b20:1, b21:1, b22:1, b23:1, b24:1, b25:1, b26:1, b27:1, b28:1, b29:1, b30:1, b31:1; } fr_bits32_t;
#define FR_BITN(n) b##n
#define HWREGBITW(x, b) (((volatile fr_bits32_t *)(x))->FR_BITN(b))

/* ---- inc/hw_memmap.h ----
 * MSPM0's device header uses four of these names for its own module addresses. Its instance pointers (UART0, ADC0) are already bound, so the names are
 * free to take the Tiva values; nothing here dereferences a base. */
#undef UART0_BASE
#undef UART1_BASE
#undef ADC0_BASE
#undef SYSCTL_BASE
#define GPIO_PORTA_BASE 0x40004000u
#define GPIO_PORTB_BASE 0x40005000u
#define GPIO_PORTC_BASE 0x40006000u
#define GPIO_PORTD_BASE 0x40007000u
#define GPIO_PORTE_BASE 0x40024000u
#define GPIO_PORTF_BASE 0x40025000u
#define UART0_BASE   0x4000C000u
#define UART1_BASE   0x4000D000u
#define PWM0_BASE    0x40028000u
#define TIMER0_BASE  0x40030000u
#define TIMER1_BASE  0x40031000u
#define ADC0_BASE    0x40038000u
#define SYSCTL_BASE  0x400FE000u

/* ---- inc/hw_ints.h ----
 * INT_GPIOA, INT_GPIOB and INT_GPIOC are the three interrupts the interrupts example raises in software. They are written as 16 plus a one-bit mask
 * (bit 0, 1, 2) because the example writes INT_x - 16 to the software-trigger register, and on this chip that register address is the NVIC set-pending
 * register, which takes a mask. They run on NVIC lines 0, 1 and 2 (GROUP0, GROUP1, TIMG8), which nothing else here enables. */
#define INT_GPIOA   17
#define INT_GPIOB   18
#define INT_GPIOC   20
#define INT_UART0   21
#define INT_PWM0_0  26
#define INT_TIMER0A 35
#define INT_TIMER1A 37
#define INT_SYSCTL  44
#define FAULT_SYSTICK 15

/* ---- inc/hw_nvic.h ---- */
#define NVIC_PEND0    0xE000E200u
#define NVIC_SW_TRIG  0xE000E200u
extern volatile uint32_t fr_nvic_active;
#define NVIC_ACTIVE0  ((uint32_t)&fr_nvic_active)   /* Cortex-M0+ has no active-bit register; the dispatchers keep this word */

/* ---- inc/tm4c123gh6pm.h: the register names the first labs use (port F, run-mode clock gating) ----
 * Register-level code writes plain variables here; a 1 ms SysTick hook copies them to the pins mapped above. */
typedef struct { volatile uint32_t DATA, DIR, DEN, PUR, AFSEL, AMSEL, PCTL, LOCK, CR, DR2R, DR4R, DR8R, ODR, PDR, IS, IBE, IEV, IM, RIS, MIS, ICR; } fr_tm4c_gpio_shadow_t;
extern fr_tm4c_gpio_shadow_t fr_tm4c_portf;
extern volatile uint32_t fr_tm4c_rcgc;
#define GPIO_PORTF_DATA_R  (fr_tm4c_portf.DATA)
#define GPIO_PORTF_DIR_R   (fr_tm4c_portf.DIR)
#define GPIO_PORTF_DEN_R   (fr_tm4c_portf.DEN)
#define GPIO_PORTF_PUR_R   (fr_tm4c_portf.PUR)
#define GPIO_PORTF_PDR_R   (fr_tm4c_portf.PDR)
#define GPIO_PORTF_AFSEL_R (fr_tm4c_portf.AFSEL)
#define GPIO_PORTF_AMSEL_R (fr_tm4c_portf.AMSEL)
#define GPIO_PORTF_PCTL_R  (fr_tm4c_portf.PCTL)
#define GPIO_PORTF_LOCK_R  (fr_tm4c_portf.LOCK)
#define GPIO_PORTF_CR_R    (fr_tm4c_portf.CR)
#define GPIO_LOCK_KEY      0x4C4F434Bu
#define SYSCTL_RCGC2_R     (fr_tm4c_rcgc)
#define SYSCTL_RCGCGPIO_R  (fr_tm4c_rcgc)
#define SYSCTL_RCGC2_GPIOF 0x00000020u
#define SYSCTL_RCGC2_GPIOA 0x00000001u
#define SYSCTL_RCGC2_GPIOB 0x00000002u
#define SYSCTL_RCGC2_GPIOE 0x00000010u

/* ---- driverlib/debug.h, fpu.h, rom.h ---- */
#define ASSERT(expr) ((void)0)
static inline void FPUEnable(void) {}
static inline void FPUDisable(void) {}
static inline void FPULazyStackingEnable(void) {}
static inline void FPUStackingEnable(void) {}
static inline void FPUStackingDisable(void) {}

/* ---- driverlib/gpio.h ---- */
#define GPIO_PIN_0 0x01u
#define GPIO_PIN_1 0x02u
#define GPIO_PIN_2 0x04u
#define GPIO_PIN_3 0x08u
#define GPIO_PIN_4 0x10u
#define GPIO_PIN_5 0x20u
#define GPIO_PIN_6 0x40u
#define GPIO_PIN_7 0x80u
#define GPIO_DIR_MODE_IN 0x0u
#define GPIO_DIR_MODE_OUT 0x1u
#define GPIO_DIR_MODE_HW 0x2u
#define GPIO_STRENGTH_2MA 0x1u
#define GPIO_STRENGTH_4MA 0x2u
#define GPIO_STRENGTH_8MA 0x4u
#define GPIO_PIN_TYPE_STD 0x08u
#define GPIO_PIN_TYPE_STD_WPU 0x0Au
#define GPIO_PIN_TYPE_STD_WPD 0x0Cu
#define GPIO_PIN_TYPE_OD 0x09u
#define GPIO_FALLING_EDGE 0x00u
#define GPIO_RISING_EDGE 0x04u
#define GPIO_BOTH_EDGES 0x01u
#define GPIO_LOW_LEVEL 0x02u
#define GPIO_HIGH_LEVEL 0x06u
void GPIOPinTypeGPIOOutput(uint32_t base, uint8_t pins);
void GPIOPinTypeGPIOInput(uint32_t base, uint8_t pins);
void GPIODirModeSet(uint32_t base, uint8_t pins, uint32_t mode);
void GPIOPadConfigSet(uint32_t base, uint8_t pins, uint32_t strength, uint32_t pinType);
void GPIOPinWrite(uint32_t base, uint8_t pins, uint8_t val);
int32_t GPIOPinRead(uint32_t base, uint8_t pins);
void GPIOPinTypeUART(uint32_t base, uint8_t pins);
void GPIOPinTypePWM(uint32_t base, uint8_t pins);
void GPIOPinTypeADC(uint32_t base, uint8_t pins);
void GPIOPinConfigure(uint32_t cfg);

/* ---- driverlib/pin_map.h (the pin functions the first labs use) ---- */
#define GPIO_PA0_U0RX 0x00000001u
#define GPIO_PA1_U0TX 0x00000401u
#define GPIO_PB6_M0PWM0 0x00011804u
#define GPIO_PB7_M0PWM1 0x00011C04u

/* ---- driverlib/sysctl.h ---- */
#define SYSCTL_PERIPH_ADC0   0xf0003800u
#define SYSCTL_PERIPH_GPIOA  0xf0000800u
#define SYSCTL_PERIPH_GPIOB  0xf0000801u
#define SYSCTL_PERIPH_GPIOC  0xf0000802u
#define SYSCTL_PERIPH_GPIOD  0xf0000803u
#define SYSCTL_PERIPH_GPIOE  0xf0000804u
#define SYSCTL_PERIPH_GPIOF  0xf0000805u
#define SYSCTL_PERIPH_PWM0   0xf0004000u
#define SYSCTL_PERIPH_TIMER0 0xf0000400u
#define SYSCTL_PERIPH_TIMER1 0xf0000401u
#define SYSCTL_PERIPH_UART0  0xf0001800u
#define SYSCTL_PWMDIV_1  0x00000000u
#define SYSCTL_PWMDIV_2  0x00100000u
#define SYSCTL_PWMDIV_4  0x00120000u
#define SYSCTL_PWMDIV_8  0x00140000u
#define SYSCTL_PWMDIV_16 0x00160000u
#define SYSCTL_PWMDIV_32 0x00180000u
#define SYSCTL_PWMDIV_64 0x001A0000u
#define SYSCTL_SYSDIV_1  0x07800000u
#define SYSCTL_SYSDIV_2  0x00C00000u
#define SYSCTL_SYSDIV_3  0x01400000u
#define SYSCTL_SYSDIV_4  0x01C00000u
#define SYSCTL_SYSDIV_5  0x02400000u
#define SYSCTL_SYSDIV_6  0x02C00000u
#define SYSCTL_SYSDIV_7  0x03400000u
#define SYSCTL_SYSDIV_8  0x03C00000u
#define SYSCTL_SYSDIV_9  0x04400000u
#define SYSCTL_SYSDIV_10 0x04C00000u
#define SYSCTL_SYSDIV_12 0x05C00000u
#define SYSCTL_SYSDIV_16 0x07C00000u
#define SYSCTL_USE_PLL   0x00000000u
#define SYSCTL_USE_OSC   0x00003800u
#define SYSCTL_OSC_MAIN  0x00000000u
#define SYSCTL_OSC_INT   0x00000010u
#define SYSCTL_XTAL_16MHZ 0x00000540u
#define SYSCTL_XTAL_8MHZ  0x00000380u
void SysCtlPeripheralEnable(uint32_t periph);
bool SysCtlPeripheralReady(uint32_t periph);
void SysCtlClockSet(uint32_t config);
uint32_t SysCtlClockGet(void);
void SysCtlDelay(uint32_t count);
void SysCtlPWMClockSet(uint32_t config);
void SysCtlReset(void);
void SysCtlSleep(void);

/* ---- driverlib/interrupt.h ---- */
bool IntMasterEnable(void);
bool IntMasterDisable(void);
void IntEnable(uint32_t intr);
void IntDisable(uint32_t intr);
void IntPrioritySet(uint32_t intr, uint8_t pri);

/* ---- driverlib/systick.h ---- */
void SysTickEnable(void);
void SysTickDisable(void);
void SysTickPeriodSet(uint32_t period);
uint32_t SysTickPeriodGet(void);
uint32_t SysTickValueGet(void);
void SysTickIntEnable(void);
void SysTickIntDisable(void);

/* ---- driverlib/uart.h ---- */
#define UART_INT_RX 0x010u
#define UART_INT_RT 0x040u
#define UART_INT_TX 0x020u
#define UART_INT_OE 0x400u
#define UART_INT_BE 0x200u
#define UART_INT_PE 0x100u
#define UART_INT_FE 0x080u
#define UART_CONFIG_WLEN_8 0x60u
#define UART_CONFIG_WLEN_7 0x40u
#define UART_CONFIG_STOP_ONE 0x00u
#define UART_CONFIG_STOP_TWO 0x08u
#define UART_CONFIG_PAR_NONE 0x00u
#define UART_CONFIG_PAR_EVEN 0x06u
#define UART_CONFIG_PAR_ODD 0x02u
#define UART_CLOCK_SYSTEM 0x00u
#define UART_CLOCK_PIOSC 0x05u
#define UART_FIFO_TX1_8 0x00u
#define UART_FIFO_RX1_8 0x00u
void UARTConfigSetExpClk(uint32_t base, uint32_t clk, uint32_t baud, uint32_t config);
void UARTEnable(uint32_t base);
void UARTDisable(uint32_t base);
void UARTClockSourceSet(uint32_t base, uint32_t source);
void UARTFIFOEnable(uint32_t base);
void UARTFIFOLevelSet(uint32_t base, uint32_t tx, uint32_t rx);
bool UARTCharsAvail(uint32_t base);
bool UARTSpaceAvail(uint32_t base);
int32_t UARTCharGetNonBlocking(uint32_t base);
int32_t UARTCharGet(uint32_t base);
bool UARTCharPutNonBlocking(uint32_t base, uint8_t c);
void UARTCharPut(uint32_t base, uint8_t c);
void UARTIntEnable(uint32_t base, uint32_t flags);
void UARTIntDisable(uint32_t base, uint32_t flags);
uint32_t UARTIntStatus(uint32_t base, bool masked);
void UARTIntClear(uint32_t base, uint32_t flags);

/* ---- driverlib/timer.h ---- */
#define TIMER_CFG_ONE_SHOT 0x21u
#define TIMER_CFG_PERIODIC 0x22u
#define TIMER_A 0x000000ffu
#define TIMER_B 0x0000ff00u
#define TIMER_BOTH 0x0000ffffu
#define TIMER_TIMA_TIMEOUT 0x1u
void TimerConfigure(uint32_t base, uint32_t config);
void TimerLoadSet(uint32_t base, uint32_t timer, uint32_t value);
uint32_t TimerLoadGet(uint32_t base, uint32_t timer);
void TimerEnable(uint32_t base, uint32_t timer);
void TimerDisable(uint32_t base, uint32_t timer);
void TimerIntEnable(uint32_t base, uint32_t flags);
void TimerIntDisable(uint32_t base, uint32_t flags);
uint32_t TimerIntStatus(uint32_t base, bool masked);
void TimerIntClear(uint32_t base, uint32_t flags);

/* ---- driverlib/adc.h (sequencer 3, one step, processor trigger) ---- */
#define ADC_TRIGGER_PROCESSOR 0x0u
#define ADC_CTL_CH0 0x00u
#define ADC_CTL_IE  0x40u
#define ADC_CTL_END 0x20u
void ADCSequenceConfigure(uint32_t base, uint32_t seq, uint32_t trigger, uint32_t priority);
void ADCSequenceStepConfigure(uint32_t base, uint32_t seq, uint32_t step, uint32_t config);
void ADCSequenceEnable(uint32_t base, uint32_t seq);
void ADCSequenceDisable(uint32_t base, uint32_t seq);
void ADCProcessorTrigger(uint32_t base, uint32_t seq);
uint32_t ADCIntStatus(uint32_t base, uint32_t seq, bool masked);
void ADCIntClear(uint32_t base, uint32_t seq);
int32_t ADCSequenceDataGet(uint32_t base, uint32_t seq, uint32_t *buf);

/* ---- driverlib/pwm.h (generator 0, output 0) ---- */
#define PWM_GEN_0 0x40u
#define PWM_OUT_0 0x40u
#define PWM_OUT_0_BIT 0x1u
#define PWM_GEN_MODE_DOWN 0x0u
#define PWM_GEN_MODE_NO_SYNC 0x0u
#define PWM_INT_GEN_0 0x1u
#define PWM_INT_CNT_LOAD 0x2u
void PWMGenConfigure(uint32_t base, uint32_t gen, uint32_t config);
void PWMGenPeriodSet(uint32_t base, uint32_t gen, uint32_t period);
uint32_t PWMGenPeriodGet(uint32_t base, uint32_t gen);
void PWMPulseWidthSet(uint32_t base, uint32_t out, uint32_t width);
uint32_t PWMPulseWidthGet(uint32_t base, uint32_t out);
void PWMGenEnable(uint32_t base, uint32_t gen);
void PWMGenDisable(uint32_t base, uint32_t gen);
void PWMOutputState(uint32_t base, uint32_t outs, bool enable);
void PWMIntEnable(uint32_t base, uint32_t gens);
void PWMGenIntTrigEnable(uint32_t base, uint32_t gen, uint32_t trig);
void PWMGenIntClear(uint32_t base, uint32_t gen, uint32_t ints);

/* ---- utils/uartstdio.h ---- */
void UARTStdioConfig(uint32_t port, uint32_t baud, uint32_t srcClock);
int UARTgets(char *buf, uint32_t len);
unsigned char UARTgetc(void);
int UARTwrite(const char *buf, uint32_t len);
void UARTprintf(const char *fmt, ...);
void UARTvprintf(const char *fmt, va_list args);
int UARTPeek(unsigned char c);
void UARTFlushTx(bool discard);
void UARTFlushRx(void);
int UARTRxBytesAvail(void);
int UARTTxBytesFree(void);
void UARTEchoSet(bool enable);

/* ROM_ names: TivaWare's ROM table calls map to the same functions */
#define ROM_SysCtlPeripheralEnable SysCtlPeripheralEnable
#define ROM_SysCtlClockSet SysCtlClockSet
#define ROM_SysCtlClockGet SysCtlClockGet
#define ROM_SysCtlDelay SysCtlDelay
#define ROM_GPIOPinConfigure GPIOPinConfigure
#define ROM_GPIOPinTypeGPIOOutput GPIOPinTypeGPIOOutput
#define ROM_GPIOPinTypeGPIOInput GPIOPinTypeGPIOInput
#define ROM_GPIOPinTypeUART GPIOPinTypeUART
#define ROM_GPIOPinWrite GPIOPinWrite
#define ROM_GPIOPinRead GPIOPinRead
#define ROM_FPULazyStackingEnable FPULazyStackingEnable
#define ROM_FPUEnable FPUEnable
#define ROM_IntMasterEnable IntMasterEnable
#define ROM_IntMasterDisable IntMasterDisable
#define ROM_IntEnable IntEnable
#define ROM_IntDisable IntDisable
#define ROM_IntPrioritySet IntPrioritySet
#define ROM_SysTickEnable SysTickEnable
#define ROM_SysTickDisable SysTickDisable
#define ROM_SysTickPeriodSet SysTickPeriodSet
#define ROM_SysTickValueGet SysTickValueGet
#define ROM_SysTickIntEnable SysTickIntEnable
#define ROM_UARTConfigSetExpClk UARTConfigSetExpClk
#define ROM_UARTEnable UARTEnable
#define ROM_UARTCharsAvail UARTCharsAvail
#define ROM_UARTCharGetNonBlocking UARTCharGetNonBlocking
#define ROM_UARTCharPutNonBlocking UARTCharPutNonBlocking
#define ROM_UARTCharGet UARTCharGet
#define ROM_UARTCharPut UARTCharPut
#define ROM_UARTIntEnable UARTIntEnable
#define ROM_UARTIntStatus UARTIntStatus
#define ROM_UARTIntClear UARTIntClear
#define ROM_TimerConfigure TimerConfigure
#define ROM_TimerLoadSet TimerLoadSet
#define ROM_TimerEnable TimerEnable
#define ROM_TimerIntEnable TimerIntEnable
#define ROM_TimerIntClear TimerIntClear
#define ROM_TimerIntStatus TimerIntStatus

#ifdef __cplusplus
}
#endif
#endif
