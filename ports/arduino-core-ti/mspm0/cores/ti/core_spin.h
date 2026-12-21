/* Busy-wait clock for code that holds interrupts off while it times pins (SoftwareSerial). MSPM0 only.
 * Call core_spin_begin with interrupts masked (PRIMASK set), poll core_spin_cycles at least once per millisecond to read
 * the CPU cycles since begin (F_CPU cycles per second), and call core_spin_end before unmasking so that millis() and
 * micros() do not lose the milliseconds that passed while SysTick could not run. */
#ifndef CORE_SPIN_H
#define CORE_SPIN_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t prev, total, wraps, pending_at_entry; } core_spin_t;
void core_spin_begin(core_spin_t *s);
uint32_t core_spin_cycles(core_spin_t *s);
void core_spin_end(core_spin_t *s);
#ifdef __cplusplus
}
#endif
#endif
