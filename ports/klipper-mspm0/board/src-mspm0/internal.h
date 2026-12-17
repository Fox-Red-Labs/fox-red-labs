// Copyright (C) 2026  Fox Red Labs
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#ifndef __MSPM0_INTERNAL_H
#define __MSPM0_INTERNAL_H
// Local definitions for MSPM0 code

#include <stdint.h> // uint32_t
#include <ti/devices/msp/m0p/mspm0g350x.h>

// Pins are numbered 32 per port: PA0 is 0, PB0 is 32
#define GPIO(PORT, NUM) (((PORT)-'A') * 32 + (NUM))
#define GPIO2PORT(PIN) ((PIN) / 32)
#define GPIO2BIT(PIN) (1UL << ((PIN) % 32))

// Power enable and reset keys of the peripheral power registers
#define MSPM0_PWREN_ENABLE (0x26000000U | 0x1U)
#define MSPM0_RSTCTL_RESET (0xB1000000U | 0x3U)

// IOMUX pin control word bits
#define MSPM0_PINCM_PF_GPIO 0x00000001U
#define MSPM0_PINCM_PC      0x00000080U
#define MSPM0_PINCM_PIPD    0x00010000U
#define MSPM0_PINCM_PIPU    0x00020000U
#define MSPM0_PINCM_INENA   0x00040000U

// gpio.c
GPIO_Regs *gpio_pin_to_regs(uint32_t pin);
void gpio_peripheral(uint32_t pin, uint32_t pf, int input);

// main.c
void mspm0_power_up(volatile uint32_t *pwren, volatile uint32_t *rstctl);

#endif // internal.h
