// SPDX-License-Identifier: BSD-3-Clause
// Host-test stub of the generated frl_periph.h: one bus, TX DIO21, RX DIO22, as frl-uart-debug.yaml makes it.
#pragma once
#define FRL_UART_BUS_COUNT 1
#define FRL_UART_BUSES { { 21, 22, CONFIG_FRL_UART2_BUS_0 } }
