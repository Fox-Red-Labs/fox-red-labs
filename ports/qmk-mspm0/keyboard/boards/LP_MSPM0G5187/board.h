// Copyright 2026 Fox Red Labs
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#define BOARD_NAME "TI LP-MSPM0G5187 LaunchPad"

// The green LED is PA24, active high; the user switch S2 is PA7 (to ground, internal pull-up).
#define LINE_LED_GREEN PAL_LINE(IOPORT1, 24U)

#ifdef __cplusplus
extern "C" {
#endif
void boardInit(void);
void frl_dbg_puts(const char *s);
#ifdef __cplusplus
}
#endif
