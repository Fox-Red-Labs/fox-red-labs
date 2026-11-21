#include "hal_data.h"
iic_master_instance_ctrl_t g_i2c_master_ctrl;
const i2c_master_cfg_t g_i2c_master_cfg = { .channel = 0, .rate = I2C_MASTER_RATE_STANDARD, .slave = 0x48, .addr_mode = I2C_MASTER_ADDR_MODE_7BIT,
  .rxi_irq = FSP_INVALID_VECTOR, .txi_irq = FSP_INVALID_VECTOR, .tei_irq = FSP_INVALID_VECTOR, .eri_irq = FSP_INVALID_VECTOR, .p_callback = i2c_master_callback };
ioport_instance_ctrl_t g_ioport_ctrl;
const ioport_cfg_t g_bsp_pin_cfg = { 0, 0 };
