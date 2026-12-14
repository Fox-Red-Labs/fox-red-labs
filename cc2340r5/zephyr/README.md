# How do I run Zephyr on the TI LP-EM-CC2340R5 from a Mac?

Zephyr 4.4.2's `samples/basic/blinky` runs on the LP-EM-CC2340R5 (chip CC2340R52) and blinks its **green** LED once a second. One script in this folder builds it and flashes it through the board's XDS110 probe; it took 82 seconds on 2026-10-05, from the first command to the program printing on the serial port, with Zephyr already installed (timed by hand, with two checks the script skips; see [What was measured](#what-was-measured)). Upstream Zephyr's own flash command does not work with this probe, so the script uses UniFlash instead ([why](#what-differs-from-the-official-steps)).

Tested once on an Intel Mac, macOS 15.7.9, with UniFlash 9.6.0, CCStudio 21.0.1 and the Arm compiler from Zephyr SDK 0.17.4. Apple Silicon was not tested ([FAQ](../FAQ.md#does-this-work-on-an-apple-silicon-mac-windows-or-linux)). Errors and fixes: [FAQ.md](../FAQ.md). 1 kB = 1,024 bytes.

Words used here: **Zephyr** is an open-source real-time operating system; **blinky** is its LED sample; **west** is its build tool. **UniFlash** is TI's flashing tool, and `dslite.sh` is its command line. The **XDS110** is TI's debug probe, built into the board's USB end. The **CCFG** is the chip's boot settings area at 0x4E020000. More in [docs/vocab.md](../../docs/vocab.md).

## Run it

1. Install Python 3.12, git and ninja (on your PATH), and TI's UniFlash 9.6.0 and CCStudio 21.0.1 into `/Applications/ti` (the script calls both from there). On a Mac: Python 3.12 from python.org, git with `xcode-select --install`, ninja with `pip3 install ninja`. UniFlash and CCStudio downloads are in [mac-setup/README.md](../../mac-setup/README.md). If Zephyr is not there the script installs it; its header estimates about 2 GB of disk and 4 minutes for that, not measured here.
2. Plug in the board and find its probe serial number:

```bash
/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xdsdfu -e
```

3. Build and flash Zephyr blinky. From this folder, run the script with that serial:

```bash
cd cc2340r5/zephyr
```

```bash
PROBE_SERIAL=<probe serial> ./setup-intel-mac.sh
```

It builds blinky, refuses to flash if the probe is missing or more than one board is plugged in (`Found 2 debug probes ... Plug in exactly one board, or set PROBE_SERIAL`), flashes `zephyr_crc32.hex`, and resets the board. `NO_FLASH=1` stops after the build; `ZP` and `TC` choose where Zephyr and the compiler go (default `~/zephyrproject` and `~/zephyr-toolchain`).

4. Check it. The green LED goes one second on, one second off; the board's earlier TI example blinked red, so green also proves the new program runs. The serial port `/dev/cu.usbmodem<probe serial>1` at 115200 prints `LED state: ON` and `LED state: OFF` every second (logs/serial.txt). To read it for 5 seconds, from this folder:

```bash
python3 ../../tools/serial_led_check.py <probe serial> 5
```

It prints each line with its time, then a count such as `5 LED lines in 5 s`; `silent for 5 s` means blinky is not running.

If the script stops with `Flash failed. If the error is -615 (SWD header) ...`, press the probe back onto the board firmly and run it again. SWD is the two-wire debug link between the probe and the chip. **Unknown (suspected: Setup or handling):** a loose probe connection is suspected, not proven ([FAQ](../FAQ.md#why-does-flashing-fail-with-the-target-failed-to-see-a-correctly-formatted-swd-header-error--615)). The steps as they ran, with a screenshot, are in WALKTHROUGH.md.

## What was measured

Timed by hand on 2026-10-05; the steps are rows Z1 to Z4 in STOPWATCH.md.

| Step, 2026-10-05 | Seconds |
|---|--:|
| Read the board file and check the workspace | 16 |
| Build (clean) | 47 |
| Check the image's boot settings before flashing | 12 |
| Flash and start | 7 |
| **First command to serial output** | **82** |

The 16 s and 12 s steps were checks made by hand that the script does not repeat, so a script run is closer to the 47 s build plus the 7 s flash. A whole script run was not timed (the script's header estimates 1.5 minutes). The build's memory report is 9.9 kB of flash (logs/build.txt) and 4 kB of RAM. These are rows in `data/results/cc2340r5.csv` (`time_to_blink`, `blink_build`, `blink_flash`, `blink_flash_bytes`, `blink_ram_bytes`). One run.

## What differs from the official steps

| # | Official way | What blocked it | What the script does |
|---|---|---|---|
| 1 | `west sdk install` for the compiler | **Third-party behavior.** Zephyr SDK 1.0.1 has no Intel macOS build | Downloads the Arm compiler from Zephyr SDK 0.17.4 (checksum pinned). Not an officially supported pairing |
| 2 | `west flash`, per the Zephyr board page | **Third-party behavior.** The board's flash setup lists J-Link only, and the probe on this board is an XDS110 | `dslite.sh --mode flash -c <connection file> -e -f -u zephyr_crc32.hex`, with this repo's [CC2340R5.ccxml](../CC2340R5.ccxml) and your serial put in it (`-e` is `--verbose`, not erase) |
| 3 | Flash `zephyr.hex` | **Tool or docs.** The chip's boot code checks checksums in the CCFG; the build writes them only into `zephyr_crc32.hex`. `west flash` picks that file on its own, a person flashing by hand has to know | Flashes `zephyr_crc32.hex` |

The script flashes without verify. With verify on (`-v`), UniFlash reports `Verification failed: Values at address 0x4E020750 do not match (expected: 0x00, actual: 0xFF)` and `file load failed` (logs/flash.txt). **Unknown.** The same address fails with TI's own SDK image too, and both programs run after it; the cause is not found ([FAQ](../FAQ.md#why-does-verify-fail-verification-failed-values-at-address-0x4e020750-do-not-match-expected-0x00-actual-0xff)).

## Can this image lock the chip?

No, as built here. Zephyr's source for this chip warns that an image built without the chip-erase permission "will LOCK YOUR DEVICE". Before flashing, the built devicetree (Zephyr's hardware description) was checked: debug port, flash program, chip erase and return to factory are all allowed, and the build printed no lock warning. The image holds only the program (9.9 kB from 0x0, per the build's memory report) and the 2 kB CCFG at 0x4E020000. More in [the FAQ](../FAQ.md#can-flashing-lock-or-brick-a-cc2340r5).

## Next

Upstream Zephyr has no Bluetooth for this board. Bluetooth needs TI's Zephyr fork: [zephyr-ti](../zephyr-ti/README.md).
