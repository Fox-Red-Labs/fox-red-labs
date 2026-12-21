# libcanard (Cyphal/CAN) with CAN FD on the LP-MSPM33C321A

Works: libcanard 5.0 runs unedited through this chip's CAN FD block (CANFD0) in internal loopback. 100 of 100 self-checks pass in each of 3 runs, with output equal to the Mac's line by line. It runs from RAM, so the program in flash stays as it is. Never on a real bus.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Self-checks | 100 of 100 in each of 3 runs; 184 of 184 lines equal the Mac's | 49 classic CAN, 51 CAN FD | measured | `logs/run1.txt` to `run3.txt`, `logs/compare-run1.txt` to `compare-run3.txt` |
| 300 octets, CAN FD | 2.70 ms, 5 frames | 1 Mbit/s, 4 Mbit/s data, mean of 100 | measured | `TIME fd` lines |
| 300 octets, classic CAN | 12.63 ms, 44 frames | 1 Mbit/s, mean of 100 | measured | `TIME classic` lines |
| One 64-octet FD frame | 235 us with bit-rate switching, 662 us without | transmit request to receive FIFO, mean of 20 | measured | `BRSTIME` lines |
| RAM | 78.8 kB: 39.7 kB code and constants, 39.1 kB data and a 4 kB stack | `-Os`, the checks' own buffers included | measured | `logs/size.txt` |

The CPU ran at 32 MHz, the SysConfig default. The same checks on the [LP-AM13E230](../libcanard-am13/README.md) at 200 MHz took 1.25 ms (FD) and 7.07 ms (classic).

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md) (answer on [running a RAM image and OpenOCD's work area](../../mspm33c321a/FAQ.md#how-do-i-run-a-test-on-this-board-without-writing-its-flash)). **Cyphal/CAN** is a publish-subscribe protocol for drones and robots on a CAN bus. **CAN FD** carries up to 64 octets (bytes) a frame with a faster data phase, turned on by **bit-rate switching**. **Internal loopback** keeps the frames inside the chip. 1 kB = 1,024 bytes.

## Build and run

Needs TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0, TI's OpenOCD fork (0.12.0+dev, built 2026-10-18), pyserial and one LP-MSPM33C321A. From the repository root:

```bash
bash ports/libcanard-mspm33/build.sh
python3 ports/libcanard-mspm33/host/ram_run.py run <probe serial> ports/libcanard-mspm33/out/canard.out my-run.txt "CANARD CHECK:"
```

The build ends with `built` and the path of `out/canard.out`, after a line with `ram_used=80689` and `warnings=1`. The one warning is `'MCAN0_INST' macro redefined` in the generated `main.c` (`logs/build.txt`, a rebuild on 2026-12-20). Get `<probe serial>` from `python3 tools/frl/frl.py detect`, which prints each probe's serial number ([setup guide](../../docs/frl.md)). You should see `CANARD CHECK: PASS (100 checks passed, 0 failed)`. The flash is untouched (flash hashes before and after the runs are equal: `logs/flash-unchanged.txt`). `ram_run.py` refuses an image that has any part outside RAM, and `ram_run.py flash-hash <probe serial>` prints the flash's SHA-256 to compare before and after.

## What is specific to this chip

- `board/device.h` maps the AM13 SDK's names to the MSPM33 SDK's. The check suite and the board file are the LP-AM13E230's (`ports/libcanard-am13/board/`); the build changes only the banner line.
- `board/mcan.syscfg`: the CAN clock is the 40 MHz crystal, the console is UC12 on PA10 and PA11. The build removes the CAN pin set-up, so PA26 and PA27 are never driven.
- `board/build_ram.sh` links everything into the 256 kB RAM. It removes the flash region from the linker file, so a section it misses is a link error and not a flash write.
- OpenOCD's work area is set to 0 bytes (`ram_run.py`). See [running a RAM image and OpenOCD's work area](../../mspm33c321a/FAQ.md#how-do-i-run-a-test-on-this-board-without-writing-its-flash): the vendor's config puts it at the start of the same RAM, where it can overwrite the image.

## Limits

- One chip in internal loopback: no second node, no transceiver, no arbitration. Nothing was measured at the pins.
- Polled, one frame in flight. The 32 MHz CPU clock and the bit rates are configured, not measured.
- Stack use was not measured. One compiler version, `-Os`.
- `EXPECTATION.txt` was written before the first build and missed five numbers: the classic transfer (8 to 12 ms), both single-frame times (185 to 215 and 600 to 640 us) and both image sizes (45 to 52 and 85 to 100 kB).

## Where these facts come from

2026-12-19, one LP-MSPM33C321A on its XDS110 probe and a Mac (macOS version not recorded). The cycle counts are means from `logs/run1.txt`; the microseconds are the cycles divided by 32. libcanard is the pinned copy in `third-party/libcanard` (MIT). Flash before and after: `logs/flash-unchanged.txt`. Rows: `RESULTS-ROWS.csv`.

## Next step

Run the two commands above and compare your `my-run.txt` with `logs/run1.txt`. For ISO-TP on the same CAN FD block, see [isotp-c on the LP-MSPM33C321A](../isotp-c-mspm33/README.md).
