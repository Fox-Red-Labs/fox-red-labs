/* What the FSP Configurator writes for the iic_master example, as a LP-MSPM0G3507 board layer: I2C1 at 100 kHz. */
#ifndef HAL_DATA_H_
#define HAL_DATA_H_
#include "fr_fsp_mspm0.h"
extern iic_master_instance_ctrl_t g_i2c_master_ctrl; extern const i2c_master_cfg_t g_i2c_master_cfg;
extern ioport_instance_ctrl_t g_ioport_ctrl; extern const ioport_cfg_t g_bsp_pin_cfg;
void i2c_master_callback(i2c_master_callback_args_t *p_args);
#endif
