/* Renesas FSP (RA) driver API on MSPM0 DriverLib: thin shim for the LP-MSPM0G3507.
 *
 * Force-include this header and link fr_fsp_mspm0.c plus ../mspm0_core/fr_core.c. Application source written for r_ioport, r_sci_uart,
 * r_sci_spi, r_spi, r_iic_master, r_gpt and R_BSP_SoftwareDelay stays as Renesas wrote it. What the FSP Configurator writes (hal_data.c,
 * hal_data.h, pin_data.c, main.c) is written for the LaunchPad in board/. Names follow the public headers in github.com/renesas/fsp
 * (ra/fsp/inc/api, ra/fsp/inc/instances); behaviour follows MSPM0 hardware. Every difference is a row in docs/porting/renesas-fsp.md.
 * Not Renesas code: no FSP source is copied.
 * Pin numbers: an RA port-and-pin name maps to a GPIO pin by FR_FSP_PIN(): ports 0 to 3 are PA0-15, PA16-31, PB0-15, PB16-31, and
 * ports 4 to 15 repeat that order (port 4 is PA0-15 again). Instances: SCI channel 0 and UART channel 0 are UART0 (the backchannel),
 * SPI channel 0 is SPI1, IIC channel 0 is I2C1, GPT channel 0 is TIMG7 (CC1 on PA27 is GTIOCB, CC0 on PA26 is GTIOCA).
 */
#ifndef FR_FSP_MSPM0_H
#define FR_FSP_MSPM0_H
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
#define FR_FSP_MSPM0 1
#define FSP_PARAMETER_NOT_USED(p) (void)((p))
typedef uint32_t ioport_size_t;

/* ---- fsp_common_api ---- */
typedef enum e_fsp_err {
  FSP_SUCCESS = 0, FSP_ERR_ASSERTION = 1, FSP_ERR_INVALID_POINTER = 2, FSP_ERR_INVALID_ARGUMENT = 3, FSP_ERR_INVALID_CHANNEL = 4, FSP_ERR_INVALID_MODE = 5,
  FSP_ERR_UNSUPPORTED = 6, FSP_ERR_NOT_OPEN = 7, FSP_ERR_IN_USE = 8, FSP_ERR_OUT_OF_MEMORY = 9, FSP_ERR_HW_LOCKED = 10, FSP_ERR_IRQ_BSP_DISABLED = 11,
  FSP_ERR_OVERFLOW = 12, FSP_ERR_UNDERFLOW = 13, FSP_ERR_ALREADY_OPEN = 14, FSP_ERR_APPROXIMATION = 15, FSP_ERR_CLAMPED = 16, FSP_ERR_INVALID_RATE = 17,
  FSP_ERR_ABORTED = 18, FSP_ERR_NOT_ENABLED = 19, FSP_ERR_TIMEOUT = 20, FSP_ERR_INVALID_ADDRESS = 22, FSP_ERR_INVALID_SIZE = 23, FSP_ERR_INVALID_CALL = 26,
  FSP_ERR_INVALID_HW_CONDITION = 27, FSP_ERR_INVALID_STATE = 30, FSP_ERR_NOT_INITIALIZED = 33, FSP_ERR_NOT_FOUND = 34, FSP_ERR_NO_CALLBACK_MEMORY = 35,
  FSP_ERR_BUFFER_EMPTY = 36, FSP_ERR_INVALID_DATA = 37, FSP_ERR_INTERNAL = 100, FSP_ERR_FRAMING = 200, FSP_ERR_BREAK_DETECT = 201, FSP_ERR_PARITY = 202,
  FSP_ERR_RXBUF_OVERFLOW = 203, FSP_ERR_TRANSFER_ABORTED = 300, FSP_ERR_MODE_FAULT = 301, FSP_ERR_READ_OVERFLOW = 302, FSP_ERR_OVERRUN = 304
} fsp_err_t;
typedef union { uint32_t version_id; struct { uint32_t patch : 8; uint32_t minor : 8; uint32_t major : 8; uint32_t build : 8; } version_id_b; } fsp_pack_version_t;
#define FSP_INVALID_VECTOR (-33)
fsp_err_t R_FSP_VersionGet(fsp_pack_version_t *p_version);
typedef enum e_bsp_warm_start_event { BSP_WARM_START_RESET = 0, BSP_WARM_START_POST_C = 1 } bsp_warm_start_event_t;
void R_BSP_WarmStart(bsp_warm_start_event_t event);
void hal_entry(void);
typedef enum e_bsp_delay_units { BSP_DELAY_UNITS_SECONDS = 1000000, BSP_DELAY_UNITS_MILLISECONDS = 1000, BSP_DELAY_UNITS_MICROSECONDS = 1 } bsp_delay_units_t;
void R_BSP_SoftwareDelay(uint32_t delay, bsp_delay_units_t units);
#define BSP_DELAY_US_PER_SECOND 1000000
typedef int IRQn_FSP_t;

