# CANopenNode on the LP-MSPM33C321A: does it run on the CAN FD controller?

Yes, in internal loopback: CANopenNode v4.1 (Apache-2.0, commit `ac21407`, in `third-party/canopennode`) runs on the LP-MSPM33C321A development kit's CAN FD controller (MCAN) as one plain image with no TrustZone split, with no CANopenNode file and no driver file edited, and the host script from the LP-MSPM0G3519 port passed 21 of 21 checks in each of 3 runs. The image is 30.7 kB of flash and 10.9 kB of RAM, about 3 percent of this chip's 1 MB flash and 4 percent of its 256 kB RAM. The node talks to itself; it was never on a real bus: no transceiver, no second node.

```text
ok   1,000 SDO expedited write+read pairs (u8, u16, u32), every value compared: 1000 of 1000 pairs match (2000 transfers)
ok   segmented SDO, 200 byte object written and read back, byte for byte: write 19324 us, read 18317 us
ok   read of missing object 0x5555 aborts with 0x06020000: ABORT 5555 00 code=06020000 us=660
ok   TPDO count at 50 ms for 10 s on the Mac clock: 201 TPDOs in 10 s, expected 200, counter values 1..201 consecutive
CANOPEN CHECK: PASS  (21 checks passed, 0 failed)       (logs/run1.txt, run2.txt, run3.txt)
```

Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md). **CANopen** is a higher-layer protocol on CAN. **SDO** reads and writes entries of a device's object dictionary (the table of its settings and values). **TPDO** is a process-data frame a device sends by itself. **NMT** is the network state control (start, stop). **MCAN** is the CAN FD controller block on the chip. **TrustZone** splits an Arm program into a secure and a non-secure half; this image is not split. **CAN FD** is CAN with a faster data phase and up to 64 bytes a frame. **Heartbeat** is the frame a node sends at a set period to say it is alive. **Expedited** is the SDO form for values of up to 4 bytes, in one request and one reply. **NONMAIN** is the chip's configuration flash, read here and never written. `frl` is this repository's flash tool (`tools/frl/frl.py`). `<probe serial>` is the serial number of your debug probe. 1 kB = 1,024 bytes. Checked 2026-12-13 on a Mac with TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00 and SysConfig 1.28.0 (`logs/versions.txt`). This is a sibling of the [LP-MSPM0G3519 port](../canopennode/README.md) (read that page for the driver's design) and of the [LP-MSPM0G3507](../canopennode-g3507/README.md) and [LP-AM13E230](../canopennode-am13/README.md) ports.

