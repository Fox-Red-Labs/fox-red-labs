# Zephyr's peripheral_hr sample on the LP-EM-CC2340R5

Yes, in one recorded run. The behavior of Zephyr's `peripheral_hr` sample (heart rate counting 90 to 159 and battery counting down, both notified once a second) runs on the LP-EM-CC2340R5 through TI's own BLE stack. The sample is Zephyr's, Apache-2.0 (`third-party/zephyr-peripheral-hr/LICENSE`), at commit `f8da8ea`. The two services come from two JSON files through `tools/gatt_gen`, the behavior from 87 lines of C (with comments). A Mac finds "FRL HR", lists the services and passes 8 of 8 checks in that run (`logs/hr-test-2.log`; run 1 was an earlier attempt, not kept). The table and the other routes: [docs/porting/nordic.md](../../docs/porting/nordic.md).

Terms: [vocab](../../docs/vocab.md). GATT is the Bluetooth service layer. Run 2026-11-13: SimpleLink Low Power F3 SDK 9.21.00.36 LTS, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, bleak (Python) on an Intel Mac, one LP-EM-CC2340R5, backed up before the flash.

| Part | Fact |
|---|---|
| Source read as the spec | `third-party/zephyr-peripheral-hr/main.c` (Zephyr commit `f8da8ea`, Apache-2.0): advertises Heart Rate, Battery and Device Information, notifies `hrs` and `bas` once a second |
| What was written | `services/heart_rate.json`, `services/battery.json` (UUIDs in the Bluetooth base 128-bit form, because `gatt_gen` takes 128-bit UUIDs only; a limit of our generator, not of the stack), `app/app_hr.c` (87 lines with comments, replaces the sample's `main` loop), `basic_ble.patch` (name and advertisement), `build.sh` |
| Lines changed beyond the generator | `app_hr.c` 87 lines new, `basic_ble.patch` 81 lines, the same length as the one in `ports/nordic-apps` (the two files differ); none of Zephyr's file is compiled |
| Build | `./build.sh` first try; 185.9 kB of flash (0x2e7bf bytes), 5.2 kB of RAM left of 36 kB, read from the linker map at the run; the map was not kept, so these two numbers have no saved log. The 4.0 kB in `docs/porting/nordic.md` is the Nordic UART port, which has larger buffers |
| Result | `host/hr_test.py`: 8 of 8 (advertises as FRL HR in 0.72 s, 3 services, body sensor location 1, 8 notifications in 8 s with flags 0x06, heart rate 113 to 120 rising by 1, battery 77 to 70 falling by 1, median gap 990 ms) in `logs/hr-test-2.log` |
| Not done | a phone, and only this one run of the 8 checks; Device Information is TI's example service, not Zephyr's; the Zephyr sample itself was not built; extended advertising and pairing as in the sample's optional paths |

Run it: `./build.sh` (finds the F3 SDK 9.21, SysConfig 1.28 and TI Arm Clang 5.1.1.LTS through `tools/frl/toolpath.py`; set `FRL_F3_SDK`, `FRL_SYSCONFIG` and `FRL_TICLANG` if they are elsewhere). Back the board up (`python3 tools/frl/frl.py backup --board cc2340r5`), flash the hex the build prints (`python3 tools/frl/frl.py flash --board cc2340r5 --image ports/nordic-hr/out/frl_hr_cc2340r5.hex --probe <probe serial>`), then run `python3 host/hr_test.py 8` with bleak installed.

## If it does not work

- **The scan does not find "FRL HR".** Cause: setup. The board runs a different image. Flash `out/frl_hr_cc2340r5.hex` again and check the name.
- **SysConfig refuses the advertisement.** Cause: setup. The power-level field and the 16-bit UUID list must be off; `basic_ble.patch` turns them off. The exact error text was not saved.
- **bleak finds nothing on a Mac.** Not seen in the run. If the terminal has no Bluetooth permission macOS may hide devices; this was not tested.
- **A 16-bit UUID such as 0x180D is rejected by `gatt_gen`.** Cause: tool (our generator takes 128-bit UUIDs only). Write it in the Bluetooth base form, as `services/heart_rate.json` does.