/* ---- r_ioport ---- */
typedef enum e_bsp_io_port_pin {
#include "fr_fsp_pins.inc"
} bsp_io_port_pin_t;
typedef enum e_bsp_io_port { BSP_IO_PORT_00 = 0x0000, BSP_IO_PORT_01 = 0x0100, BSP_IO_PORT_02 = 0x0200, BSP_IO_PORT_03 = 0x0300 } bsp_io_port_t;
typedef enum e_bsp_io_level { BSP_IO_LEVEL_LOW = 0, BSP_IO_LEVEL_HIGH = 1 } bsp_io_level_t;
#define IOPORT_CFG_PORT_DIRECTION_INPUT  (0u << 2)
#define IOPORT_CFG_PORT_DIRECTION_OUTPUT (1u << 2)
#define IOPORT_CFG_PORT_OUTPUT_LOW       (0u << 8)
#define IOPORT_CFG_PORT_OUTPUT_HIGH      (1u << 8)
#define IOPORT_CFG_PULLUP_ENABLE         (1u << 4)
typedef struct { bsp_io_port_pin_t pin; uint32_t pin_cfg; } ioport_pin_cfg_t;
typedef struct { uint16_t number_of_pins; const ioport_pin_cfg_t *p_pin_cfg_data; } ioport_cfg_t;
typedef void ioport_ctrl_t;
typedef struct { uint32_t open; const ioport_cfg_t *p_cfg; } ioport_instance_ctrl_t;
fsp_err_t R_IOPORT_Open(ioport_ctrl_t *const p_ctrl, const ioport_cfg_t *p_cfg);
fsp_err_t R_IOPORT_Close(ioport_ctrl_t *const p_ctrl);
fsp_err_t R_IOPORT_PinsCfg(ioport_ctrl_t *const p_ctrl, const ioport_cfg_t *p_cfg);
fsp_err_t R_IOPORT_PinCfg(ioport_ctrl_t *const p_ctrl, bsp_io_port_pin_t pin, uint32_t cfg);
fsp_err_t R_IOPORT_PinRead(ioport_ctrl_t *const p_ctrl, bsp_io_port_pin_t pin, bsp_io_level_t *p_pin_value);
fsp_err_t R_IOPORT_PinWrite(ioport_ctrl_t *const p_ctrl, bsp_io_port_pin_t pin, bsp_io_level_t level);
fsp_err_t R_IOPORT_PortRead(ioport_ctrl_t *const p_ctrl, bsp_io_port_t port, ioport_size_t *p_port_value);
fsp_err_t R_IOPORT_PortWrite(ioport_ctrl_t *const p_ctrl, bsp_io_port_t port, ioport_size_t value, ioport_size_t mask);
fsp_err_t R_IOPORT_PortDirectionSet(ioport_ctrl_t *const p_ctrl, bsp_io_port_t port, ioport_size_t direction_values, ioport_size_t mask);
typedef struct { ioport_ctrl_t *p_ctrl; const ioport_cfg_t *p_cfg; } ioport_instance_t;

