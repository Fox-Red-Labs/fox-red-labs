# Upstream Zephyr on the LP-MSPM33C321A: build and run the samples

Zephyr 4.5.0 (tag `v4.5.0`) has the board `lp_mspm33c321a` but no console, LED or GPIO: `hello_world` and `synchronization` build and run, silently, and `blinky` does not build. Zephyr `main` of 2026-12-07 (commit `2187a85b3e7`) adds the console UART, GPIO with the three LEDs and two buttons, CRC, watchdog, RTC, voltage reference nodes enabled in the board file, and a 160 MHz clock setting. The four apps below run and print over the back-channel UART in 3 of 3 runs each. ADC, PWM, timers, SPI, I2C and DMA have no devicetree node for this chip in either tree.

Terms: [vocab](../../docs/vocab.md) (devicetree, DSLite, Zephyr, XDS110, west). Full write-up: [docs/experiments/2026-12-07-mspm33-zephyr-upstream.md](../../docs/experiments/2026-12-07-mspm33-zephyr-upstream.md). 1 kB = 1,024 bytes. Checked 2026-12-07 on an Intel Mac with one LP-MSPM33C321A.

## What ran

| App | Tree | Flash | RAM | Proof |
|---|---|--:|--:|---|
| `samples/hello_world` | 4.5.0 | 10.1 kB | 3.9 kB | silent; kernel tick rose in 3 of 3 runs |
| `samples/synchronization` | 4.5.0 | 11.4 kB | 6.3 kB | silent; tick rose in 3 of 3 |
| `samples/hello_world` | main | 14.3 kB | 3.9 kB | `Hello World! lp_mspm33c321a/mspm33c321a` in 3 of 3 |
| `samples/basic/blinky` | main | 17.3 kB | 4.0 kB | `LED state: ON` and `OFF` alternate in 3 of 3 |
| `samples/synchronization` | main | 15.6 kB | 6.4 kB | 14 alternating `thread_a` and `thread_b` lines in 3 of 3 |
| `samples/drivers/crc` | main | 28.3 kB | 6.0 kB | `CRC16-CCITT verification succeeded (expected 0x0000445c)` in 3 of 3 |

`blinky` on 4.5.0 does not build (no `led0` alias). Expected against measured: all sizes fell in the ranges written in `EXPECTATION.txt` except the CRC image, which is 28.3 kB against an expected 14 to 25 kB for the console apps.

## Files

| File | What |
|---|---|
| `setup.sh` | Makes the two Zephyr worktrees and the west file in a new `$WORK`, and checks the tools `build.sh` needs |
| `build.sh` | One sample for the board; prints flash and RAM. `PROBE=1` only asks whether the app compiles |
| `build-all.sh` | The builds the page lists |
| `host/prove.py` | Flash, reset, read the console three times, check the text |
| `host/alive.sh` | For images with no console: read the kernel tick counter twice with DSLite after each reset |
| `EXPECTATION.txt` | Written before the first result |
| `RESULTS-ROWS.csv` | The measured rows |
| `logs/` | Build summary, device tree excerpts and every run |

## Recipe

Tested on an Intel Mac only. The flashing scripts hard-code CCStudio at `/Applications/ti/ccs2101` (DSLite and `xds110reset`). They need `cmake` and `ninja` on the PATH, Python 3 with `pyserial`, and this repository. `frl` is this repository's flashing tool, `tools/frl/frl.py`. Steps 5 to 7 run from the repository root unless a step says otherwise.

