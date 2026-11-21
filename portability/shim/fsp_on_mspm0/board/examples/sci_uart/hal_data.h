/* What the FSP Configurator writes for the sci_uart example, as a LP-MSPM0G3507 board layer: UART0 at 115200, GPT PWM, pin set-up. */
#ifndef HAL_DATA_H_
#define HAL_DATA_H_
#include "fr_fsp_mspm0.h"
extern sci_uart_instance_ctrl_t g_uart_ctrl; extern const uart_cfg_t g_uart_cfg; extern const uart_instance_t g_uart;
extern gpt_instance_ctrl_t g_timer_ctrl; extern const timer_cfg_t g_timer_cfg;
extern ioport_instance_ctrl_t g_ioport_ctrl; extern const ioport_cfg_t g_bsp_pin_cfg;
void user_uart_callback(uart_callback_args_t *p_args);
#endif