/* ---- r_uart_api and r_sci_uart ---- */
typedef enum { UART_EVENT_RX_COMPLETE = 1u << 0, UART_EVENT_TX_COMPLETE = 1u << 1, UART_EVENT_RX_CHAR = 1u << 2, UART_EVENT_ERR_PARITY = 1u << 3,
  UART_EVENT_ERR_FRAMING = 1u << 4, UART_EVENT_ERR_OVERFLOW = 1u << 5, UART_EVENT_BREAK_DETECT = 1u << 6, UART_EVENT_TX_DATA_EMPTY = 1u << 7 } uart_event_t;
typedef enum { UART_DATA_BITS_9 = 0U, UART_DATA_BITS_8 = 2U, UART_DATA_BITS_7 = 3U } uart_data_bits_t;
typedef enum { UART_PARITY_OFF = 0U, UART_PARITY_ZERO = 1U, UART_PARITY_EVEN = 2U, UART_PARITY_ODD = 3U } uart_parity_t;
typedef enum { UART_STOP_BITS_1 = 0U, UART_STOP_BITS_2 = 1U } uart_stop_bits_t;
typedef enum { UART_DIR_RX_TX = 3U, UART_DIR_RX = 1U, UART_DIR_TX = 2U } uart_dir_t;
typedef struct { uint32_t write_bytes_max; uint32_t read_bytes_max; } uart_info_t;
typedef struct { uint32_t channel; uart_event_t event; uint32_t data; void *p_context; } uart_callback_args_t;
typedef struct { int unused; } transfer_instance_t;
typedef enum { IRQ_NONE = 0 } fr_irq_none_t;
typedef struct {
  uint8_t channel; uart_data_bits_t data_bits; uart_parity_t parity; uart_stop_bits_t stop_bits;
  uint8_t rxi_ipl; int rxi_irq; uint8_t txi_ipl; int txi_irq; uint8_t tei_ipl; int tei_irq; uint8_t eri_ipl; int eri_irq;
  transfer_instance_t const *p_transfer_rx; transfer_instance_t const *p_transfer_tx;
  void (*p_callback)(uart_callback_args_t *p_args); void *p_context; void const *p_extend;
} uart_cfg_t;
typedef void uart_ctrl_t;
/* On RA the baud setting is divider registers the Configurator computes; here it is the rate in bits per second. */
typedef struct { uint32_t baud_bps; } baud_setting_t;
typedef struct { baud_setting_t *p_baud_setting; } sci_uart_extended_cfg_t;
typedef struct { uint32_t open; uart_cfg_t const *p_cfg; void (*p_callback)(uart_callback_args_t *); void *p_context;
  uint8_t const *p_tx; volatile uint32_t tx_left; uint8_t *p_rx; volatile uint32_t rx_left; } sci_uart_instance_ctrl_t;
typedef struct st_uart_api {
  fsp_err_t (*open)(uart_ctrl_t *const, uart_cfg_t const *const); fsp_err_t (*read)(uart_ctrl_t *const, uint8_t *const, uint32_t const);
  fsp_err_t (*write)(uart_ctrl_t *const, uint8_t const *const, uint32_t const); fsp_err_t (*baudSet)(uart_ctrl_t *const, void const *const);
  fsp_err_t (*infoGet)(uart_ctrl_t *const, uart_info_t *const); fsp_err_t (*communicationAbort)(uart_ctrl_t *const, uart_dir_t);
  fsp_err_t (*callbackSet)(uart_ctrl_t *const, void (*)(uart_callback_args_t *), void *const, uart_callback_args_t *const);
  fsp_err_t (*close)(uart_ctrl_t *const);
} uart_api_t;
typedef struct { uart_ctrl_t *p_ctrl; uart_cfg_t const *p_cfg; uart_api_t const *p_api; } uart_instance_t;
extern const uart_api_t g_uart_on_sci_uart;
fsp_err_t R_SCI_UART_Open(uart_ctrl_t *const p_ctrl, uart_cfg_t const *const p_cfg);
fsp_err_t R_SCI_UART_Read(uart_ctrl_t *const p_ctrl, uint8_t *const p_dest, uint32_t const bytes);
fsp_err_t R_SCI_UART_Write(uart_ctrl_t *const p_ctrl, uint8_t const *const p_src, uint32_t const bytes);
fsp_err_t R_SCI_UART_BaudSet(uart_ctrl_t *const p_ctrl, void const *const p_baud_setting);
fsp_err_t R_SCI_UART_InfoGet(uart_ctrl_t *const p_ctrl, uart_info_t *const p_info);
fsp_err_t R_SCI_UART_Abort(uart_ctrl_t *const p_ctrl, uart_dir_t communication_to_abort);
fsp_err_t R_SCI_UART_CallbackSet(uart_ctrl_t *const p_ctrl, void (*p_callback)(uart_callback_args_t *), void *const p_context, uart_callback_args_t *const p_callback_memory);
fsp_err_t R_SCI_UART_Close(uart_ctrl_t *const p_ctrl);

