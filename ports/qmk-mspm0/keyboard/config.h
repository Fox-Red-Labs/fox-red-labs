// Copyright 2026 Fox Red Labs
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once


// The keyboard interface announces a vendor usage page, so the Mac that runs the test does not type into its own windows
// and hidapi can read the 8-byte boot-keyboard-layout reports.
#define KEYBOARD_VENDOR_USAGE_PAGE 0xFF00

// Debounce 5 ms is the QMK default; scan the two direct pins as fast as the loop runs.
#define DEBOUNCE 5

#define FRL_TEST_STRING "FOXRED-G5187-QMK-TEST"

// Wear-leveling EEPROM in the data flash (wear_leveling_mspm0.c): 512 bytes visible, 2 kB of flash behind it, 64-bit writes.
#ifdef FRL_EEPROM_WL
#define WEAR_LEVELING_LOGICAL_SIZE 512
#define WEAR_LEVELING_BACKING_SIZE 2048
#define BACKING_STORE_WRITE_SIZE 8
#endif
