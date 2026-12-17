// Unity output to the board's UART (see board/uart_io.cc). Included through -DUNITY_INCLUDE_CONFIG_H.
#ifndef UNITY_CONFIG_H
#define UNITY_CONFIG_H
#ifdef __cplusplus
extern "C" {
#endif
int ti_uart_putc(int c);
#ifdef __cplusplus
}
#endif
#define UNITY_OUTPUT_CHAR(c) ((void)ti_uart_putc(c))
#endif
