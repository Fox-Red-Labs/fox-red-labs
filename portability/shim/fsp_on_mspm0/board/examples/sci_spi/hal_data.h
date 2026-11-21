/* What the FSP Configurator writes for the sci_spi example, as a LP-MSPM0G3507 board layer: SPI1 controller at 1 MHz, mode 0, and the chip-select pin as an output. */
#ifndef HAL_DATA_H_
#define HAL_DATA_H_
#include "fr_fsp_mspm0.h"
extern sci_spi_instance_ctrl_t g_spi_ctrl; extern const spi_cfg_t g_spi_cfg;
extern ioport_instance_ctrl_t g_ioport_ctrl; extern const ioport_cfg_t g_bsp_pin_cfg;
void sci_spi_callback(spi_callback_args_t *p_args);
#endif
