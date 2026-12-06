/* Mac host runner: run one JavaScript file with the same engine sources, feature profile, heap size and glue as the board. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "engine.h"
void js_putc(int c) { putchar(c); }
static uint64_t ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
uint32_t js_cycles(void) { return (uint32_t)(ns() * 160 / 1000); }   /* what a 160 MHz counter would read */
uint32_t js_millis(void) { return (uint32_t)(ns() / 1000000); }
uint32_t js_cpu_hz(void) { return 160000000u; }
void js_run_state(int running) { (void)running; }
int js_break_requested(void) { return 0; }
void js_reset(void) { exit(0); }
void js_fatal_hook(int code) { fflush(stdout); exit(100 + code); }
int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: jshost file.js\n"); return 2; }
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1); if (fread(b, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
    js_engine_init();
    int r = js_run(b, (size_t)n, 0);
    fflush(stdout);
    return r;
}