Contents: [The board](#the-board), [Ten-minute path](#ten-minute-path), [One-command build](#one-command-build), [What was measured](#what-was-measured), [What differs from the G3519 port](#what-differs-from-the-g3519-port), [Limits](#limits), [If you see this](#if-you-see-this).

## The board

| Part | Fact | Read from |
|---|---|---|
| Chip | MSPM33C321A, Arm Cortex-M33 with FPU, up to 160 MHz, 1 MB flash, 256 kB RAM | `data/boards.csv`, `logs/sections.txt` (FLASH 0xFFFFF bytes, SRAM 0x3FFFF bytes) |
| CAN | One MCAN block (CANFD0); clocked from the 40 MHz crystal (HFXT), as in TI's `mcan_loopback` example for this board; pins PA26 and PA27 are not configured | `board/canopen.syscfg` (`SYSCTL.CANCLKSource`, `loopbackMode`), `logs/clock.txt` |
| CPU clock in every run | 32 MHz (SysConfig default); a 160 MHz build was not made | `logs/clock.txt` (`CPUCLK_FREQ`) |
| Serial | UC12 on PA10 and PA11 through the probe, 115200 baud; the probe's second serial port | `board/canopen.syscfg`, `mspm33c321a/FAQ.md` (its serial-console entry names the port ending in 1) |
| LED | Red LED PC26, driven by `main.c` | `board/canopen.syscfg`; not watched by eye |
| CAN transceiver | None on the board | not tested |

## Ten-minute path

1. In a terminal at the repository root, build (about 6 s) and check the image:

   ```bash
   bash ports/canopennode-mspm33/build.sh
   python3 tools/preflight_image.py mspm33c321a ports/canopennode-mspm33/out/canopen.out
   ```

   The build script prints `mspm33c321a canopennode opt=-Os flash_used=31424 ... ram_used=11113` (`logs/size.txt`), and the preflight prints `SAFE: no check fired` (`logs/preflight.log` is its output on the flashed build, with the command line not saved; `logs/preflight-rebuild.txt` is a rebuild with the same bytes).
2. Back up the board and write the image (main flash only; the backup is the way back):

   ```bash
   python3 tools/frl/frl.py backup --board mspm33c321a --probe <probe serial>
   python3 tools/frl/frl.py flash --board mspm33c321a --image ports/canopennode-mspm33/out/canopen.out --probe <probe serial>
   ```

   You should see `OK: programmed and read back canopen.out on LP-MSPM33C321A` (7.0 s here).
3. Run the checks from the G3519 port's host script; it holds the port open and resets the board itself:

   ```bash
   python3 -m venv venv && venv/bin/pip install pyserial
   venv/bin/python3 ports/canopennode/host/canopen_test.py --port /dev/cu.usbmodem<probe serial>1
   ```

   You should see `CANOPEN CHECK: PASS  (21 checks passed, 0 failed)` at the end (the run time was not saved; the heartbeat check alone watches 30 s).
4. To put the board back: `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`, then read the flash again and compare it with the backup (`logs/restore.txt`).

## One-command build

`bash ports/canopennode-mspm33/build.sh` builds `out/canopen.out` in about 6 s (5.7 s for a rebuild, `logs/clock.txt`). The script never touches a probe. It takes the driver (`CO_driver.c`, `CO_driver_target.h`), the dictionary (`OD.c`) and `main.c` from `ports/canopennode/board/`; only the SysConfig file and the compiler flags are this chip's. It checks the map for NONMAIN use (`BCR_CONFIG` and `BSL_CONFIG` show 0 bytes used in `logs/sections.txt`). It does not flash, and it does not test anything on a bus.

## What was measured

Level is measured for every row; the source is `RESULTS-ROWS.csv` (proposed rows; `data/results/` is not edited) and the log named.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Flash | 30.7 kB (`flash_used=31424`) | linker `FLASH` used (`logs/sections.txt`), `-Os`, 32 MHz; `text` 31424, `data` 0 | measured | `logs/size.txt` |
| RAM | 10.9 kB (`ram_used=11113`) | linker `SRAM` used: `ram_used` minus the 2 kB stack the build reserves is 8.9 kB static; of 256 kB (`ram_len=262143`) | measured | `logs/size.txt`, `logs/sections.txt` |
| Checks | 21 of 21 in each of 3 runs | one flash, a reset before each run | measured | `logs/run1.txt`, `run2.txt`, `run3.txt` |
| Heartbeat period | 248.6, 248.5 and 248.4 ms mean on the Mac clock | 121 heartbeats over 30 s, producer set to 250 ms; board's own count 250.0 ms in all 3 runs, so the board's tick runs about 0.6 % fast (suspected cause: see the last bullet of "What differs from the G3519 port") | measured | `logs/run1.txt` to `run3.txt` |
| SDO round trip, 4 byte read | 677 us mean (min 638, max 719 over the 3 runs) | board's microsecond counter, 1,000 per run; means 677, 676, 677 in the 3 runs | measured | `logs/run1.txt` to `run3.txt` |
| SDO round trip, 4 byte write | 677 us mean (min 658, max 757 over the 3 runs) | same; means 677 in all 3 runs | measured | `logs/run1.txt` to `run3.txt` |
| Segmented 200 byte read / write | 18.3 ms / 19.3 ms | one transfer (200 bytes in 7 byte segments, 29 each way); within 1 us in 3 runs (reads 18317, 18316, 18316 us; writes 19324, 19325, 19324 us) | measured | `logs/run1.txt` to `run3.txt` |
| Frames a second, classic, 500 kbit/s | 4,168 | 3,000 back-to-back 8 byte frames, each returned and compared; identical in 3 runs | measured | `logs/run1.txt` |
| Frames a second, classic, 1 Mbit/s | 8,336 | same; 8,335 in run 2, 8,336 in run 3 | measured | `logs/run1.txt` |
| CAN FD, 500 kbit/s arbitration, 2 / 5 / 8 / 10 Mbit/s data | 8,620 / 11,760 / 12,937 / 13,384 | same, 8 byte payload, run 1 | measured | `logs/run1.txt` |
| CAN FD, 1 Mbit/s arbitration, 8 / 10 Mbit/s data | 22,170 / 23,515 | same; 23,515 in run 2, 23,520 in run 3 | measured | `logs/run1.txt` to `run3.txt` |
| Missing-object abort | 660 us from request to abort frame | `ABORT 5555 00 code=06020000` | measured | `logs/run1.txt` |
| Flash write and read-back | 7.0 s | `frl flash` of the 30.7 kB image | measured | `logs/flash.txt` |

The loopback accepted every rate tried, up to 10 Mbit/s data on the 40 MHz CAN clock. Loopback ignores the pins, so these numbers leave out transceiver and cable delay and say nothing about a real bus. `EXPECTATION.txt`, written before the build, expected 30 to 38 kB (best guess 33 kB), 10.8 to 12.5 kB, 620 to 730 us for a read, 4,169 frames a second within 1.5 percent, 13,000 to 13,800 for FD at 500 kbit/s and 10 Mbit/s, and 21 of 21 checks; all of those held. One missed: CAN FD at 1 Mbit/s and 10 Mbit/s data came out at 23,515, above the expected 19,000 to 23,000 (see the addendum in `EXPECTATION.txt`).

## What differs from the G3519 port

- Flash is 30.7 kB against 31.7 kB and RAM 10.9 kB against 10.9 kB (`flash_used=31424`, `ram_used=11113` here; the G3519 logs have 32424 and 11185), from the same C files; the difference is the core's code and the MSPM33 DriverLib, which of the two causes the difference was not separated (not measured). The RAM figure is the same as the LP-MSPM0G3507 build (`ram_used=11113` in both).
- No driver change. The G3519's `CO_driver.c` compiled and ran as it is: the MSPM33 DriverLib has the same MCAN calls and the same SysConfig macro names (`MCAN0_INST`, `MCAN0_INST_INT_IRQN`, `MCAN0_INST_IRQHandler`, `UART_0_INST_IRQHandler`), so no name-shim header was needed (the LP-AM13E230 port needs one). The 40 MHz CAN clock constant and the message RAM layout held.
- `board/canopen.syscfg` is this chip's: device `MSPM33C321A`, package `LQFP-100(PFA)`, UART on `UC12` (PA10 and PA11), red LED PC26, CANFD0 on PA26 and PA27, the 40 MHz crystal as CAN clock. `build.sh` removes the two CAN pin-mux calls from the generated C so the pins are never configured, as `mspm33c321a/mcan-sdk-issues` does.
- `main.c` is read from the G3519 folder and three lines are rewritten at build time, as in the G3507 build: the banner, the SysTick reload and the microsecond count follow `CPUCLK_FREQ`.
- The build flags are `-mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16`, and the startup file is the SDK's `startup_mspm33c321x_ticlang.c`, as TI's ordinary single-image examples use. No TrustZone, boot or security setting is touched.
- SDO reads and writes cost the same here (677 us), against 797 and 850 us on the G3507 at the same 32 MHz and 628 and 621 us at 80 MHz. The classic frame rates match the G3519 within 0.1 percent (4,168 against 4,169).
- The tick runs about 0.6 % fast on this unit (G3519: 0.5 to 0.6 %, G3507: 0.97 %). Suspected cause: the internal 32 MHz oscillator with its frequency correction loop off, as measured on the G3519 (G3519 README, "The board's tick"); not measured on this unit.

## Limits

- Internal loopback only. The LaunchPad has no CAN transceiver, so no bus, no second node, no termination and no bus timing were tested; the pins were not looked at with an instrument and were never configured.
- One single image at 32 MHz with no TrustZone split. It is linked at the secure addresses (flash 0x10000000, SRAM 0x30000000), as the SDK linker file places an ordinary example (`logs/sections.txt`; address map in `ports/trustzone-mspm33/README.md`). A 160 MHz clock, TrustZone and the secure-world peripherals were not tried.
- The stack sends classic frames; CAN FD was exercised with raw frames from the console.
- Receive and transmit paths on a real bus, error handling, bus-off recovery and sleep are untested, as on the G3519.
- The LED was not watched by eye.

## If you see this

| What you see | Do this |
|---|---|
| `warning: suggest braces around initialization of subobject [-Wmissing-braces]` while building | Nothing: three warnings from CANopenNode's own files, the build succeeds (FAQ) |
| `FRL-E006` or `Unable to reset target` from `frl flash` or `frl restore` | Not seen in these runs; the earlier MCAN runs saw it. Do not retry in a loop; read the flash back and compare it with the backup (FAQ) |
| Heartbeat mean 248.5 ms on the Mac against a 250 ms producer | The board's tick is about 0.6 % fast, not a fault (FAQ) |

The rest are in [FAQ.md](FAQ.md).

## Where these facts come from

Checked 2026-12-13 on one LP-MSPM33C321A (probe serial `<probe serial>`), TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0, CANopenNode v4.1 (`ac21407`). The macOS, OpenOCD and pyserial versions were not saved. Logs: `logs/run1.txt` to `run3.txt`, `logs/size.txt`, `logs/sections.txt`, `logs/preflight.log`, `logs/clock.txt`, `logs/backup.txt`, `logs/flash.txt`, `logs/restore.txt`; made later without a board: `logs/versions.txt`, `logs/compile-warnings.txt` (the warning lines of the run build's log), `logs/objcopy-compare.txt`, `logs/preflight-rebuild.txt`. Rows: `RESULTS-ROWS.csv`. Expectation: `EXPECTATION.txt`. Board facts: [`mspm33c321a/AGENTS.md`](../../mspm33c321a/AGENTS.md), [`mspm33c321a/FAQ.md`](../../mspm33c321a/FAQ.md) and `mspm33c321a/mcan-sdk-issues/RESULT.md` (the earlier MCAN runs on this board). Agent notes: [AGENTS.md](AGENTS.md).

Board restore: the main flash was written back from the backup with `frl restore` on the first attempt; a second read has the same sha256 as the backup (`4a42ea30971979f7`, full value in `logs/restore.txt`). NONMAIN was only read, never written.
