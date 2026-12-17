/* SPDX-License-Identifier: BSD-3-Clause
 *
 * The four things a board gives the benchmark layer (th_tflm.cc). Nothing else in this folder is board-specific.
 * A board file implements these and calls mlp_main() from main(); see boards/host/port_posix.c for the smallest one.
 */
#ifndef MLP_PORT_H_
#define MLP_PORT_H_
#ifdef __cplusplus
extern "C" {
#endif

/* Clock, the console UART (8N1, the baud the runner's device file names) and a free-running microsecond counter. */
void mlp_port_init(void);
/* One received byte; blocks until one arrives. */
int mlp_port_getchar(void);
/* One byte out; blocks until it is queued. */
void mlp_port_putchar(char c);
/* Microseconds since mlp_port_init(); may wrap at 2^32 (71 minutes). The runner subtracts two readings per window. */
unsigned long mlp_port_micros(void);

/* The benchmark's main loop: start-up messages, then one command per '%'. Never returns. */
void mlp_main(void);

#ifdef __cplusplus
}
#endif
#endif
