/* The same console and EasyLogger configuration on the Mac: output to stdout, the lock blocks SIGALRM, the 1 ms "interrupt" is SIGALRM from setitimer.
 * Used as the reference the board's output is compared with. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <sys/time.h>
#include "elog.h"
#include "../app/plat.h"

extern void console_main(void);
const char plat_name[] = "mac";
const uint32_t plat_cycle_mask = 0xFFFFFFFFu;
static volatile uint32_t g_ms;
static void (*volatile tick_fn)(void);
static uint32_t lock_depth, lock_t0, lock_max, bytes_out;
static sigset_t alrm, oldset;
static struct timespec t_start;

static uint32_t now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000000000ull + t.tv_nsec); }
static void on_alrm(int s) { (void)s; g_ms++; void (*f)(void) = tick_fn; if (f) f(); }

ElogErrCode elog_port_init(void) { return ELOG_NO_ERR; }
void elog_port_deinit(void) {}
void elog_port_output(const char *log, size_t size)
{
    bytes_out += size;
    while (size) { ssize_t w = write(1, log, size); if (w < 0) { if (errno == EINTR) continue; return; } log += w; size -= (size_t)w; }
}
void elog_port_output_lock(void)
{
    if (lock_depth++ == 0) { sigprocmask(SIG_BLOCK, &alrm, &oldset); lock_t0 = now_ns(); }
}
void elog_port_output_unlock(void)
{
    if (--lock_depth == 0) { uint32_t d = now_ns() - lock_t0; if (d > lock_max) lock_max = d; sigprocmask(SIG_SETMASK, &oldset, NULL); }
}
const char *elog_port_get_time(void)
{
    static char t[9]; uint32_t v = g_ms;
    for (int i = 7; i >= 0; i--) { t[i] = (char)('0' + v % 10); v /= 10; }
    return t;
}
const char *elog_port_get_p_info(void) { return ""; }
const char *elog_port_get_t_info(void) { return ""; }
void elog_async_output_notice(void) {}

void plat_init(void) {}
uint32_t plat_ms(void) { return g_ms; }
uint32_t plat_cycles(void) { return now_ns(); }
void plat_tick_hook(void (*fn)(void)) { tick_fn = fn; }
int plat_getc(void)
{
    unsigned char c;
    for (;;) { ssize_t r = read(0, &c, 1); if (r == 1) return c; if (r == 0) return -1; if (errno != EINTR) return -1; }
}
uint32_t plat_lock_max(void) { return lock_max; }
void plat_lock_max_reset(void) { lock_max = 0; }
uint32_t plat_bytes_out(void) { return bytes_out; }
uint32_t plat_stack_peak(uint32_t *total) { *total = 0; return 0; }
void plat_stack_reset(void) {}
void plat_reply(const char *s, size_t n) { elog_port_output_lock(); elog_port_output(s, n); elog_port_output_unlock(); }

int main(void)
{
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_handler = on_alrm; sigemptyset(&sa.sa_mask); sa.sa_flags = SA_RESTART;
    sigaction(SIGALRM, &sa, NULL);
    sigemptyset(&alrm); sigaddset(&alrm, SIGALRM);
    struct itimerval it = { { 0, 1000 }, { 0, 1000 } };
    setitimer(ITIMER_REAL, &it, NULL);
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    console_main();
    return 0;
}