1. Make the modules folder, `$ZW`, and install the compiler. `$ZW/.venv` is a Python venv with `west` installed; the modules go at `$ZW/modules/lib/picolibc`, `$ZW/modules/hal/cmsis_6` and `$ZW/modules/hal/ti` (`west update hal_ti cmsis_6 picolibc --narrow`). Install the Zephyr SDK 0.17.4; `TC` is its `arm-zephyr-eabi` folder holding GCC 12.2. You also need an existing Zephyr git clone, `$ZEPHYR_CLONE`, that holds the tag `v4.5.0` and commit `2187a85b3e7` (`git fetch --tags origin` if either is missing).
2. Set the four folders and run `setup.sh` from `mspm33c321a/zephyr-upstream/`. `WORK` must be a new folder; the script stops if `z450` or `zmain` already exists in it.

   ```
   export WORK=$HOME/zephyr-work ZW=$HOME/zephyr-modules ZEPHYR_CLONE=$HOME/zephyr TC=$HOME/zephyr-sdk-0.17.4/arm-zephyr-eabi
   ./setup.sh
   ```

   It makes two git worktrees of the clone, `$WORK/z450` at `v4.5.0` and `$WORK/zmain` at `2187a85b3e7`, writes `$WORK/.west/config` (the file saved in `logs/west-config.txt`), and checks the venv, `west`, the three module folders, the compiler, `cmake` and `ninja`. Each missing item prints as `MISSING <what>: <path>`; install it and run `build.sh`, or run `setup.sh` again with a new `WORK`. A good run ends with `SETUP OK`. Git records the two worktrees inside the clone's `.git` folder; `git -C "$ZEPHYR_CLONE" worktree remove "$WORK/z450"` (and `zmain`) undoes it. Nothing else is written outside `$WORK`. A test of `setup.sh` followed by a real `hello_world` build on `zmain` is in `logs/setup-test.txt` (14.3 kB flash and 3.9 kB RAM, the same as `hello_world` on `main` in the table above and in `logs/build-summary.txt`; the build took 43 s there against 135 s in the first run).
3. `build.sh` needs `WORK`, `ZW` and `TC` set and has no defaults; step 2 set them.
4. Build one sample for the board `lp_mspm33c321a`, from `mspm33c321a/zephyr-upstream/` (it creates `logs/` and writes the build log to `$WORK/out/<name>.log`). A full build took 96 to 327 s on the test Mac. The three arguments are the tree (`z450` or `zmain`), the sample path and an output name.

   ```
   ./build.sh zmain samples/hello_world hello-main
   ```

   `build-all.sh` runs the `main` builds and the compile-only checks and appends to `logs/build-summary.txt`. It does not build the two 4.5.0 images; build them with `./build.sh z450 samples/hello_world hello-450` and `./build.sh z450 samples/synchronization sync-450`.
5. Flash with `frl` (DSLite with read-back). Replace `<serial>` with your XDS110 probe's serial number:

   ```
   python3 tools/frl/frl.py flash --board mspm33c321a --image $WORK/out/hello-main/zephyr/zephyr.elf --probe <serial>
   ```

   `west flash` was not tried. The board's `board.cmake` names OpenOCD, which was not set up here.
6. Read the console: it is the probe's second serial port, `/dev/cu.usbmodem<serial>1` as `host/prove.py` opens it, at 115200 baud. The script flashes the image, resets the board three times and reads the console for 5 seconds after each reset:

   ```
   python3 mspm33c321a/zephyr-upstream/host/prove.py <serial> hello_world <zephyr.elf> 5 3
   ```

   The app name is one of `hello_world`, `blinky`, `synchronization` or `crc`; the script checks the console text for that app and prints PASS or FAIL per reset.
7. For a 4.5.0 image (no console), run the liveness check. It reads `mspm33c321a/MSPM33C321A_<serial>.ccxml`, so your probe needs its own file there (copy an existing one and change the serial). `NM` is the SDK's `arm-zephyr-eabi-nm`.

   ```
   NM=$TC/bin/arm-zephyr-eabi-nm mspm33c321a/zephyr-upstream/host/alive.sh <serial> <zephyr.elf> 3
   ```

   It reads the kernel tick counter twice after each reset and passes when the second value is larger. It shows the kernel is running, not clock accuracy.

## Run details

One synchronization run on `main` failed because the capture began with the last line of the previous run. `host/prove.py` now starts the capture at the first boot banner, and all four apps were run again with it.

## Not measured

Clock accuracy against the host, run current, `west flash`, the watchdog, RTC and power states, the idle instruction, and a look at the LED by eye. The board's program was backed up with `tools/frl/frl.py backup` before the first write and written back at the end; the backup file is kept outside the repository. `logs/restore.txt` shows the write (45.7 s) and a read-back (4.5 s). The SHA-256 of that read-back equals the backup's `main-flash.bin` (`logs/restore-compare.txt`).
