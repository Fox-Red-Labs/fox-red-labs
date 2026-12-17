// Timer support on the TI MSPM0G3507
//
// Copyright (C) 2026  Fox Red Labs
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#include "board/armcm_boot.h" // armcm_enable_irq
#include "board/irq.h" // irq_disable
#include "board/misc.h" // timer_read_time
#include "board/timer_irq.h" // timer_dispatch_many
#include "generic/armcm_timer.h" // udelay
#include "internal.h" // TIMG12
#include "sched.h" // DECL_INIT

// TIMG12 is a 32 bit up counter that runs from BUSCLK (32MHz) with no
// divider and no prescaler.  Compare channel 0 raises the interrupt when
// the counter equals the compare value.
#define CCU0 GPTIMER_CPU_INT_IMASK_CCU0_MASK

/****************************************************************
 * Low level timer code
 ****************************************************************/

// Return the current time (in absolute clock ticks).
uint32_t
timer_read_time(void)
{
    return TIMG12->COUNTERREGS.CTR;
}

static inline void
timer_set(uint32_t next)
{
    TIMG12->COUNTERREGS.CC_01[0] = next;
    // The compare event only fires on equality.  If the counter is
    // already at or past the target, raise the event by hand rather than
    // wait for the counter to wrap.
    if ((int32_t)(TIMG12->COUNTERREGS.CTR - next) >= 0)
        TIMG12->CPU_INT.ISET = CCU0;
}

// Activate timer dispatch as soon as possible
void
timer_kick(void)
{
    timer_set(timer_read_time() + 50);
}

// Implement simple early-boot delay mechanism
void
udelay(uint32_t usecs)
{
    uint32_t end = timer_read_time() + timer_from_us(usecs);
    while (timer_is_before(timer_read_time(), end))
        ;
}

/****************************************************************
 * Setup and irqs
 ****************************************************************/

// Hardware timer IRQ handler - dispatch software timers
void __visible __aligned(16)
TIMG12_IRQHandler(void)
{
    irq_disable();
    TIMG12->CPU_INT.ICLR = CCU0;
    uint32_t next = timer_dispatch_many();
    timer_set(next);
    irq_enable();
}

void
timer_init(void)
{
    irq_disable();
    mspm0_power_up(&TIMG12->GPRCM.PWREN, &TIMG12->GPRCM.RSTCTL);
    TIMG12->CLKSEL = GPTIMER_CLKSEL_BUSCLK_SEL_ENABLE;
    TIMG12->CLKDIV = 0;
    TIMG12->COMMONREGS.CCLKCTL = 1;
    TIMG12->CPU_INT.IMASK = 0;
    TIMG12->CPU_INT.ICLR = 0xffffffffU;
    TIMG12->COUNTERREGS.LOAD = 0xffffffffU;
    TIMG12->COUNTERREGS.CCCTL_01[0] = GPTIMER_CCCTL_01_COC_COMPARE;
    TIMG12->COUNTERREGS.CTR = 0;
    TIMG12->COUNTERREGS.CTRCTL = (GPTIMER_CTRCTL_CM_UP
                                  | GPTIMER_CTRCTL_REPEAT_REPEAT_1
                                  | GPTIMER_CTRCTL_CVAE_ZEROVAL
                                  | GPTIMER_CTRCTL_EN_ENABLED);
    armcm_enable_irq(TIMG12_IRQHandler, TIMG12_INT_IRQn, 2);
    TIMG12->CPU_INT.IMASK = CCU0;
    timer_kick();
    irq_enable();
}
DECL_INIT(timer_init);