/* ---- r_spi_api, r_spi and r_sci_spi (controller, 8-bit frames) ---- */
typedef enum { SPI_BIT_WIDTH_4_BITS = 3, SPI_BIT_WIDTH_8_BITS = 7, SPI_BIT_WIDTH_16_BITS = 15, SPI_BIT_WIDTH_32_BITS = 31 } spi_bit_width_t;
typedef enum { SPI_MODE_MASTER = 0, SPI_MODE_SLAVE = 1 } spi_mode_t;
typedef enum { SPI_CLK_PHASE_EDGE_ODD = 0, SPI_CLK_PHASE_EDGE_EVEN = 1 } spi_clk_phase_t;
typedef enum { SPI_CLK_POLARITY_LOW = 0, SPI_CLK_POLARITY_HIGH = 1 } spi_clk_polarity_t;
typedef enum { SPI_MODE_FAULT_ERROR_ENABLE = 0, SPI_MODE_FAULT_ERROR_DISABLE = 1 } spi_mode_fault_t;
typedef enum { SPI_BIT_ORDER_MSB_FIRST = 0, SPI_BIT_ORDER_LSB_FIRST = 1 } spi_bit_order_t;
typedef enum { SPI_EVENT_TRANSFER_COMPLETE = 1, SPI_EVENT_TRANSFER_ABORTED, SPI_EVENT_ERR_MODE_FAULT, SPI_EVENT_ERR_READ_OVERFLOW, SPI_EVENT_ERR_PARITY,
  SPI_EVENT_ERR_OVERRUN, SPI_EVENT_ERR_FRAMING, SPI_EVENT_ERR_MODE_UNDERRUN } spi_event_t;
