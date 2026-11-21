/* SimpleLink MSP432P4 DriverLib calls on the LP-MSPM0G3507, built on MSPM0 DriverLib and ../mspm0_core.
 * Reached as <ti/devices/msp432p4xx/driverlib/driverlib.h> or "driverlib.h". Every call exists plain, with the MAP_ prefix and with the ROM_ prefix.
 * The chip runs at 32 MHz whatever the program asks for. The shim keeps the clock tree the MSP432 program believes it set (CS_ calls), and scales
 * every period, tick rate and baud rate from that believed clock to the real one, so a blink stays a blink of the same length in seconds. */
#ifndef FR_MSP432_MSPM0_H
#define FR_MSP432_MSPM0_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "fr_core.h"
#ifdef __cplusplus
extern "C" {
#endif
/* ---- constants (the names and meaning of MSP432's; the numbers are the shim's own except where a program stores them) ---- */
#define GPIO_PORT_P1 1
#define GPIO_PORT_P2 2
#define GPIO_PORT_P3 3
#define GPIO_PORT_P4 4
#define GPIO_PORT_P5 5
#define GPIO_PORT_P6 6
#define GPIO_PIN0 0x01
#define GPIO_PIN1 0x02
#define GPIO_PIN2 0x04
#define GPIO_PIN3 0x08
#define GPIO_PIN4 0x10
#define GPIO_PIN5 0x20
#define GPIO_PIN6 0x40
#define GPIO_PIN7 0x80
#define GPIO_PRIMARY_MODULE_FUNCTION 1
#define GPIO_SECONDARY_MODULE_FUNCTION 2
#define GPIO_TERTIARY_MODULE_FUNCTION 3
#define GPIO_LOW_TO_HIGH_TRANSITION 0
#define GPIO_HIGH_TO_LOW_TRANSITION 1
#define GPIO_INPUT_PIN_HIGH 1
#define GPIO_INPUT_PIN_LOW 0
#define CS_DCO_FREQUENCY_1_5 1500000u
#define CS_DCO_FREQUENCY_3 3000000u
#define CS_DCO_FREQUENCY_6 6000000u
#define CS_DCO_FREQUENCY_12 12000000u
#define CS_DCO_FREQUENCY_24 24000000u
#define CS_DCO_FREQUENCY_48 48000000u
#define CS_REFO_32KHZ 0
#define CS_REFO_128KHZ 1
#define CS_ACLK 1
#define CS_MCLK 2
#define CS_SMCLK 3
#define CS_HSMCLK 4
#define CS_BCLK 5
#define CS_LFXTCLK_SELECT 0
#define CS_VLOCLK_SELECT 1
#define CS_REFOCLK_SELECT 2
#define CS_DCOCLK_SELECT 3
#define CS_MODOSC_SELECT 4
#define CS_HFXTCLK_SELECT 5
#define CS_CLOCK_DIVIDER_1 1
#define CS_CLOCK_DIVIDER_2 2
#define CS_CLOCK_DIVIDER_4 4
#define CS_CLOCK_DIVIDER_8 8
#define CS_CLOCK_DIVIDER_16 16
#define CS_CLOCK_DIVIDER_32 32
#define CS_CLOCK_DIVIDER_64 64
#define CS_CLOCK_DIVIDER_128 128
#define PCM_AM_LDO_VCORE0 0
#define PCM_AM_LDO_VCORE1 1
#define PCM_AM_DCDC_VCORE0 4
#define PCM_AM_DCDC_VCORE1 5
#define PCM_AM_LF_VCORE0 8
#define PCM_AM_LF_VCORE1 9
#define FLASH_BANK0 1
#define FLASH_BANK1 2
#define SYSCTL_SRAM_BANK1 2
/* interrupt numbers: the shim's own list, mapped to NVIC lines in the .c */
#define INT_PORT1 1
#define INT_PORT2 2
#define INT_PORT3 3
#define INT_PORT4 4
#define INT_PORT5 5
#define INT_PORT6 6
#define INT_TA0_0 10
#define INT_TA0_N 11
#define INT_TA1_0 12
#define INT_TA1_N 13
#define INT_T32_INT1 14
#define INT_EUSCIA0 15
#define INT_ADC14 16
#define TIMER_A0_BASE 0
#define TIMER_A1_BASE 1
#define TIMER_A_CLOCKSOURCE_ACLK 1
#define TIMER_A_CLOCKSOURCE_SMCLK 2
#define TIMER_A_CLOCKSOURCE_EXTERNAL_TXCLK 3
#define TIMER_A_CLOCKSOURCE_INVERTED_EXTERNAL_TXCLK 4
#define TIMER_A_CLOCKSOURCE_DIVIDER_1 1
#define TIMER_A_CLOCKSOURCE_DIVIDER_2 2
#define TIMER_A_CLOCKSOURCE_DIVIDER_3 3
#define TIMER_A_CLOCKSOURCE_DIVIDER_4 4
#define TIMER_A_CLOCKSOURCE_DIVIDER_5 5
#define TIMER_A_CLOCKSOURCE_DIVIDER_6 6
#define TIMER_A_CLOCKSOURCE_DIVIDER_7 7
#define TIMER_A_CLOCKSOURCE_DIVIDER_8 8
#define TIMER_A_CLOCKSOURCE_DIVIDER_10 10
#define TIMER_A_CLOCKSOURCE_DIVIDER_12 12
#define TIMER_A_CLOCKSOURCE_DIVIDER_14 14
#define TIMER_A_CLOCKSOURCE_DIVIDER_16 16
#define TIMER_A_CLOCKSOURCE_DIVIDER_20 20
#define TIMER_A_CLOCKSOURCE_DIVIDER_24 24
#define TIMER_A_CLOCKSOURCE_DIVIDER_28 28
#define TIMER_A_CLOCKSOURCE_DIVIDER_32 32
#define TIMER_A_CLOCKSOURCE_DIVIDER_40 40
#define TIMER_A_CLOCKSOURCE_DIVIDER_48 48
#define TIMER_A_CLOCKSOURCE_DIVIDER_56 56
#define TIMER_A_CLOCKSOURCE_DIVIDER_64 64
#define TIMER_A_TAIE_INTERRUPT_ENABLE 1
#define TIMER_A_TAIE_INTERRUPT_DISABLE 0
#define TIMER_A_CCIE_CCR0_INTERRUPT_ENABLE 1
#define TIMER_A_CCIE_CCR0_INTERRUPT_DISABLE 0
#define TIMER_A_DO_CLEAR 1
#define TIMER_A_SKIP_CLEAR 0
#define TIMER_A_STOP_MODE 0
#define TIMER_A_UP_MODE 1
#define TIMER_A_CONTINUOUS_MODE 2
#define TIMER_A_UPDOWN_MODE 3
#define TIMER_A_CAPTURECOMPARE_REGISTER_0 0x02
#define TIMER_A_CAPTURECOMPARE_REGISTER_1 0x04
#define TIMER_A_CAPTURECOMPARE_REGISTER_2 0x06
#define TIMER_A_OUTPUTMODE_OUTBITVALUE 0
#define TIMER_A_OUTPUTMODE_SET 1
#define TIMER_A_OUTPUTMODE_TOGGLE_RESET 2
#define TIMER_A_OUTPUTMODE_SET_RESET 3
#define TIMER_A_OUTPUTMODE_TOGGLE 4
#define TIMER_A_OUTPUTMODE_RESET 5
#define TIMER_A_OUTPUTMODE_TOGGLE_SET 6
#define TIMER_A_OUTPUTMODE_RESET_SET 7
#define TIMER32_BASE 0
#define TIMER32_0_BASE 0
#define TIMER32_PRESCALER_1 1
#define TIMER32_PRESCALER_16 16
#define TIMER32_PRESCALER_256 256
#define TIMER32_16BIT 16
#define TIMER32_32BIT 32
#define TIMER32_FREE_RUN_MODE 0
#define TIMER32_PERIODIC_MODE 1
#define EUSCI_A0_BASE 0
#define EUSCI_A_UART_CLOCKSOURCE_ACLK 1
#define EUSCI_A_UART_CLOCKSOURCE_SMCLK 2
#define EUSCI_A_UART_NO_PARITY 0
#define EUSCI_A_UART_ODD_PARITY 1
#define EUSCI_A_UART_EVEN_PARITY 2
#define EUSCI_A_UART_MSB_FIRST 1
#define EUSCI_A_UART_LSB_FIRST 0
#define EUSCI_A_UART_ONE_STOP_BIT 0
#define EUSCI_A_UART_TWO_STOP_BITS 1
#define EUSCI_A_UART_MODE 0
#define EUSCI_A_UART_OVERSAMPLING_BAUDRATE_GENERATION 1
#define EUSCI_A_UART_LOW_FREQUENCY_BAUDRATE_GENERATION 0
#define EUSCI_A_UART_8_BIT_LEN 0
#define EUSCI_A_UART_7_BIT_LEN 1
#define EUSCI_A_UART_RECEIVE_INTERRUPT 0x01
#define EUSCI_A_UART_TRANSMIT_INTERRUPT 0x02
#define EUSCI_A_UART_RECEIVE_INTERRUPT_FLAG 0x01
#define EUSCI_A_UART_TRANSMIT_INTERRUPT_FLAG 0x02
#define ADC_CLOCKSOURCE_MCLK 1
#define ADC_PREDIVIDER_1 1
#define ADC_DIVIDER_1 1
#define ADC_DIVIDER_4 4
#define ADC_DIVIDER_8 8
#define ADC_MEM0 0x00000001u
#define ADC_INT0 0x00000001ULL
#define ADC_VREFPOS_AVCC_VREFNEG_VSS 0
#define ADC_INPUT_A0 0
#define ADC_AUTOMATIC_ITERATION 1
#define ADC_MANUAL_ITERATION 0
/* ---- types ---- */
typedef struct { uint_fast16_t clockSource, clockSourceDivider, timerPeriod, timerInterruptEnable_TAIE, captureCompareInterruptEnable_CCR0_CCIE, timerClear; } Timer_A_UpModeConfig;
typedef struct { uint_fast16_t clockSource, clockSourceDivider, timerPeriod, compareRegister, compareOutputMode, dutyCycle; } Timer_A_PWMConfig;
typedef struct { uint_fast8_t selectClockSource; uint_fast16_t clockPrescalar; uint_fast8_t firstModReg, secondModReg, parity, msborLsbFirst, numberofStopBits, uartMode, overSampling, dataLength; } eUSCI_UART_ConfigV1;
typedef eUSCI_UART_ConfigV1 eUSCI_UART_Config;
/* ---- calls ---- */
void WDT_A_holdTimer(void); void WDT_A_clearTimer(void);
void GPIO_setAsOutputPin(uint_fast8_t port, uint_fast16_t pins);
void GPIO_setAsInputPin(uint_fast8_t port, uint_fast16_t pins);
void GPIO_setAsInputPinWithPullUpResistor(uint_fast8_t port, uint_fast16_t pins);
void GPIO_setAsInputPinWithPullDownResistor(uint_fast8_t port, uint_fast16_t pins);
void GPIO_setAsPeripheralModuleFunctionOutputPin(uint_fast8_t port, uint_fast16_t pins, uint_fast8_t mode);
void GPIO_setAsPeripheralModuleFunctionInputPin(uint_fast8_t port, uint_fast16_t pins, uint_fast8_t mode);
void GPIO_setOutputHighOnPin(uint_fast8_t port, uint_fast16_t pins);
void GPIO_setOutputLowOnPin(uint_fast8_t port, uint_fast16_t pins);
void GPIO_toggleOutputOnPin(uint_fast8_t port, uint_fast16_t pins);
uint8_t GPIO_getInputPinValue(uint_fast8_t port, uint_fast16_t pin);
void GPIO_interruptEdgeSelect(uint_fast8_t port, uint_fast16_t pins, uint_fast8_t edge);
void GPIO_enableInterrupt(uint_fast8_t port, uint_fast16_t pins);
void GPIO_disableInterrupt(uint_fast8_t port, uint_fast16_t pins);
void GPIO_clearInterruptFlag(uint_fast8_t port, uint_fast16_t pins);
uint_fast16_t GPIO_getInterruptStatus(uint_fast8_t port, uint_fast16_t pins);
uint_fast16_t GPIO_getEnabledInterruptStatus(uint_fast8_t port);
bool CS_setDCOCenteredFrequency(uint32_t freq); void CS_setReferenceOscillatorFrequency(uint8_t f);
void CS_initClockSignal(uint32_t sig, uint32_t src, uint32_t div);
uint32_t CS_getMCLK(void); uint32_t CS_getSMCLK(void); uint32_t CS_getHSMCLK(void); uint32_t CS_getACLK(void); uint32_t CS_getBCLK(void);
bool PCM_setPowerState(uint_fast8_t s); bool PCM_gotoLPM0(void); bool PCM_gotoLPM3(void); bool PCM_gotoLPM0InterruptSafe(void);
bool FlashCtl_setWaitState(uint32_t bank, uint32_t ws); void FPU_enableModule(void); void FPU_enableLazyStacking(void); bool SysCtl_enableSRAMBankRetention(uint32_t b);
bool Interrupt_enableMaster(void); bool Interrupt_disableMaster(void);
void Interrupt_enableInterrupt(uint32_t n); void Interrupt_disableInterrupt(uint32_t n);
void Interrupt_enableSleepOnIsrExit(void); void Interrupt_disableSleepOnIsrExit(void);
void SysTick_enableModule(void); void SysTick_disableModule(void); void SysTick_setPeriod(uint32_t p); uint32_t SysTick_getValue(void);
void SysTick_enableInterrupt(void); void SysTick_disableInterrupt(void);
void Timer_A_configureUpMode(uint32_t base, const Timer_A_UpModeConfig *c);
void Timer_A_startCounter(uint32_t base, uint_fast16_t mode); void Timer_A_stopTimer(uint32_t base); void Timer_A_clearTimer(uint32_t base);
void Timer_A_generatePWM(uint32_t base, const Timer_A_PWMConfig *c);
void Timer_A_clearCaptureCompareInterrupt(uint32_t base, uint_fast16_t reg);
void Timer32_initModule(uint32_t t, uint32_t prescaler, uint32_t resolution, uint32_t mode);
void Timer32_setCount(uint32_t t, uint32_t count); void Timer32_startTimer(uint32_t t, bool oneShot); void Timer32_haltTimer(uint32_t t);
void Timer32_enableInterrupt(uint32_t t); void Timer32_disableInterrupt(uint32_t t); void Timer32_clearInterruptFlag(uint32_t t); uint32_t Timer32_getValue(uint32_t t);
bool UART_initModule(uint32_t mod, const eUSCI_UART_ConfigV1 *c); void UART_enableModule(uint32_t mod); void UART_disableModule(uint32_t mod);
void UART_enableInterrupt(uint32_t mod, uint_fast8_t mask); void UART_disableInterrupt(uint32_t mod, uint_fast8_t mask);
uint_fast8_t UART_getEnabledInterruptStatus(uint32_t mod); uint_fast8_t UART_getInterruptStatus(uint32_t mod, uint8_t mask); void UART_clearInterruptFlag(uint32_t mod, uint_fast8_t mask);
void UART_transmitData(uint32_t mod, uint_fast8_t d); uint8_t UART_receiveData(uint32_t mod);
bool ADC14_enableModule(void); bool ADC14_initModule(uint32_t src, uint32_t pre, uint32_t div, uint32_t mask);
bool ADC14_configureSingleSampleMode(uint32_t mem, bool repeat); bool ADC14_configureConversionMemory(uint32_t mem, uint32_t ref, uint32_t input, bool diff);
bool ADC14_enableSampleTimer(uint32_t mode); bool ADC14_enableConversion(void); bool ADC14_toggleConversionTrigger(void);
void ADC14_enableInterrupt(uint_fast64_t mask); uint_fast64_t ADC14_getEnabledInterruptStatus(void); void ADC14_clearInterruptFlag(uint_fast64_t mask); uint16_t ADC14_getResult(uint32_t mem);
/* MAP_ and ROM_ forms: the same functions */
#define MAP_WDT_A_holdTimer WDT_A_holdTimer
#define ROM_WDT_A_holdTimer WDT_A_holdTimer
#define MAP_WDT_A_clearTimer WDT_A_clearTimer
#define ROM_WDT_A_clearTimer WDT_A_clearTimer
#define MAP_GPIO_setAsOutputPin GPIO_setAsOutputPin
#define ROM_GPIO_setAsOutputPin GPIO_setAsOutputPin
#define MAP_GPIO_setAsInputPin GPIO_setAsInputPin
#define ROM_GPIO_setAsInputPin GPIO_setAsInputPin
#define MAP_GPIO_setAsInputPinWithPullUpResistor GPIO_setAsInputPinWithPullUpResistor
#define ROM_GPIO_setAsInputPinWithPullUpResistor GPIO_setAsInputPinWithPullUpResistor
#define MAP_GPIO_setAsInputPinWithPullDownResistor GPIO_setAsInputPinWithPullDownResistor
#define ROM_GPIO_setAsInputPinWithPullDownResistor GPIO_setAsInputPinWithPullDownResistor
#define MAP_GPIO_setAsPeripheralModuleFunctionOutputPin GPIO_setAsPeripheralModuleFunctionOutputPin
#define ROM_GPIO_setAsPeripheralModuleFunctionOutputPin GPIO_setAsPeripheralModuleFunctionOutputPin
#define MAP_GPIO_setAsPeripheralModuleFunctionInputPin GPIO_setAsPeripheralModuleFunctionInputPin
#define ROM_GPIO_setAsPeripheralModuleFunctionInputPin GPIO_setAsPeripheralModuleFunctionInputPin
#define MAP_GPIO_setOutputHighOnPin GPIO_setOutputHighOnPin
#define ROM_GPIO_setOutputHighOnPin GPIO_setOutputHighOnPin
#define MAP_GPIO_setOutputLowOnPin GPIO_setOutputLowOnPin
#define ROM_GPIO_setOutputLowOnPin GPIO_setOutputLowOnPin
#define MAP_GPIO_toggleOutputOnPin GPIO_toggleOutputOnPin
#define ROM_GPIO_toggleOutputOnPin GPIO_toggleOutputOnPin
#define MAP_GPIO_getInputPinValue GPIO_getInputPinValue
#define ROM_GPIO_getInputPinValue GPIO_getInputPinValue
#define MAP_GPIO_interruptEdgeSelect GPIO_interruptEdgeSelect
#define ROM_GPIO_interruptEdgeSelect GPIO_interruptEdgeSelect
#define MAP_GPIO_enableInterrupt GPIO_enableInterrupt
#define ROM_GPIO_enableInterrupt GPIO_enableInterrupt
#define MAP_GPIO_disableInterrupt GPIO_disableInterrupt
#define ROM_GPIO_disableInterrupt GPIO_disableInterrupt
#define MAP_GPIO_clearInterruptFlag GPIO_clearInterruptFlag
#define ROM_GPIO_clearInterruptFlag GPIO_clearInterruptFlag
#define MAP_GPIO_getInterruptStatus GPIO_getInterruptStatus
#define ROM_GPIO_getInterruptStatus GPIO_getInterruptStatus
#define MAP_GPIO_getEnabledInterruptStatus GPIO_getEnabledInterruptStatus
#define ROM_GPIO_getEnabledInterruptStatus GPIO_getEnabledInterruptStatus
#define MAP_CS_setDCOCenteredFrequency CS_setDCOCenteredFrequency
#define ROM_CS_setDCOCenteredFrequency CS_setDCOCenteredFrequency
#define MAP_CS_setReferenceOscillatorFrequency CS_setReferenceOscillatorFrequency
#define ROM_CS_setReferenceOscillatorFrequency CS_setReferenceOscillatorFrequency
#define MAP_CS_initClockSignal CS_initClockSignal
#define ROM_CS_initClockSignal CS_initClockSignal
#define MAP_CS_getMCLK CS_getMCLK
#define ROM_CS_getMCLK CS_getMCLK
#define MAP_CS_getSMCLK CS_getSMCLK
#define ROM_CS_getSMCLK CS_getSMCLK
#define MAP_CS_getHSMCLK CS_getHSMCLK
#define ROM_CS_getHSMCLK CS_getHSMCLK
#define MAP_CS_getACLK CS_getACLK
#define ROM_CS_getACLK CS_getACLK
#define MAP_CS_getBCLK CS_getBCLK
#define ROM_CS_getBCLK CS_getBCLK
#define MAP_PCM_setPowerState PCM_setPowerState
#define ROM_PCM_setPowerState PCM_setPowerState
#define MAP_PCM_gotoLPM0 PCM_gotoLPM0
#define ROM_PCM_gotoLPM0 PCM_gotoLPM0
#define MAP_PCM_gotoLPM3 PCM_gotoLPM3
#define ROM_PCM_gotoLPM3 PCM_gotoLPM3
#define MAP_PCM_gotoLPM0InterruptSafe PCM_gotoLPM0InterruptSafe
#define ROM_PCM_gotoLPM0InterruptSafe PCM_gotoLPM0InterruptSafe
#define MAP_FlashCtl_setWaitState FlashCtl_setWaitState
#define ROM_FlashCtl_setWaitState FlashCtl_setWaitState
#define MAP_FPU_enableModule FPU_enableModule
#define ROM_FPU_enableModule FPU_enableModule
#define MAP_FPU_enableLazyStacking FPU_enableLazyStacking
#define ROM_FPU_enableLazyStacking FPU_enableLazyStacking
#define MAP_SysCtl_enableSRAMBankRetention SysCtl_enableSRAMBankRetention
#define ROM_SysCtl_enableSRAMBankRetention SysCtl_enableSRAMBankRetention
#define MAP_Interrupt_enableMaster Interrupt_enableMaster
#define ROM_Interrupt_enableMaster Interrupt_enableMaster
#define MAP_Interrupt_disableMaster Interrupt_disableMaster
#define ROM_Interrupt_disableMaster Interrupt_disableMaster
#define MAP_Interrupt_enableInterrupt Interrupt_enableInterrupt
#define ROM_Interrupt_enableInterrupt Interrupt_enableInterrupt
#define MAP_Interrupt_disableInterrupt Interrupt_disableInterrupt
#define ROM_Interrupt_disableInterrupt Interrupt_disableInterrupt
#define MAP_Interrupt_enableSleepOnIsrExit Interrupt_enableSleepOnIsrExit
#define ROM_Interrupt_enableSleepOnIsrExit Interrupt_enableSleepOnIsrExit
#define MAP_Interrupt_disableSleepOnIsrExit Interrupt_disableSleepOnIsrExit
#define ROM_Interrupt_disableSleepOnIsrExit Interrupt_disableSleepOnIsrExit
#define MAP_SysTick_enableModule SysTick_enableModule
#define ROM_SysTick_enableModule SysTick_enableModule
#define MAP_SysTick_disableModule SysTick_disableModule
#define ROM_SysTick_disableModule SysTick_disableModule
#define MAP_SysTick_setPeriod SysTick_setPeriod
#define ROM_SysTick_setPeriod SysTick_setPeriod
#define MAP_SysTick_getValue SysTick_getValue
#define ROM_SysTick_getValue SysTick_getValue
#define MAP_SysTick_enableInterrupt SysTick_enableInterrupt
#define ROM_SysTick_enableInterrupt SysTick_enableInterrupt
#define MAP_SysTick_disableInterrupt SysTick_disableInterrupt
#define ROM_SysTick_disableInterrupt SysTick_disableInterrupt
#define MAP_Timer_A_configureUpMode Timer_A_configureUpMode
#define ROM_Timer_A_configureUpMode Timer_A_configureUpMode
#define MAP_Timer_A_startCounter Timer_A_startCounter
#define ROM_Timer_A_startCounter Timer_A_startCounter
#define MAP_Timer_A_stopTimer Timer_A_stopTimer
#define ROM_Timer_A_stopTimer Timer_A_stopTimer
#define MAP_Timer_A_generatePWM Timer_A_generatePWM
#define ROM_Timer_A_generatePWM Timer_A_generatePWM
#define MAP_Timer_A_clearCaptureCompareInterrupt Timer_A_clearCaptureCompareInterrupt
#define ROM_Timer_A_clearCaptureCompareInterrupt Timer_A_clearCaptureCompareInterrupt
#define MAP_Timer_A_clearTimer Timer_A_clearTimer
#define ROM_Timer_A_clearTimer Timer_A_clearTimer
#define MAP_Timer32_initModule Timer32_initModule
#define ROM_Timer32_initModule Timer32_initModule
#define MAP_Timer32_setCount Timer32_setCount
#define ROM_Timer32_setCount Timer32_setCount
#define MAP_Timer32_startTimer Timer32_startTimer
#define ROM_Timer32_startTimer Timer32_startTimer
#define MAP_Timer32_haltTimer Timer32_haltTimer
#define ROM_Timer32_haltTimer Timer32_haltTimer
#define MAP_Timer32_enableInterrupt Timer32_enableInterrupt
#define ROM_Timer32_enableInterrupt Timer32_enableInterrupt
#define MAP_Timer32_disableInterrupt Timer32_disableInterrupt
#define ROM_Timer32_disableInterrupt Timer32_disableInterrupt
#define MAP_Timer32_clearInterruptFlag Timer32_clearInterruptFlag
#define ROM_Timer32_clearInterruptFlag Timer32_clearInterruptFlag
#define MAP_Timer32_getValue Timer32_getValue
#define ROM_Timer32_getValue Timer32_getValue
#define MAP_UART_initModule UART_initModule
#define ROM_UART_initModule UART_initModule
#define MAP_UART_enableModule UART_enableModule
#define ROM_UART_enableModule UART_enableModule
#define MAP_UART_disableModule UART_disableModule
#define ROM_UART_disableModule UART_disableModule
#define MAP_UART_enableInterrupt UART_enableInterrupt
#define ROM_UART_enableInterrupt UART_enableInterrupt
#define MAP_UART_disableInterrupt UART_disableInterrupt
#define ROM_UART_disableInterrupt UART_disableInterrupt
#define MAP_UART_getEnabledInterruptStatus UART_getEnabledInterruptStatus
#define ROM_UART_getEnabledInterruptStatus UART_getEnabledInterruptStatus
#define MAP_UART_getInterruptStatus UART_getInterruptStatus
#define ROM_UART_getInterruptStatus UART_getInterruptStatus
#define MAP_UART_clearInterruptFlag UART_clearInterruptFlag
#define ROM_UART_clearInterruptFlag UART_clearInterruptFlag
#define MAP_UART_transmitData UART_transmitData
#define ROM_UART_transmitData UART_transmitData
#define MAP_UART_receiveData UART_receiveData
#define ROM_UART_receiveData UART_receiveData
#define MAP_ADC14_enableModule ADC14_enableModule
#define ROM_ADC14_enableModule ADC14_enableModule
#define MAP_ADC14_initModule ADC14_initModule
#define ROM_ADC14_initModule ADC14_initModule
#define MAP_ADC14_configureSingleSampleMode ADC14_configureSingleSampleMode
#define ROM_ADC14_configureSingleSampleMode ADC14_configureSingleSampleMode
#define MAP_ADC14_configureConversionMemory ADC14_configureConversionMemory
#define ROM_ADC14_configureConversionMemory ADC14_configureConversionMemory
#define MAP_ADC14_enableSampleTimer ADC14_enableSampleTimer
#define ROM_ADC14_enableSampleTimer ADC14_enableSampleTimer
#define MAP_ADC14_enableConversion ADC14_enableConversion
#define ROM_ADC14_enableConversion ADC14_enableConversion
#define MAP_ADC14_toggleConversionTrigger ADC14_toggleConversionTrigger
#define ROM_ADC14_toggleConversionTrigger ADC14_toggleConversionTrigger
#define MAP_ADC14_enableInterrupt ADC14_enableInterrupt
#define ROM_ADC14_enableInterrupt ADC14_enableInterrupt
#define MAP_ADC14_getEnabledInterruptStatus ADC14_getEnabledInterruptStatus
#define ROM_ADC14_getEnabledInterruptStatus ADC14_getEnabledInterruptStatus
#define MAP_ADC14_clearInterruptFlag ADC14_clearInterruptFlag
#define ROM_ADC14_clearInterruptFlag ADC14_clearInterruptFlag
#define MAP_ADC14_getResult ADC14_getResult
#define ROM_ADC14_getResult ADC14_getResult
#ifdef __cplusplus
}
#endif
#endif
