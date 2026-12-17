// Copyright 2026 Fox Red Labs
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The MSPM0 port supports the periodic system tick (SysTick) only.
#define CH_CFG_ST_TIMEDELTA 0
#define CH_CFG_ST_FREQUENCY 10000
#define CH_CFG_OPTIMIZE_SPEED FALSE
#define CH_CFG_USE_CONDVARS_TIMEOUT FALSE

#include_next <chconf.h>
