<!-- experiment
id: E335
board: LP-EM-CC2340R5
date: 2026-11-13
status: works
reached: verified
line: Zephyr's peripheral_hr behavior (heart rate and battery notified once a second) runs on the LP-EM-CC2340R5 through two gatt_gen service files and 80 lines of C; a Mac gets 8 of 8 checks, with the first advertisement seen 0.72 s after the scan starts.
stop: none
-->
# Can a popular NCS-style BLE sensor app move to a TI CC2340R5 through gatt_gen?

**Short answer.** Yes. Zephyr's `peripheral_hr` sample (Apache-2.0, also in Nordic's nRF Connect SDK) was read as the spec and re-expressed on TI's BLE stack: two JSON service files, 80 lines of glue and the SysConfig patch the Nordic UART port already uses. A Mac found "FRL HR", listed the services and 8 of 8 checks passed.

Terms: [vocab](../vocab.md). Table and other routes: [the Nordic page](../porting/nordic.md). 1 kB = 1,024 bytes.

**Question.** Does an NCS-style BLE peripheral app move to TI's stack by describing its services and writing the glue, with no Zephyr build?

**Vendor position.** TI ships `basic_ble` and a heart-rate-free set of examples for the CC2340R5; the F3 SDK has no Zephyr-style GATT macros. TI's Zephyr fork can run the sample unchanged (E3 ran its peripheral sample on air); that route needs a Zephyr workspace and was not used.

**What was tried.** F3 SDK 9.21.00.36 LTS, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, LP-EM-CC2340R5 on an XDS110 probe, backed up first. `ports/nordic-hr/`: `services/*.json` through `tools/gatt_gen` (target ti-f3), `app/app_hr.c`, `basic_ble.patch` (made from the Nordic port's patch), `build.sh`. Check: `host/hr_test.py` with bleak.

**How far it got.** Verified.

| Step | Result | Cause tag | What fixed it |
|---|---|---|---|
| Build | first try, 190.4 kB flash, 5.2 kB RAM left | | |
| Test script | crashed on its own hex formatting | Our mistake | fixed in the script, rerun |
| Run | 8 of 8: found in 0.72 s, 3 services, location 1, 8 notifications in 8 s, flags 0x06, heart rate +1 each, battery -1 each, median gap 990 ms | | |

Logs: `ports/nordic-hr/logs/hr-test-2.log`.

**The line.** `gatt_gen` takes 128-bit UUIDs only, so the standard 16-bit UUIDs go on the air in the Bluetooth base form (macOS shows them as the standard services). Device Information is TI's, pairing and extended advertising from the sample are not ported.

**Next moves.** A phone check; the same app through TI's Zephyr fork with the unchanged sample; a second Nordic-style app with a write path (a peripheral_uart-style one is Nordic-licensed, so its UUIDs are used as a spec only, as in `ports/nordic-apps`).

**Limits.** One Mac, one run of 8 seconds, no phone, the sample's own file not built. The board still runs this image; restoring the original program comes next.

**Ask.** Restore the board's original program from its backup.

**Effort.** About 40 minutes of agent time.

**Verdict.** Good. Two small files and one 80-line file carry the app; the generator did the GATT code.
