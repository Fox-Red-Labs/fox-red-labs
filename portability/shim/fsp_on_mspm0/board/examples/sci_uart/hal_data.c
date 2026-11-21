#include "hal_data.h"
static baud_setting_t g_uart_baud = { 115200u };
static const sci_uart_extended_cfg_t g_uart_ext = { &g_uart_baud };
sci_uart_instance_ctrl_t g_uart_ctrl;
const uart_cfg_t g_uart_cfg = { .channel = 0, .data_bits = UART_DATA_BITS_8, .parity = UART_PARITY_OFF, .stop_bits = UART_STOP_BITS_1,
  .rxi_irq = FSP_INVALID_VECTOR, .txi_irq = FSP_INVALID_VECTOR, .tei_irq = FSP_INVALID_VECTOR, .eri_irq = FSP_INVALID_VECTOR,
  .p_callback = user_uart_callback, .p_extend = &g_uart_ext };
const uart_instance_t g_uart = { &g_uart_ctrl, &g_uart_cfg, &g_uart_on_sci_uart };
gpt_instance_ctrl_t g_timer_ctrl;
const timer_cfg_t g_timer_cfg = { .mode = TIMER_MODE_PWM, .period_counts = 1000u, .source_div = TIMER_SOURCE_DIV_1, .duty_cycle_counts = 0u, .channel = 0,
  .cycle_end_irq = FSP_INVALID_VECTOR };
ioport_instance_ctrl_t g_ioport_ctrl;
const ioport_cfg_t g_bsp_pin_cfg = { 0, 0 };
