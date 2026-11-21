# Zephyr's peripheral_hr sample on the LP-EM-CC2340R5

Short answer: the heart-rate sensor from Zephyr's `peripheral_hr` sample (the NCS-style BLE sensor: heart rate counting 90 to 159 and battery counting down, both notified once a second) runs on the LP-EM-CC2340R5 through TI's own BLE stack. The two services come from two JSON files through `tools/gatt_gen`, the behavior from 80 lines of C. A Mac finds "FRL HR", lists the services and gets 8 of 8 checks right. The table and the other routes: [docs/porting/nordic.md](../../docs/porting/nordic.md).

Terms: [vocab](../../docs/vocab.md). GATT is the Bluetooth service layer. Checked 2026-11-13: SimpleLink Low Power F3 SDK 9.21.00.36 LTS, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, bleak (Python) on an Intel Mac, one LP-EM-CC2340R5, backed up before the flash.

| Part | Fact |
|---|---|
| Source read as the spec | `third-party/zephyr-peripheral-hr/main.c` (Zephyr commit `f8da8ea`, Apache-2.0): advertises Heart Rate, Battery and Device Information, notifies `hrs` and `bas` once a second |
| What was written | `services/heart_rate.json`, `services/battery.json` (UUIDs in the Bluetooth base 128-bit form, because `gatt_gen` takes 128-bit UUIDs only), `app/app_hr.c` (80 lines, replaces the sample's `main` loop), `basic_ble.patch` (name and advertisement), `build.sh` |
| Lines changed beyond the generator | `app_hr.c` 80 lines new, the patch the same size as `ports/nordic-apps/basic_ble.patch`; none of Zephyr's file is compiled |
| Build | `./build.sh` first try; 190.4 kB of flash (0x2e7bf), 5.2 kB of RAM left of 36 kB |
| Result | `host/hr_test.py`: 8 of 8 (advertises as FRL HR in 0.72 s, 3 services, body sensor location 1, 8 notifications in 8 s with flags 0x06, heart rate 113 to 120 rising by 1, battery 77 to 70 falling by 1, median gap 990 ms) in `logs/hr-test-2.log` |
| Not done | a phone; Device Information is TI's example service, not Zephyr's; the Zephyr sample itself was not built; extended advertising and pairing as in the sample's optional paths |

Run it: `./build.sh`, flash `out/frl_hr_cc2340r5.hex` (`python3 tools/frl/frl.py flash --board cc2340r5 --image cc2340r5/freertos/ticlang/basic_ble.out --probe <serial>` after `frl backup`), then `python3 host/hr_test.py 8` with bleak installed.

If the scan finds nothing: the board runs a different image. If SysConfig refuses the advertisement, the power-level field and the 16-bit UUID list must be off (the patch does it).
