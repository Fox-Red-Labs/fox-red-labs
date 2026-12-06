/****************************************************************************
 * arch/arm/src/am243x/am243x_timer.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/arch.h>
#include <nuttx/clock.h>
#include <nuttx/sched.h>
#include <arch/irq.h>

#include <stdint.h>

#include "arm_internal.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* The tick is DMTimer 9 (a 1 ms timer block, 32-bit, auto-reload) clocked
 * by HFOSC0 (25 MHz).  Offsets are those of the AM243x DMTimer.
 */

#define AM243X_TIMER_BASE        0x02490000u
#define AM243X_TIMER_CLKSEL      0x430081d4u   /* CTRLMMR TIMER9_CLKSEL */
#define AM243X_TIMER_IRQ         CSLR_R5FSS0_CORE0_INTR_TIMER9_INTR_PEND_0
#define AM243X_TIMER_CLOCK_HZ    25000000u

#define TIMER_IRQSTATUS         (AM243X_TIMER_BASE + 0x28)
#define TIMER_IRQENABLE_SET     (AM243X_TIMER_BASE + 0x2c)
#define TIMER_IRQENABLE_CLR     (AM243X_TIMER_BASE + 0x30)
#define TIMER_TCLR              (AM243X_TIMER_BASE + 0x38)
#define TIMER_TCRR              (AM243X_TIMER_BASE + 0x3c)
#define TIMER_TLDR              (AM243X_TIMER_BASE + 0x40)
#define TIMER_OVF_INT           (1u << 1)
#define TIMER_TCLR_ST           (1u << 0)
#define TIMER_TCLR_AR           (1u << 1)

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static int am243x_timer_isr(int irq, void *context, void *arg)
{
  putreg32(TIMER_OVF_INT, TIMER_IRQSTATUS);
  nxsched_process_timer();
  return OK;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: up_timer_initialize
 *
 * Description:
 *   Start the periodic system tick: the timer counts up from the reload
 *   value to overflow once every CONFIG_USEC_PER_TICK microseconds.
 *
 ****************************************************************************/

void up_timer_initialize(void)
{
  uint32_t cycles = (uint32_t)(((uint64_t)AM243X_TIMER_CLOCK_HZ *
                                CONFIG_USEC_PER_TICK) / 1000000u);
  uint32_t load = 0u - cycles;

  up_disable_irq(AM243X_TIMER_IRQ);
  irq_attach(AM243X_TIMER_IRQ, am243x_timer_isr, NULL);

  putreg32(0, AM243X_TIMER_CLKSEL);          /* HFOSC0, 25 MHz */
  putreg32(0, TIMER_TCLR);                   /* stop */
  putreg32(TIMER_OVF_INT, TIMER_IRQSTATUS);
  putreg32(load, TIMER_TLDR);
  putreg32(load, TIMER_TCRR);
  putreg32(TIMER_OVF_INT, TIMER_IRQENABLE_SET);
  putreg32(TIMER_TCLR_AR | TIMER_TCLR_ST, TIMER_TCLR);

  up_enable_irq(AM243X_TIMER_IRQ);
}
