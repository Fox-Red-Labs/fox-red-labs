# CANopenNode on the LP-MSPM0G3507: does it run on the CAN FD controller?

Yes, in internal loopback: CANopenNode v4.1 (Apache-2.0, commit `ac21407`, in `third-party/canopennode`) runs on the LP-MSPM0G3507 development kit's CAN FD controller (MCAN) with no CANopenNode file edited, and the host script from the LP-MSPM0G3519 port passed 21 of 21 checks in each of 3 runs. The image is 31.5 kB of flash and 10.9 kB of RAM, about a quarter of this chip's 128 kB flash and a third of its 32 kB RAM. The node talks to itself; it was never on a real bus: no transceiver, no second node.

```text
ok   1,000 SDO expedited write+read pairs (u8, u16, u32), every value compared: 1000 of 1000 pairs match (2000 transfers)
ok   segmented SDO, 200 byte object written and read back, byte for byte: write 21111 us, read 21538 us
ok   read of missing object 0x5555 aborts with 0x06020000: ABORT 5555 00 code=06020000 us=768
ok   TPDO count at 50 ms for 10 s on the Mac clock: 201 TPDOs in 10 s, expected 200, counter values 1..201 consecutive
CANOPEN CHECK: PASS  (21 checks passed, 0 failed)       (logs/run1.txt, run2.txt, run3.txt)
```

Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md). **CANopen** is a higher-layer protocol on CAN. **SDO** reads and writes entries of a device's object dictionary (the table of its settings and values). **TPDO** is a process-data frame a device sends by itself. **NMT** is the network state control (start, stop). **MCAN** is the CAN FD controller block on the chip. **CAN FD** is CAN with a faster data phase and up to 64 bytes a frame. **Heartbeat** is the frame a node sends at a set period to say it is alive. **Expedited** is the SDO form for values of up to 4 bytes, in one request and one reply. `<probe serial>` is the serial number of your debug probe. 1 kB = 1,024 bytes. Checked 2026-12-13 on a Mac with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07 and SysConfig 1.28.0 (`logs/versions.txt`). This is the sibling of the [LP-MSPM0G3519 port](../canopennode/README.md); read that page for the driver's design.

