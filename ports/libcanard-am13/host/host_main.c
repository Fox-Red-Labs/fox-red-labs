/* Mac reference run of board/test_core.c with the stock libcanard source. The frame link is software: one frame held in a variable. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "canard.h"
#include "test_core.h"

void test_puts(const char* s);
static uint32_t f_id; static unsigned char f_d[64]; static unsigned f_len; static int f_fd; static int have;
static unsigned long sent, rcvd;

void plat_putc(int c) { putchar(c); }
int link_tx(uint32_t id, const unsigned char* d, unsigned len, int fd) {
    if (sent != rcvd) return 0;
    f_id = id; f_len = len; f_fd = fd; memcpy(f_d, d, len); have = 1; sent++;
    return 1;
}
int link_rx(uint32_t* id, unsigned char* d, unsigned* len, unsigned* dlc, int* fdf, int* brs) {
    if (!have) return 0;
    *id = f_id; *len = f_len; memcpy(d, f_d, f_len); *fdf = f_fd; *brs = f_fd;
    *dlc = canard_len_to_dlc[f_len];
    have = 0; rcvd++;
    return 1;
}
void link_wait(void) {}
unsigned long link_sent(void) { return sent; }
unsigned long link_rcvd(void) { return rcvd; }
unsigned long link_lost(void) { return 0; }
void app_assert_fail(int line) { printf("ASSERT canard.c line %d\n", line); exit(2); }

/* The Mac has no cycle counter the checks could use; this one only makes the timing loop (100 transfers of 300 octets) run here too, so that the frame counts printed match the board's. Its TIME line is not compared. */
static unsigned long fakeClock; static unsigned long fake_cycles(void) { return (fakeClock += 1000UL) & 0x00FFFFFFUL; }
static void info(void) {
    printf("INFO mac sizeof(char)=%u sizeof(void*)=%u sizeof(canard_t)=%u sizeof(canard_subscription_t)=%u\n",
           (unsigned)sizeof(char), (unsigned)sizeof(void*), (unsigned)sizeof(canard_t), (unsigned)sizeof(canard_subscription_t));
}
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    plat_info = info;
    plat_cycles = fake_cycles;
    int failed = test_main();
    return failed ? 1 : 0;
}