typedef struct { uint32_t channel; spi_event_t event; void *p_context; } spi_callback_args_t;
typedef struct {
  uint8_t channel; int rxi_irq; int txi_irq; int tei_irq; int eri_irq; uint8_t rxi_ipl; uint8_t txi_ipl; uint8_t tei_ipl; uint8_t eri_ipl;
  spi_mode_t operating_mode; spi_clk_phase_t clk_phase; spi_clk_polarity_t clk_polarity; spi_mode_fault_t mode_fault; spi_bit_order_t bit_order;
  transfer_instance_t const *p_transfer_tx; transfer_instance_t const *p_transfer_rx;
  void (*p_callback)(spi_callback_args_t *p_args); void *p_context; void const *p_extend;
} spi_cfg_t;
typedef void spi_ctrl_t;
typedef struct { uint32_t baud_bps; } spi_baud_setting_t;                /* RA: divider registers; here the rate in bits per second */
typedef struct { spi_baud_setting_t *p_baud_setting; } spi_extended_cfg_t;
typedef spi_extended_cfg_t sci_spi_extended_cfg_t;
typedef struct { uint32_t open; spi_cfg_t const *p_cfg; } spi_instance_ctrl_t;
typedef spi_instance_ctrl_t sci_spi_instance_ctrl_t;
typedef struct st_spi_api {
  fsp_err_t (*open)(spi_ctrl_t *const, spi_cfg_t const *const);
  fsp_err_t (*read)(spi_ctrl_t *const, void *, uint32_t const, spi_bit_width_t const);
  fsp_err_t (*write)(spi_ctrl_t *const, void const *, uint32_t const, spi_bit_width_t const);
  fsp_err_t (*writeRead)(spi_ctrl_t *const, void const *, void *, uint32_t const, spi_bit_width_t const);
  fsp_err_t (*close)(spi_ctrl_t *const);
} spi_api_t;
typedef struct { spi_ctrl_t *p_ctrl; spi_cfg_t const *p_cfg; spi_api_t const *p_api; } spi_instance_t;
extern const spi_api_t g_spi_on_sci_spi, g_spi_on_spi;
fsp_err_t R_SCI_SPI_Open(spi_ctrl_t *p_api_ctrl, spi_cfg_t const *const p_cfg);
fsp_err_t R_SCI_SPI_Read(spi_ctrl_t *const p_api_ctrl, void *p_dest, uint32_t const length, spi_bit_width_t const bit_width);
fsp_err_t R_SCI_SPI_Write(spi_ctrl_t *const p_api_ctrl, void const *p_src, uint32_t const length, spi_bit_width_t const bit_width);
fsp_err_t R_SCI_SPI_WriteRead(spi_ctrl_t *const p_api_ctrl, void const *p_src, void *p_dest, uint32_t const length, spi_bit_width_t const bit_width);
fsp_err_t R_SCI_SPI_Close(spi_ctrl_t *const p_api_ctrl);
fsp_err_t R_SPI_Open(spi_ctrl_t *p_api_ctrl, spi_cfg_t const *const p_cfg);
fsp_err_t R_SPI_Read(spi_ctrl_t *const p_api_ctrl, void *p_dest, uint32_t const length, spi_bit_width_t const bit_width);
fsp_err_t R_SPI_Write(spi_ctrl_t *const p_api_ctrl, void const *p_src, uint32_t const length, spi_bit_width_t const bit_width);
fsp_err_t R_SPI_WriteRead(spi_ctrl_t *const p_api_ctrl, void const *p_src, void *p_dest, uint32_t const length, spi_bit_width_t const bit_width);
fsp_err_t R_SPI_Close(spi_ctrl_t *const p_api_ctrl);

/* ---- r_i2c_master_api and r_iic_master ---- */
typedef enum { I2C_MASTER_RATE_STANDARD = 100000, I2C_MASTER_RATE_FAST = 400000, I2C_MASTER_RATE_FASTPLUS = 1000000 } i2c_master_rate_t;
typedef enum { I2C_MASTER_ADDR_MODE_7BIT = 1, I2C_MASTER_ADDR_MODE_10BIT = 2 } i2c_master_addr_mode_t;
typedef enum { I2C_MASTER_EVENT_ABORTED = 1, I2C_MASTER_EVENT_RX_COMPLETE = 2, I2C_MASTER_EVENT_TX_COMPLETE = 3 } i2c_master_event_t;
typedef struct { uint32_t channel_dummy; i2c_master_event_t event; void *p_context; } i2c_master_callback_args_t;
typedef struct {
  uint8_t channel; i2c_master_rate_t rate; uint32_t slave; i2c_master_addr_mode_t addr_mode; uint8_t ipl; int rxi_irq; int txi_irq; int tei_irq; int eri_irq;
  transfer_instance_t const *p_transfer_tx; transfer_instance_t const *p_transfer_rx;
  void (*p_callback)(i2c_master_callback_args_t *p_args); void *p_context; void const *p_extend;
} i2c_master_cfg_t;
typedef void i2c_master_ctrl_t;
typedef struct { uint32_t open; i2c_master_cfg_t const *p_cfg; uint32_t slave; } iic_master_instance_ctrl_t;
typedef struct st_i2c_master_api {
  fsp_err_t (*open)(i2c_master_ctrl_t *const, i2c_master_cfg_t const *const);
  fsp_err_t (*read)(i2c_master_ctrl_t *const, uint8_t *const, uint32_t const, bool const);
  fsp_err_t (*write)(i2c_master_ctrl_t *const, uint8_t *const, uint32_t const, bool const);
  fsp_err_t (*abort)(i2c_master_ctrl_t *const);
  fsp_err_t (*slaveAddressSet)(i2c_master_ctrl_t *const, uint32_t const, i2c_master_addr_mode_t const);
  fsp_err_t (*close)(i2c_master_ctrl_t *const);
} i2c_master_api_t;
typedef struct { i2c_master_ctrl_t *p_ctrl; i2c_master_cfg_t const *p_cfg; i2c_master_api_t const *p_api; } i2c_master_instance_t;
extern const i2c_master_api_t g_i2c_master_on_iic;
fsp_err_t R_IIC_MASTER_Open(i2c_master_ctrl_t *const p_api_ctrl, i2c_master_cfg_t const *const p_cfg);
fsp_err_t R_IIC_MASTER_Read(i2c_master_ctrl_t *const p_api_ctrl, uint8_t *const p_dest, uint32_t const bytes, bool const restart);
fsp_err_t R_IIC_MASTER_Write(i2c_master_ctrl_t *const p_api_ctrl, uint8_t *const p_src, uint32_t const bytes, bool const restart);
fsp_err_t R_IIC_MASTER_Abort(i2c_master_ctrl_t *const p_api_ctrl);
fsp_err_t R_IIC_MASTER_SlaveAddressSet(i2c_master_ctrl_t *const p_api_ctrl, uint32_t const slave, i2c_master_addr_mode_t const addr_mode);
fsp_err_t R_IIC_MASTER_Close(i2c_master_ctrl_t *const p_api_ctrl);

