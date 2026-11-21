// F2800137 side of the shared test: results go to LOG (harness.c from c2000-launchpad/bench/driver-tests) and are read back by the debugger.
#include "driverlib.h"
#include "device.h"
#include "harness.h"
void foc_core_test(void);
volatile uint32_t done_marker = 0;
void bench_done(void) { done_marker++; asm(" NOP"); }
void main(void)
{
    Device_init();
    foc_core_test();
    sput("END\n");
    bench_done();
    for (;;) { }
}
