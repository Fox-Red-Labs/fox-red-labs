/* nanopb self-check image for the LAUNCHXL-F2800137 (C28x, 16-bit char). Runs board/test_core.c at power-up, prints one line per check
 * on SCI-A (the probe's serial port, 115200 8N1), then repeats an IDLE line once a second. */
#include <limits.h>
#include <stdint.h>
#include "pb.h"
#include "stress.pb.h"
#include "hw.h"
#include "test_core.h"

unsigned long (*plat_cycles)(void) = hw_cycles;
void plat_putc(int c) { if (c == '\n') hw_putc('\r'); hw_putc(c); }

static void puts_(const char *s) { while (*s) plat_putc(*s++); }
static void putu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10u)); v /= 10u; } while (v); while (n) plat_putc(b[--n]); }

int main(void)
{
    unsigned long n = 0, t;
    hw_init();
    puts_("\nnanopb 0.4.9.3 on LAUNCHXL-F2800137\n");
    puts_("READY CHAR_BIT="); putu(CHAR_BIT);
    puts_(" sizeof(pb_byte_t)="); putu(sizeof(pb_byte_t));
    puts_(" sizeof(int)="); putu(sizeof(int));
    puts_(" sizeof(uint32_t)="); putu(sizeof(uint32_t));
    puts_(" sizeof(uint64_t)="); putu(sizeof(uint64_t));
    puts_(" sizeof(double)="); putu(sizeof(double));
    puts_(" sizeof(pb_size_t)="); putu(sizeof(pb_size_t));
    puts_(" sizeof(frl_Big)="); putu(sizeof(frl_Big));
#ifdef UINT8_MAX
    puts_(" UINT8_MAX=defined");
#else
    puts_(" UINT8_MAX=undefined");
#endif
#ifdef PB_LITTLE_ENDIAN_8BIT
    puts_(" PB_LITTLE_ENDIAN_8BIT=defined\n");
#else
    puts_(" PB_LITTLE_ENDIAN_8BIT=undefined\n");
#endif
    test_main();
    t = hw_cycles();
    for (;;) {
        if (hw_cycles() - t >= 120000000UL) { t += 120000000UL; n++; hw_led((int)(n & 1)); puts_("IDLE "); putu(n); plat_putc('\n'); }
    }
}
