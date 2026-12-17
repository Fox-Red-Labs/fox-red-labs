// GPIO functions on the TI MSPM0G3507
//
// Copyright (C) 2026  Fox Red Labs
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#include "board/irq.h" // irq_save
#include "command.h" // DECL_ENUMERATION_RANGE
#include "compiler.h" // ARRAY_SIZE
#include "gpio.h" // gpio_out_setup
#include "internal.h" // GPIO
#include "sched.h" // sched_shutdown

DECL_ENUMERATION_RANGE("pin", "PA0", GPIO('A', 0), 32);
DECL_ENUMERATION_RANGE("pin", "PB0", GPIO('B', 0), 28);

// IOMUX PINCM register number (1 based) of each pad, 0 for no such pad
static const uint8_t pincm_a[32] = {
     1,  2,  7,  8,  9, 10, 11, 14, 19, 20, 21, 22, 34, 35, 36, 37,
    38, 39, 40, 41, 42, 46, 47, 53, 54, 55, 59, 60,  3,  4,  5,  6
};
static const uint8_t pincm_b[32] = {
    12, 13, 15, 16, 17, 18, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
    33, 43, 44, 45, 48, 49, 50, 51, 52, 56, 57, 58,  0,  0,  0,  0
};

static uint8_t
pin_to_pincm(uint32_t pin)
{
    uint32_t port = GPIO2PORT(pin);
    if (port > 1)
        return 0;
    return port ? pincm_b[pin & 31] : pincm_a[pin & 31];
}

static void
ports_power_up(void)
{
    static uint8_t done;
    if (done)
        return;
    mspm0_power_up(&GPIOA->GPRCM.PWREN, &GPIOA->GPRCM.RSTCTL);
    mspm0_power_up(&GPIOB->GPRCM.PWREN, &GPIOB->GPRCM.RSTCTL);
    done = 1;
}

// Verify that a gpio is a valid pin and return its hardware register
GPIO_Regs *
gpio_pin_to_regs(uint32_t pin)
{
    if (!pin_to_pincm(pin))
        shutdown("Not a valid pin");
    ports_power_up();
    return GPIO2PORT(pin) ? GPIOB : GPIOA;
}

// Connect a pad to a peripheral function (or to GPIO with pf=1)
void
gpio_peripheral(uint32_t pin, uint32_t pf, int input)
{
    uint32_t ctl = pf | MSPM0_PINCM_PC;
    if (input)
        ctl |= MSPM0_PINCM_INENA;
    if (input > 0)
        ctl |= MSPM0_PINCM_PIPU;
    else if (input < -1)
        ctl |= MSPM0_PINCM_PIPD;
    IOMUX->SECCFG.PINCM[pin_to_pincm(pin) - 1] = ctl;
}

static uint32_t
regs_to_pin(GPIO_Regs *regs, uint32_t bit)
{
    return (regs == GPIOB ? 32 : 0) + __builtin_ctz(bit);
}

struct gpio_out
gpio_out_setup(uint32_t pin, uint32_t val)
{
    GPIO_Regs *regs = gpio_pin_to_regs(pin);
    struct gpio_out g = { .regs=regs, .bit=GPIO2BIT(pin) };
    gpio_out_reset(g, val);
    return g;
}

void
gpio_out_reset(struct gpio_out g, uint32_t val)
{
    GPIO_Regs *regs = g.regs;
    uint32_t pin = regs_to_pin(regs, g.bit);
    irqstatus_t flag = irq_save();
    if (val)
        regs->DOUTSET31_0 = g.bit;
    else
        regs->DOUTCLR31_0 = g.bit;
    regs->DOESET31_0 = g.bit;
    // output pad, input buffer on so the level can be read back
    gpio_peripheral(pin, MSPM0_PINCM_PF_GPIO, -1);
    irq_restore(flag);
}

void
gpio_out_toggle_noirq(struct gpio_out g)
{
    GPIO_Regs *regs = g.regs;
    regs->DOUTTGL31_0 = g.bit;
}

void
gpio_out_toggle(struct gpio_out g)
{
    gpio_out_toggle_noirq(g);
}

void
gpio_out_write(struct gpio_out g, uint32_t val)
{
    GPIO_Regs *regs = g.regs;
    if (val)
        regs->DOUTSET31_0 = g.bit;
    else
        regs->DOUTCLR31_0 = g.bit;
}

struct gpio_in
gpio_in_setup(uint32_t pin, int32_t pull_up)
{
    GPIO_Regs *regs = gpio_pin_to_regs(pin);
    struct gpio_in g = { .regs=regs, .bit=GPIO2BIT(pin) };
    gpio_in_reset(g, pull_up);
    return g;
}

void
gpio_in_reset(struct gpio_in g, int32_t pull_up)
{
    GPIO_Regs *regs = g.regs;
    uint32_t pin = regs_to_pin(regs, g.bit);
    irqstatus_t flag = irq_save();
    regs->DOECLR31_0 = g.bit;
    gpio_peripheral(pin, MSPM0_PINCM_PF_GPIO,
                    pull_up > 0 ? 1 : (pull_up < 0 ? -2 : -1));
    irq_restore(flag);
}

uint8_t
gpio_in_read(struct gpio_in g)
{
    GPIO_Regs *regs = g.regs;
    return !!(regs->DIN31_0 & g.bit);
}
