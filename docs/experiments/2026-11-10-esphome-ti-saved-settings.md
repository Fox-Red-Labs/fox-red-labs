<!-- experiment
id: E322
board: LP-EM-CC2755P10
date: 2026-11-10
status: works
reached: verified
line: ESPHome's saved settings (`preferences:`, `restore_mode`, `globals: restore_value`) are now kept in a flash region through TI's NVS driver on the cc27xx and cc23xx platforms. A counter kept over three software resets on both the LP-EM-CC2755P10 and the LP-EM-CC2340R5 (1, 2, 3, 4). The region takes 8 kB of the application flash, from the flash layout.
stop: none
-->
# Can ESPHome's saved settings survive a reset on the TI platforms?

**Short answer.** Yes, in ESPHome on the LP-EM-CC2755P10 and the LP-EM-CC2340R5. Before, the platform stubbed ESPHome's preferences, so a `restore_mode: RESTORE_DEFAULT_OFF` switch or a `globals` value with `restore_value: yes` started from its default every boot. Now the settings are written to an 8 kB region just below the NVRAM area of ZBOSS (the Zigbee stack): 0xE4000 on the CC2755P10 and 0x7D000 on the CC2340R5, through TI's NVS driver. A `globals` counter incremented at every boot read 1, 2, 3 and 4 over three software resets on both boards (the counts are in the results rows `persist_survives_reset` in `data/results/cc2755p10.csv` and `data/results/cc2340r5.csv`; the console output and the test YAML were not saved: observed 2026-11-10, not saved).

Terms: [vocab](../vocab.md). NVS is TI's non-volatile storage driver. A software reset is `App.safe_reboot()`. ZBOSS is the Zigbee stack TI's SDK ships; its NVRAM area is the flash it keeps the Zigbee network state in (it starts at 0xE6000 on the CC2755P10, from `ti_build.py`).

**Question.** Can an ESPHome device on these chips keep a value across a reset?

**What was expected.** ESPHome's preferences need a backend that stores keyed byte strings. TI's NVS driver erases by sector and writes in aligned blocks, so a small log-structured store with two halves (so a power cut during a rewrite never loses the data) should do. The region must come out of the application flash, so the linker file's flash length has to shrink by the same amount (`periph.py` defines `NVS_BYTES` as 0x2000 and `ti_build.py` subtracts it from `FLASH_SIZE`). That 8 kB and the linker change come from the flash layout, not from a size comparison of two builds.

**What was tried.** A new shim (`preferences_f3.cpp`, in `components/cc27xx/shim/`; the cc23xx platform shares the cc27xx folder and has no file of its own, ESPHome's class names, an append log with a checksum per record and a compaction into the other half when full), a SysConfig NVS instance at 0xE4000 (CC2755P10) and 0x7D000 (CC2340R5), and the linker file patched in the build copy. The test YAML counted boots in a persisted global and restarted the board; it was not saved (observed 2026-11-10, not saved).

**How far it got.** Verified on both boards.

| Step | Result | Cause tag | What fixed it |
|---|---|---|---|
| Compile | `redefinition of 'ZephyrPreferences'` (observed 2026-11-10, not saved) | | The shim headers were included twice by two paths; include them from the build folder. [FAQ entry](../../cc2755p10/FAQ.md#i-get-redefinition-of-zephyrpreferences-when-compiling-esphome-for-a-ti-board-why) |
| CC2755P10 | `boot_count` 1, 2, 3, 4 (the counter values are in the results row; the boot log is not saved) | none, passed | none, passed |
| CC2340R5 | `boot_count` 1, 2, 3, 4 (the counter values are in the results row; the boot log is not saved) | none, passed | none, passed |

If a setting resets after a reset, or you wonder what an upload does to saved settings, see the FAQ entries [my setting resets to default after a reset](../../cc2755p10/FAQ.md#my-esphome-setting-resets-to-its-default-after-a-reset-what-is-missing) and [does `esphome upload` erase saved settings](../../cc2755p10/FAQ.md#does-esphome-upload-erase-the-saved-settings-and-the-zigbee-network-state) (the same entries are in `cc2340r5/FAQ.md`).

**What this does not establish.** Only software resets. No power cut during a write, no wear test, and the compaction path (a full half) was not exercised. `esphome upload` flashes with DSLite's `-e` (erase) option (`ti_build.py`), so a new image is expected to start with empty settings; what it does to the Zigbee network state, and whether the erase covers the settings region, was not tested.

**Ask.** None.

**Verdict.** Good. The shim is 285 lines in `preferences_f3.cpp` plus 81 in the two preference headers (366, counted with `wc -l`), and the region is 8 kB of the application flash.
