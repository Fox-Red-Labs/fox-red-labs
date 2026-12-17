/* SPDX-License-Identifier: BSD-3-Clause
 *
 * The benchmark layer on a Mac or Linux machine: bytes on stdin and stdout (host/run_runner.py puts a pseudo-terminal
 * there, so the runner sees a serial port), microseconds from the monotonic clock. This proves the protocol and the model
 * code with no board. Its timings are the host's and mean nothing for a microcontroller.
 */
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "mlp_port.h"

static struct timespec t0;

void mlp_port_init(void) { clock_gettime(CLOCK_MONOTONIC, &t0); }

int mlp_port_getchar(void)
{
    unsigned char c;
    for (;;) {
        ssize_t n = read(0, &c, 1);
        if (n == 1) return c;
        if (n == 0) exit(0);          /* the other end closed */
        usleep(1000);                 /* a pseudo-terminal with no reader yet returns an error; wait */
    }
}

void mlp_port_putchar(char c)
{
    while (write(1, &c, 1) != 1) usleep(1000);
}

unsigned long mlp_port_micros(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned long)((t.tv_sec - t0.tv_sec) * 1000000L + (t.tv_nsec - t0.tv_nsec) / 1000L);
}

int main(void)
{
    mlp_main();
    return 0;
}