/* ---- r_timer_api and r_gpt (PWM) ---- */
typedef enum { TIMER_MODE_PERIODIC = 0U, TIMER_MODE_ONE_SHOT = 1U, TIMER_MODE_PWM = 2U } timer_mode_t;
typedef enum { TIMER_SOURCE_DIV_1 = 0, TIMER_SOURCE_DIV_2 = 1, TIMER_SOURCE_DIV_4 = 2, TIMER_SOURCE_DIV_8 = 3, TIMER_SOURCE_DIV_16 = 4, TIMER_SOURCE_DIV_32 = 5,
  TIMER_SOURCE_DIV_64 = 6, TIMER_SOURCE_DIV_128 = 7, TIMER_SOURCE_DIV_256 = 8, TIMER_SOURCE_DIV_512 = 9, TIMER_SOURCE_DIV_1024 = 10 } timer_source_div_t;
typedef enum { TIMER_EVENT_CYCLE_END = 0, TIMER_EVENT_CREST = 0 } timer_event_t;
typedef struct { timer_event_t event; uint32_t capture; void *p_context; } timer_callback_args_t;
typedef enum { GPT_IO_PIN_GTIOCA = 0, GPT_IO_PIN_GTIOCB = 1, GPT_IO_PIN_GTIOCA_AND_GTIOCB = 2 } gpt_io_pin_t;
typedef struct {
  timer_mode_t mode; uint32_t period_counts; timer_source_div_t source_div; uint32_t duty_cycle_counts;
  uint8_t channel; uint8_t cycle_end_ipl; int cycle_end_irq; void (*p_callback)(timer_callback_args_t *p_args); void *p_context; void const *p_extend;
} timer_cfg_t;
typedef void timer_ctrl_t;
typedef struct { uint32_t open; timer_cfg_t const *p_cfg; uint32_t period; } gpt_instance_ctrl_t;
fsp_err_t R_GPT_Open(timer_ctrl_t *const p_ctrl, timer_cfg_t const *const p_cfg);
fsp_err_t R_GPT_Start(timer_ctrl_t *const p_ctrl);
fsp_err_t R_GPT_Stop(timer_ctrl_t *const p_ctrl);
fsp_err_t R_GPT_PeriodSet(timer_ctrl_t *const p_ctrl, uint32_t const period_counts);
fsp_err_t R_GPT_DutyCycleSet(timer_ctrl_t *const p_ctrl, uint32_t const duty_cycle_counts, uint32_t const pin);
fsp_err_t R_GPT_Close(timer_ctrl_t *const p_ctrl);

/* the Configurator's main.c equivalent lives in board/fsp_main.c */
#ifdef __cplusplus
}
#endif
#endif
