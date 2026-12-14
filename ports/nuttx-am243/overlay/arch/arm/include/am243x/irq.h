/****************************************************************************
 * arch/arm/include/am243x/irq.h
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

/* This file should never be included directly but, rather,
 * only indirectly through nuttx/irq.h
 */

#ifndef __ARCH_ARM_INCLUDE_AM243X_IRQ_H
#define __ARCH_ARM_INCLUDE_AM243X_IRQ_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* Interrupt numbers are the inputs of the R5FSS0 core 0 vectored interrupt
 * manager (VIM).  The numbers come from the AM64x/AM243x Processors Silicon
 * Revision 2.0 Technical Reference Manual (TI literature number SPRUIM2K),
 * section 9.4.1 "Interrupts (Inputs)", Table 9-62, where the lines are named
 * R5FSS0_CORE0_INTR_IN_<n>.  Only those used here are named.
 *
 *   R5FSS0_CORE0_INTR_IN_161  source TIMER9_INTR_PEND_OUT_0
 *   R5FSS0_CORE0_INTR_IN_210  source UART0_USART_IRQ_OUT_0
 */

#define AM243X_IRQ_TIMER9   161
#define AM243X_IRQ_UART0    210

#define NR_IRQS 512

/****************************************************************************
 * Public Types
 ****************************************************************************/

/****************************************************************************
 * Public Data
 ****************************************************************************/

/****************************************************************************
 * Inline Functions
 ****************************************************************************/

/****************************************************************************
 * Public Function Prototypes
 ****************************************************************************/

#endif /* __ARCH_ARM_INCLUDE_AM243X_IRQ_H */
