/* What the test console needs from a platform. board/main.c implements it for the LP-MSPM0L1306, host/mac_port.c for the Mac. */
#ifndef PLAT_H
#define PLAT_H
#include <stdint.h>
#include <stddef.h>
void     plat_init(void);
uint32_t plat_ms(void);                      /* millisecond tick count, from the timer interrupt (board) or the monotonic clock (Mac) */
uint32_t plat_cycles(void);                  /* free-running counter, CPU cycles on the board, nanoseconds on the Mac; 24 bits wide on the board */
extern const uint32_t plat_cycle_mask;       /* (now - then) & plat_cycle_mask is the elapsed count */
int      plat_getc(void);                    /* blocking read of one console byte, -1 at end of input */
void     plat_tick_hook(void (*fn)(void));   /* fn runs in the 1 ms timer interrupt (SIGALRM on the Mac) while set; NULL clears */
uint32_t plat_lock_max(void);                /* longest time the output lock kept interrupts masked, in plat_cycles() units */
void     plat_lock_max_reset(void);
uint32_t plat_bytes_out(void);               /* bytes handed to the output so far */
uint32_t plat_stack_peak(uint32_t *total);   /* stack high-water mark in bytes (board); 0 on the Mac */
void     plat_stack_reset(void);             /* repaint the unused part of the stack so the next plat_stack_peak() covers only what runs after this call */
void     plat_reply(const char *s, size_t n);/* write console text straight to the output under the lock, not through EasyLogger */
extern const char plat_name[];
#endif
