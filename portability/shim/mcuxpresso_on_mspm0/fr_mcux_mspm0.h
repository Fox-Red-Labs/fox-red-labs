/* NXP MCUXpresso SDK driver API (fsl_*) on MSPM0 DriverLib: thin shim for the LP-MSPM0G3507.
 *
 * Force-include this header and link fr_mcux_mspm0.c plus ../mspm0_core/fr_core.c. Application source written for fsl_gpio, fsl_lpuart,
 * fsl_lpspi and fsl_lpi2c stays as NXP wrote it. What NXP keeps in board files (board.h, app.h, pin_mux.h, clock_config.h) is written for the
 * LaunchPad in board/. Names follow NXP's public driver headers (mcuxsdk-core, drivers/*); behaviour follows MSPM0 hardware, and every place
 * where the two differ is a row in docs/porting/nxp-mcuxpresso.md and data/porting/apis/mcuxpresso.json. Not NXP code: no NXP source is copied.
 * Instances: LPUART0 is UART0 (the backchannel), LPSPI0 is SPI1, LPI2C0 is I2C1, GPIO0 is GPIOA and GPIO1 is GPIOB.
 */
#ifndef FR_MCUX_MSPM0_H
#define FR_MCUX_MSPM0_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "fr_core.h"

#ifdef __cplusplus
extern "C" {
#endif
#define FR_MCUX_MSPM0 1
#define MCUXSDK_VERSION_FULL_STR "shim-0.1 (fsl_* names on MSPM0 DriverLib)"
#define SDK_ISR_EXIT_BARRIER __DSB()
#define __WEAK __attribute__((weak))

/* ---- fsl_common ---- */
typedef int32_t status_t;
#define MAKE_STATUS(group, code) ((((group)*100L) + (code)))
enum { kStatusGroup_Generic = 0, kStatusGroup_LPSPI = 4, kStatusGroup_LPI2C = 9, kStatusGroup_LPUART = 13 };
enum {
  kStatus_Success = 0, kStatus_Fail = 1, kStatus_ReadOnly = 2, kStatus_OutOfRange = 3, kStatus_InvalidArgument = 4, kStatus_Timeout = 5,
  kStatus_NoTransferInProgress = 6, kStatus_Busy = 7, kStatus_NoData = 8
};
void SDK_DelayAtLeastUs(uint32_t delayTime_us, uint32_t coreClock_Hz);
static inline status_t EnableIRQ(IRQn_Type irq) { NVIC_EnableIRQ(irq); return kStatus_Success; }
static inline status_t DisableIRQ(IRQn_Type irq) { NVIC_DisableIRQ(irq); return kStatus_Success; }
static inline uint32_t DisableGlobalIRQ(void) { uint32_t p = __get_PRIMASK(); __disable_irq(); return p; }
static inline void EnableGlobalIRQ(uint32_t p) { __set_PRIMASK(p); }

/* ---- fsl_gpio ---- */
typedef GPIO_Regs GPIO_Type;
#define GPIO0 GPIOA
#define GPIO1 GPIOB
typedef enum { kGPIO_DigitalInput = 0U, kGPIO_DigitalOutput = 1U } gpio_pin_direction_t;
typedef struct { gpio_pin_direction_t pinDirection; uint8_t outputLogic; } gpio_pin_config_t;
typedef enum {
  kGPIO_InterruptStatusFlagDisabled = 0x0U, kGPIO_InterruptLogicZero = 0x8U, kGPIO_InterruptRisingEdge = 0x9U, kGPIO_InterruptFallingEdge = 0xAU,
  kGPIO_InterruptEitherEdge = 0xBU, kGPIO_InterruptLogicOne = 0xCU
} gpio_interrupt_config_t;
void GPIO_PinInit(GPIO_Type *base, uint32_t pin, const gpio_pin_config_t *config);
static inline void GPIO_PinWrite(GPIO_Type *base, uint32_t pin, uint8_t output) { if (output) DL_GPIO_setPins(base, 1u << pin); else DL_GPIO_clearPins(base, 1u << pin); }
static inline void GPIO_PortSet(GPIO_Type *base, uint32_t mask) { DL_GPIO_setPins(base, mask); }
static inline void GPIO_PortClear(GPIO_Type *base, uint32_t mask) { DL_GPIO_clearPins(base, mask); }
static inline void GPIO_PortToggle(GPIO_Type *base, uint32_t mask) { DL_GPIO_togglePins(base, mask); }
static inline uint32_t GPIO_PinRead(GPIO_Type *base, uint32_t pin) { return DL_GPIO_readPins(base, 1u << pin) ? 1u : 0u; }
void GPIO_SetPinInterruptConfig(GPIO_Type *base, uint32_t pin, gpio_interrupt_config_t config);
uint32_t GPIO_GpioGetInterruptFlags(GPIO_Type *base);
void GPIO_GpioClearInterruptFlags(GPIO_Type *base, uint32_t mask);
static inline void GPIO_PortClearInterruptFlags(GPIO_Type *base, uint32_t mask) { GPIO_GpioClearInterruptFlags(base, mask); }
static inline uint32_t GPIO_PortGetInterruptFlags(GPIO_Type *base) { return GPIO_GpioGetInterruptFlags(base); }

/* ---- fsl_lpuart ---- */
typedef UART_Regs LPUART_Type;
#define LPUART0 UART0
typedef enum { kLPUART_ParityDisabled = 0x0U, kLPUART_ParityEven = 0x2U, kLPUART_ParityOdd = 0x3U } lpuart_parity_mode_t;
typedef enum { kLPUART_OneStopBit = 0U, kLPUART_TwoStopBit = 1U } lpuart_stop_bit_count_t;
typedef enum { kLPUART_EightDataBits = 0x0U, kLPUART_SevenDataBits = 0x1U } lpuart_data_bits_t;
enum {
  kStatus_LPUART_TxBusy = 1300, kStatus_LPUART_RxBusy = 1301, kStatus_LPUART_TxIdle = 1302, kStatus_LPUART_RxIdle = 1303,
  kStatus_LPUART_TxWatermarkTooLarge = 1304, kStatus_LPUART_RxWatermarkTooLarge = 1305, kStatus_LPUART_FlagCannotClearManually = 1306,
  kStatus_LPUART_Error = 1307, kStatus_LPUART_RxRingBufferOverrun = 1308, kStatus_LPUART_RxHardwareOverrun = 1309, kStatus_LPUART_NoiseError = 1310,
  kStatus_LPUART_FramingError = 1311, kStatus_LPUART_ParityError = 1312, kStatus_LPUART_BaudrateNotSupport = 1313, kStatus_LPUART_IdleLineDetected = 1314,
  kStatus_LPUART_Timeout = 1315
};
enum _lpuart_flags {
  kLPUART_TxDataRegEmptyFlag = 1u << 0, kLPUART_TransmissionCompleteFlag = 1u << 1, kLPUART_RxDataRegFullFlag = 1u << 2, kLPUART_IdleLineFlag = 1u << 3,
  kLPUART_RxOverrunFlag = 1u << 4, kLPUART_NoiseErrorFlag = 1u << 5, kLPUART_FramingErrorFlag = 1u << 6, kLPUART_ParityErrorFlag = 1u << 7,
  kLPUART_TxFifoEmptyFlag = 1u << 8, kLPUART_RxFifoEmptyFlag = 1u << 9
};
enum _lpuart_interrupt_enable {
  kLPUART_TxDataRegEmptyInterruptEnable = 1u << 0, kLPUART_TransmissionCompleteInterruptEnable = 1u << 1, kLPUART_RxDataRegFullInterruptEnable = 1u << 2,
  kLPUART_RxOverrunInterruptEnable = 1u << 4, kLPUART_NoiseErrorInterruptEnable = 1u << 5, kLPUART_FramingErrorInterruptEnable = 1u << 6,
  kLPUART_ParityErrorInterruptEnable = 1u << 7,
  kLPUART_AllInterruptEnable = 0xFFu
};
typedef struct {
  uint32_t baudRate_Bps; lpuart_parity_mode_t parityMode; lpuart_data_bits_t dataBitsCount; bool isMsb; lpuart_stop_bit_count_t stopBitCount;
  uint8_t txFifoWatermark; uint8_t rxFifoWatermark; bool enableRxRTS; bool enableTxCTS; bool enableTx; bool enableRx;
} lpuart_config_t;
typedef struct _lpuart_handle lpuart_handle_t;
typedef void (*lpuart_transfer_callback_t)(LPUART_Type *base, lpuart_handle_t *handle, status_t status, void *userData);
typedef struct { union { uint8_t *data; uint8_t *rxData; const uint8_t *txData; }; size_t dataSize; } lpuart_transfer_t;
struct _lpuart_handle {
  const uint8_t *volatile txData; volatile size_t txDataSize; size_t txDataSizeAll;
  uint8_t *volatile rxData; volatile size_t rxDataSize; size_t rxDataSizeAll;
  uint8_t *rxRingBuffer; size_t rxRingBufferSize; volatile uint16_t rxRingBufferHead; volatile uint16_t rxRingBufferTail;
  lpuart_transfer_callback_t callback; void *userData; volatile uint8_t txState; volatile uint8_t rxState;
};
void LPUART_GetDefaultConfig(lpuart_config_t *config);
status_t LPUART_Init(LPUART_Type *base, const lpuart_config_t *config, uint32_t srcClock_Hz);
void LPUART_Deinit(LPUART_Type *base);
status_t LPUART_WriteBlocking(LPUART_Type *base, const uint8_t *data, size_t length);
status_t LPUART_ReadBlocking(LPUART_Type *base, uint8_t *data, size_t length);
uint32_t LPUART_GetStatusFlags(LPUART_Type *base);
status_t LPUART_ClearStatusFlags(LPUART_Type *base, uint32_t mask);
void LPUART_EnableInterrupts(LPUART_Type *base, uint32_t mask);
void LPUART_DisableInterrupts(LPUART_Type *base, uint32_t mask);
static inline void LPUART_WriteByte(LPUART_Type *base, uint8_t data) { DL_UART_Main_transmitData(base, data); }
static inline uint8_t LPUART_ReadByte(LPUART_Type *base) { return DL_UART_Main_receiveData(base); }
void LPUART_TransferCreateHandle(LPUART_Type *base, lpuart_handle_t *handle, lpuart_transfer_callback_t callback, void *userData);
void LPUART_TransferStartRingBuffer(LPUART_Type *base, lpuart_handle_t *handle, uint8_t *ringBuffer, size_t ringBufferSize);
status_t LPUART_TransferSendNonBlocking(LPUART_Type *base, lpuart_handle_t *handle, lpuart_transfer_t *xfer);
status_t LPUART_TransferReceiveNonBlocking(LPUART_Type *base, lpuart_handle_t *handle, lpuart_transfer_t *xfer, size_t *receivedBytes);
void LPUART_TransferAbortSend(LPUART_Type *base, lpuart_handle_t *handle);
void LPUART_TransferAbortReceive(LPUART_Type *base, lpuart_handle_t *handle);
void LPUART_TransferHandleIRQ(LPUART_Type *base, void *irqHandle);

/* ---- fsl_lpspi ---- */
typedef SPI_Regs LPSPI_Type;
#define LPSPI0 SPI1
typedef enum { kLPSPI_Pcs0 = 0U, kLPSPI_Pcs1 = 1U, kLPSPI_Pcs2 = 2U, kLPSPI_Pcs3 = 3U } lpspi_which_pcs_t;
typedef enum { kLPSPI_PcsActiveHigh = 1U, kLPSPI_PcsActiveLow = 0U } lpspi_pcs_polarity_config_t;
typedef enum { kLPSPI_ClockPolarityActiveHigh = 0U, kLPSPI_ClockPolarityActiveLow = 1U } lpspi_clock_polarity_t;
typedef enum { kLPSPI_ClockPhaseFirstEdge = 0U, kLPSPI_ClockPhaseSecondEdge = 1U } lpspi_clock_phase_t;
typedef enum { kLPSPI_MsbFirst = 0U, kLPSPI_LsbFirst = 1U } lpspi_shift_direction_t;
typedef enum { kLPSPI_SdiInSdoOut = 0U, kLPSPI_SdiInSdiOut = 1U, kLPSPI_SdoInSdoOut = 2U, kLPSPI_SdoInSdiOut = 3U } lpspi_pin_config_t;
typedef enum { kLpspiDataOutRetained = 0U, kLpspiDataOutTristate = 1U } lpspi_data_out_config_t;
enum { kLPSPI_MasterPcs0 = 0U << 24, kLPSPI_MasterPcs1 = 1U << 24, kLPSPI_MasterPcs2 = 2U << 24, kLPSPI_MasterPcs3 = 3U << 24, kLPSPI_MasterPcsContinuous = 1U << 20, kLPSPI_MasterByteSwap = 1U << 22 };
typedef struct {
  uint32_t baudRate; uint32_t bitsPerFrame; lpspi_clock_polarity_t cpol; lpspi_clock_phase_t cpha; lpspi_shift_direction_t direction;
  uint32_t pcsToSckDelayInNanoSec; uint32_t lastSckToPcsDelayInNanoSec; uint32_t betweenTransferDelayInNanoSec;
  lpspi_which_pcs_t whichPcs; lpspi_pcs_polarity_config_t pcsActiveHighOrLow; lpspi_pin_config_t pinCfg; lpspi_data_out_config_t dataOutConfig; bool enableInputDelay;
} lpspi_master_config_t;
typedef struct { const uint8_t *txData; uint8_t *rxData; volatile size_t dataSize; uint32_t configFlags; } lpspi_transfer_t;
void LPSPI_MasterGetDefaultConfig(lpspi_master_config_t *config);
void LPSPI_MasterInit(LPSPI_Type *base, const lpspi_master_config_t *config, uint32_t srcClock_Hz);
void LPSPI_Deinit(LPSPI_Type *base);
status_t LPSPI_MasterTransferBlocking(LPSPI_Type *base, lpspi_transfer_t *transfer);

/* ---- fsl_lpi2c (controller only) ---- */
typedef I2C_Regs LPI2C_Type;
#define LPI2C0 I2C1
typedef enum { kLPI2C_Write = 0U, kLPI2C_Read = 1U } lpi2c_direction_t;
typedef enum { kLPI2C_2PinOpenDrain = 0x0U } lpi2c_master_pin_config_t;
enum {
  kStatus_LPI2C_Busy = 900, kStatus_LPI2C_Idle = 901, kStatus_LPI2C_Nak = 902, kStatus_LPI2C_FifoError = 903, kStatus_LPI2C_BitError = 904,
  kStatus_LPI2C_ArbitrationLost = 905, kStatus_LPI2C_PinLowTimeout = 906, kStatus_LPI2C_NoTransferInProgress = 907, kStatus_LPI2C_DmaRequestFail = 908,
  kStatus_LPI2C_Timeout = 909
};
enum { kLPI2C_MasterNackDetectFlag = 1u << 10, kLPI2C_MasterBusBusyFlag = 1u << 25, kLPI2C_MasterBusyFlag = 1u << 24, kLPI2C_MasterStopDetectFlag = 1u << 9, kLPI2C_MasterArbitrationLostFlag = 1u << 11 };
enum { kLPI2C_TransferDefaultFlag = 0x00U, kLPI2C_TransferNoStartFlag = 0x01U, kLPI2C_TransferRepeatedStartFlag = 0x02U, kLPI2C_TransferNoStopFlag = 0x04U };
typedef struct {
  bool enableMaster; bool enableDoze; bool debugEnable; bool ignoreAck; lpi2c_master_pin_config_t pinConfig; uint32_t baudRate_Hz;
  uint32_t busIdleTimeout_ns; uint32_t pinLowTimeout_ns; uint8_t sdaGlitchFilterWidth_ns; uint8_t sclGlitchFilterWidth_ns;
} lpi2c_master_config_t;
typedef struct _lpi2c_master_handle lpi2c_master_handle_t;
typedef struct { uint32_t flags; uint16_t slaveAddress; lpi2c_direction_t direction; uint32_t subaddress; size_t subaddressSize; void *data; size_t dataSize; } lpi2c_master_transfer_t;
typedef void (*lpi2c_master_transfer_callback_t)(LPI2C_Type *base, lpi2c_master_handle_t *handle, status_t completionStatus, void *userData);
struct _lpi2c_master_handle { lpi2c_master_transfer_t transfer; size_t transferCount; lpi2c_master_transfer_callback_t completionCallback; void *userData; };
void LPI2C_MasterGetDefaultConfig(lpi2c_master_config_t *config);
void LPI2C_MasterInit(LPI2C_Type *base, const lpi2c_master_config_t *config, uint32_t sourceClock_Hz);
void LPI2C_MasterDeinit(LPI2C_Type *base);
uint32_t LPI2C_MasterGetStatusFlags(LPI2C_Type *base);
status_t LPI2C_MasterStart(LPI2C_Type *base, uint8_t address, lpi2c_direction_t dir);
status_t LPI2C_MasterSend(LPI2C_Type *base, void *txBuff, size_t txSize);
status_t LPI2C_MasterReceive(LPI2C_Type *base, void *rxBuff, size_t rxSize);
status_t LPI2C_MasterStop(LPI2C_Type *base);
status_t LPI2C_MasterTransferBlocking(LPI2C_Type *base, lpi2c_master_transfer_t *transfer);
void LPI2C_MasterTransferCreateHandle(LPI2C_Type *base, lpi2c_master_handle_t *handle, lpi2c_master_transfer_callback_t callback, void *userData);
status_t LPI2C_MasterTransferNonBlocking(LPI2C_Type *base, lpi2c_master_handle_t *handle, lpi2c_master_transfer_t *transfer);

/* ---- fsl_debug_console: PRINTF goes to the XDS110 backchannel on UART0 ---- */
#define kSerialPort_Uart 1U
#define DEBUGCONSOLE_REDIRECT_TO_SDK 1
status_t DbgConsole_Init(uint32_t instance, uint32_t baudRate, uint8_t device, uint32_t clkSrcFreq);
int DbgConsole_Printf(const char *fmt, ...);
int DbgConsole_Putchar(int ch);
int DbgConsole_Getchar(void);
#define PRINTF DbgConsole_Printf
#define PUTCHAR DbgConsole_Putchar
#define GETCHAR DbgConsole_Getchar

#ifdef __cplusplus
}
#endif
#endif