Contents: [The board](#the-board), [Ten-minute path](#ten-minute-path), [One-command build](#one-command-build), [What was measured](#what-was-measured), [What differs from the G3519 port](#what-differs-from-the-g3519-port), [Limits](#limits), [If you see this](#if-you-see-this).

## The board

| Part | Fact | Read from |
|---|---|---|
| Chip | MSPM0G3507, Arm Cortex-M0+, 80 MHz, 128 kB flash, 32 kB RAM | `data/boards.csv`, `logs/sections.txt` (FLASH 0x20000 bytes, SRAM 0x8000 bytes) |
| CAN | One MCAN block (CANFD0), TX on PA12 and RX on PA13; clocked from the 40 MHz crystal (HFXT) | `board/canopen.syscfg`, the SDK's `mcan_loopback` example for this board |
| CPU clock in the main run | 32 MHz (SysConfig default); an 80 MHz build is a second variant | `logs/cpuclk.txt` (`CPUCLK_FREQ` in the generated header) |
| Serial | UART0 on PA10 and PA11 through the probe, 115200 baud; the port ending in 1 | `mspm0g3507/AGENTS.md` |
| CAN transceiver | None on the board | not tested |

## Ten-minute path

1. In a terminal at the repository root, build (6.3 s for a rebuild here; `logs/objcopy-compare.txt`) and check the image:

   ```bash
   bash ports/canopennode-g3507/build.sh
   python3 tools/preflight_image.py mspm0g3507 ports/canopennode-g3507/out/canopen.out
   ```

   You should see `mspm0g3507 canopennode opt=-Os flash_used=32280 ... ram_used=11113` and `SAFE: no check fired` (`logs/preflight.txt`, run on a rebuilt image).
2. Back up the board and write the image (main flash only; the backup is the way back):

   ```bash
   python3 tools/frl/frl.py backup --board mspm0g3507 --probe <probe serial>
   python3 tools/frl/frl.py flash --board mspm0g3507 --image ports/canopennode-g3507/out/canopen.out --probe <probe serial>
   ```

   You should see `OK: programmed and read back canopen.out on LP-MSPM0G3507` (7.9 s here).
3. Run the checks from the G3519 port's host script; it holds the port open and resets the board itself:

   ```bash
   python3 -m venv venv && venv/bin/pip install pyserial
   venv/bin/python3 ports/canopennode/host/canopen_test.py --port /dev/cu.usbmodem<probe serial>1
   ```

   You should see `CANOPEN CHECK: PASS  (21 checks passed, 0 failed)`.
4. To put the board back: `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`, then read the flash again and compare it with the backup (see the restore row under "If you see this").

## One-command build

`bash ports/canopennode-g3507/build.sh` builds `out/canopen.out` (6.3 s for a rebuild here). For 80 MHz: `OUTDIR=$PWD/ports/canopennode-g3507/out-80mhz SYSCFG_FILE=canopen-80mhz.syscfg bash ports/canopennode-g3507/build.sh`. The script never touches a probe. It takes the driver (`CO_driver.c`, `CO_driver_target.h`), the dictionary (`OD.c`) and `main.c` from `ports/canopennode/board/`; only the SysConfig file and the startup file are this chip's. It does not flash, and it does not test anything on a bus.

## What was measured

Level is measured for every row; the source is `RESULTS-ROWS.csv` (proposed rows; `data/results/` is not edited) and the log named.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Flash | 31.5 kB | linker `FLASH` used (`logs/sections.txt`), `-Os`, 32 MHz build; 32.6 kB with the 80 MHz clock tree | measured | `logs/size.txt`, `logs/size-80mhz.txt` |
| RAM | 10.9 kB | linker `SRAM` used: 8.9 kB static plus the 2 kB stack the linker reserves; same in both builds | measured | `logs/size.txt`, `logs/size-80mhz.txt` |
| Checks | 21 of 21 in each of 3 runs | one flash, a reset before each run | measured | `logs/run1.txt`, `run2.txt`, `run3.txt` |
| Heartbeat period | 247.6 ms mean on the Mac clock in all 3 runs | 122 heartbeats over 30 s, producer set to 250 ms; board's own count 250.0 ms, so the board's tick runs 0.97 % fast | measured | `logs/run1.txt` |
| SDO round trip, 4 byte read | 797 us mean (min 786, max 829) | board's microsecond counter, 1,000 per run, client and server in one loop, 3 runs agree | measured | `logs/run1.txt` |
| SDO round trip, 4 byte write | 850 us mean (min 755, max 889) | same | measured | `logs/run1.txt` |
| Segmented 200 byte read / write | 21.5 ms / 20.8 to 21.1 ms | one transfer, 29 segments, 3 runs | measured | `logs/run1.txt` |
| Frames a second, classic, 500 kbit/s | 4,153 | 3,000 back-to-back 8 byte frames, each returned and compared; identical in 3 runs | measured | `logs/run1.txt` |
| Frames a second, classic, 1 Mbit/s | 8,305 (8,306 in run 2) | same, 3 runs | measured | `logs/run1.txt`, `run2.txt`, `run3.txt` |
| CAN FD, 500 kbit/s arbitration, 2 / 5 / 8 / 10 Mbit/s data | 8,589 / 11,715 / 12,888 / 13,333 | same, 8 byte payload, run 1 | measured | `logs/run1.txt` |
| CAN FD, 1 Mbit/s arbitration, 10 Mbit/s data | 18,215 | same | measured | `logs/run1.txt` |
| 80 MHz build: SDO read / write | 628 us / 621 us | one run, 21 of 21 checks | measured | `logs/run-80mhz.txt` |
| 80 MHz build: FD 1 Mbit/s arbitration, 10 Mbit/s data | 23,407 frames a second | one run; the classic and 500 kbit/s FD rates stay within 0.4 % of the 32 MHz build | measured | `logs/run-80mhz.txt` |

The loopback accepted every rate tried, up to 10 Mbit/s data on the 40 MHz CAN clock. Loopback ignores the pins, so these numbers leave out transceiver and cable delay and say nothing about a real bus. `EXPECTATION.txt`, written before the build, expected 31 to 33.5 kB, 10.8 to 11.3 kB, 780 to 830 us for a read, 800 to 850 us for a write, 4,169 frames a second (the G3519's) within 1 % and 21 of 21 checks; every one held (4,153 was measured, 0.4 % below 4,169). The write sits at the top of its range (see the next section).

## What differs from the G3519 port

- Flash is 31.5 kB against 31.7 kB and RAM 10.9 kB against 10.9 kB (11,113 and 11,185 in the maps), with the same code: only the startup file, the device header and the DriverLib build differ. The map leaves 96.5 kB of flash and 21.1 kB of RAM free.
- The driver, dictionary and host script run unchanged. Nothing in the MCAN driver needed a change; the message RAM layout, the accept-all filter and the 40 MHz clock constant all held on this chip.
- `board/canopen.syscfg` differs from the G3519 file in three lines: device `MSPM0G350X`, package `LQFP-64(PM)`, board `LP_MSPM0G3507`. Pins (PA12, PA13, PA10, PA11, PA0, PA5 and PA6 for the crystal) are the same.
- `main.c` is read from the G3519 folder and three lines are rewritten at build time: the banner, `SysTick_Config(32000U)` becomes `SysTick_Config(CPUCLK_FREQ / 1000U)`, and the microsecond count `(31999U - v) / 32U` becomes a form that follows `CPUCLK_FREQ`. At 32 MHz the compiled bytes are the same (`objcopy` of both builds compares equal, `logs/objcopy-compare.txt`).
- The unit's tick runs 0.97 % fast against the Mac clock, where the G3519's ran about 0.5 to 0.6 % fast. Both are inside the data sheet's tolerance for the factory-trimmed oscillator with the correction loop off (G3519 README, "The board's tick"). The board's microsecond counter uses that tick, so the frame rates read 0.4 % lower than the G3519's (4,153 against 4,169); multiplying each by its own tick error gives 4,193 and 4,192.
- The write round trip is 850 us here and 817 us on the G3519, with the same code and clock. About 0.4 % of that is the tick; the remaining 3.6 % is not explained. Reads agree (797 and 799).

## Limits

- Internal loopback only. The LaunchPad has no CAN transceiver, so no bus, no second node, no termination and no bus timing were tested; the pins were not looked at with an instrument.
- The stack sends classic frames; CAN FD was exercised with raw frames from the console.
- The checks ran at 32 MHz three times and at 80 MHz once.
- Receive and transmit paths on a real bus, error handling, bus-off recovery and sleep are untested, as on the G3519.

## If you see this

| What you see | Do this |
|---|---|
| `error: UDIV(/ti/clockTree/divider.js) divideValue: ULPCLK is limited to below 40MHz. Frequency is currently 80MHz. Please increase UDIV for the given MCLK.` | Use `PLL_CLK2X_DIV` 4 with `UDIV` 2 for 80 MHz (FAQ, `logs/sysconfig-clock-errors.txt`) |
| `FAIL heartbeat period over 30 s` with a mean of 11.1 ms at 80 MHz | Build with this folder's `build.sh`; a hard-coded 32 MHz microsecond count is the cause (FAQ) |
| `FRL-E099 FAILED: RuntimeError: target halted` after `frl restore` | Read the flash again and compare with the backup before trusting either result (FAQ) |

The rest are in [FAQ.md](FAQ.md).

## Where these facts come from

Checked 2026-12-13 on one LP-MSPM0G3507 (probe serial `<probe serial>`), TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, CANopenNode v4.1 (`ac21407`). The OpenOCD and pyserial versions were not saved. Logs: `logs/run1.txt` to `run3.txt` (32 MHz), `logs/run-80mhz.txt`, `logs/size.txt`, `logs/sections.txt`, `logs/flash.txt`, `logs/restore.txt`; made later without a board: `logs/versions.txt`, `logs/preflight.txt`, `logs/objcopy-compare.txt`, `logs/cpuclk.txt`, `logs/sysconfig-clock-errors.txt`. Rows: `RESULTS-ROWS.csv`. Expectation: `EXPECTATION.txt`. Board facts: [`mspm0g3507/AGENTS.md`](../../mspm0g3507/AGENTS.md) and [`mspm0g3507/FAQ.md`](../../mspm0g3507/FAQ.md). Sibling: [`ports/canopennode/README.md`](../canopennode/README.md). Agent notes: [AGENTS.md](AGENTS.md).
