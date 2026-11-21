#include "hal_data.h"
static spi_baud_setting_t g_spi_baud = { 1000000u };
static const sci_spi_extended_cfg_t g_spi_ext = { &g_spi_baud };
sci_spi_instance_ctrl_t g_spi_ctrl;
const spi_cfg_t g_spi_cfg = { .channel = 0, .rxi_irq = FSP_INVALID_VECTOR, .txi_irq = FSP_INVALID_VECTOR, .tei_irq = FSP_INVALID_VECTOR, .eri_irq = FSP_INVALID_VECTOR,
  .operating_mode = SPI_MODE_MASTER, .clk_phase = SPI_CLK_PHASE_EDGE_ODD, .clk_polarity = SPI_CLK_POLARITY_LOW, .mode_fault = SPI_MODE_FAULT_ERROR_DISABLE,
  .bit_order = SPI_BIT_ORDER_MSB_FIRST, .p_callback = sci_spi_callback, .p_extend = &g_spi_ext };
ioport_instance_ctrl_t g_ioport_ctrl;
static const ioport_pin_cfg_t g_pins[] = { { BSP_IO_PORT_04_PIN_13, IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_LOW } };   /* the example's chip select (PA13 here) */
const ioport_cfg_t g_bsp_pin_cfg = { 1, g_pins };
