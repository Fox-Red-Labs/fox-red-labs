# CANopenNode on the LP-AM13E230: does it run on the CAN FD controller?

Yes, in internal loopback: CANopenNode v4.1 (Apache-2.0, commit `ac21407`, in `third-party/canopennode`) runs on the LP-AM13E230 development kit's CAN FD controller (MCAN0) with no CANopenNode file edited, and the host script from the LP-MSPM0G3519 port passed 21 of 21 checks in each of 3 runs. The image is 36.6 kB of flash and 15.8 kB of RAM, about a fourteenth of the chip's 512 kB flash and an eighth of its 128 kB RAM (`logs/sections.txt`). The node talks to itself; it was never on a real bus: no transceiver traffic, no second node. The driver is this folder's own `board/CO_driver.c`: the AM13 DriverLib offers the same MCAN calls as the MSPM0 one, but the generated header, the interrupt-source names, the handler name and the CAN clock differ.

```text
ok   1,000 SDO expedited write+read pairs (u8, u16, u32), every value compared: 1000 of 1000 pairs match (2000 transfers)
ok   segmented SDO, 200 byte object written and read back, byte for byte: write 15007 us, read 14955 us
ok   read of missing object 0x5555 aborts with 0x06020000: ABORT 5555 00 code=06020000 us=502
ok   TPDO count at 50 ms for 10 s on the Mac clock: 200 TPDOs in 10 s, expected 200, counter values 1..200 consecutive; board clock period 50.00 ms
CANOPEN CHECK: PASS  (21 checks passed, 0 failed)       (logs/run1.txt, run2.txt, run3.txt)
```

Contents: [The board](#the-board), [Ten-minute path](#ten-minute-path), [One-command build](#one-command-build), [What was measured](#what-was-measured), [Limits](#limits), [If you see this](#if-you-see-this). How this port differs from the G3519 port is in [AGENTS.md](AGENTS.md).

Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md), [AGENTS.md](AGENTS.md). **CANopen** is a higher-layer protocol on CAN. **SDO** reads and writes entries of a device's object dictionary (the table of its settings and values). **TPDO** is a process-data frame a device sends by itself. **NMT** is the network state control (start, stop). **MCAN** is the CAN FD controller block on the chip. **Internal loopback** is an MCAN test mode where the controller receives its own frames and the pins are not used. `<probe serial>` is the serial number of your debug probe; `python3 tools/frl/frl.py detect` lists it. 1 kB = 1,024 bytes. Checked 2026-12-13 on a Mac. Tool versions are in `logs/versions.txt` (TI Arm Clang 5.1.1.LTS, AM13E2x SDK 26.01.00.03, SysConfig 1.28.0, UniFlash 9.6.0, pyserial 3.5); that file was taken after the runs from what is installed, not at run time. This is a sibling of the [LP-MSPM0G3519 port](../canopennode/README.md) and the [LP-MSPM0G3507 port](../canopennode-g3507/README.md); read the first for the stack's design.

## The board

| Part | Fact | Read from |
|---|---|---|
| Chip | AM13E23019, Arm Cortex-M33 with FPU, 200 MHz from the 25 MHz crystal through the system PLL, 512 kB flash, 128 kB RAM (96 kB data RAM and 32 kB code-bus RAM) | `am13e230/README.md`, `logs/sections.txt` (FLASH_BANK0 and FLASH_BANK1 0x40000 bytes each, RAM_S 0x18000, RAM_C 0x8000), `board/canopen.syscfg` (PLL set for 200 MHz) |
| CAN | One MCAN block (MCAN0), TX on PA12 and RX on PA11 as in the SDK's `mcan_loopback` example; kernel clock 100 MHz from the system PLL | `board/canopen.syscfg`; the frame rates in `logs/run1.txt` match a 100 MHz clock |
| Serial | UC4 on PA0 (TX) and PA1 (RX) through the probe, 115200 baud; the port ending in 1 | `board/canopen.syscfg`, `logs/run1.txt` |
| CAN transceiver | The board has a CAN-FD transceiver (`am13e230/AGENTS.md`). Whether PA11 and PA12 reach it was not checked, and internal loopback does not use the pins | not tested |

## Ten-minute path

1. In a terminal at the repository root, build (about 5 s; `logs/rebuild-time.txt` is a timed rebuild, the flashed build's own time was not saved) and check the image:

   ```bash
   bash ports/canopennode-am13/build.sh
   python3 tools/preflight_image.py am13e230 ports/canopennode-am13/out/canopen.out --map ports/canopennode-am13/out/canopen.map
   ```

   You should see `am13e230 canopennode opt=-Os flash_used=37432 ram_s_used=16145 ram_c_used=64` and `SAFE: no check fired` (`logs/size.txt`, `logs/preflight.txt`).
2. Back up the board and write the image (main flash only; the backup is the way back). `flash.sh` makes the probe's connection file itself from `am13e230/tools/ccxml.template`, so there is nothing to create first:

   ```bash
   python3 tools/frl/frl.py backup --board am13e230 --probe <probe serial>
   bash ports/canopennode-am13/flash.sh ports/canopennode-am13/out/canopen.out <probe serial>
   ```

   You should see `Program verification successful`, then `Failed: Target is not halted` (harmless, see the FAQ; `logs/flash.txt`).
3. Run the checks from the G3519 port's host script. `run.sh` resets the board through the probe, then runs the script, which holds the port open and reboots the board itself (the run time was not saved; the script waits 30 s for heartbeats and 10 s for process data, plus the 3,000-frame tests):

   ```bash
   python3 -m venv venv && venv/bin/pip install pyserial
   bash ports/canopennode-am13/run.sh <probe serial> venv/bin/python3 run1.txt
   ```

   You should see `CANOPEN CHECK: PASS  (21 checks passed, 0 failed)` as the last line of `run1.txt`.
4. To put the board back: `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`, then read the flash again with `frl backup` and compare the sha256 of `main-flash.bin` with the first backup (see the restore row under "If you see this").

## One-command build

`bash ports/canopennode-am13/build.sh` builds `out/canopen.out` (about 5 s in the timed rebuild). The script never touches a probe. It takes the dictionary (`OD.c`), `CO_driver_target.h` and `main.c` from `ports/canopennode/board/`; the SysConfig file, the MCAN driver (`CO_driver.c`) and a name shim (`ti_msp_dl_config.h`) are this chip's. It does not flash, and it does not test anything on a bus. `flash.sh` writes an image with DSLite; `run.sh` resets the board and runs the host script. The Mac needs the TI Arm Clang compiler, the AM13E2x SDK, SysConfig and UniFlash installed where `tools/frl/toolpath.py` finds them (versions in `logs/versions.txt`).

## What was measured

Level is measured for every row; the source is `RESULTS-ROWS.csv` (proposed rows; `data/results/` is not edited) and the log named.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Flash | 36.6 kB | linker map `FLASH_BANK0` used, `-Os`, 200 MHz build; 4.7 kB of it is libc stdio and host I/O code | measured | `logs/size.txt`, `logs/sections.txt` |
| RAM | 15.8 kB | linker map `RAM_S` used: 8.1 kB `.bss`, 1.7 kB `.data`, 4.0 kB heap the SDK linker file reserves, 2.0 kB stack; 64 bytes more in `RAM_C` | measured | `logs/size.txt`, `logs/sections.txt` |
| Checks | 21 of 21 in each of 3 runs | one flash, a probe reset before each run | measured | `logs/run1.txt`, `run2.txt`, `run3.txt` |
| Heartbeat period | 250.0, 250.1 and 249.9 ms mean on the Mac clock | 120 or 121 heartbeats over 30 s, producer set to 250 ms; board's own clock 250.0 ms in all 3 runs | measured | `logs/run1.txt`, `run2.txt`, `run3.txt` |
| SDO round trip, 4 byte read | 506 us mean (min 505, max 597 to 609) | board's microsecond counter, 1,000 per run, client and server in one loop, 3 runs agree | measured | `logs/run1.txt` |
| SDO round trip, 4 byte write | 509 us mean (min 505 to 508, max 601 to 613) | same | measured | `logs/run1.txt` |
| Segmented 200 byte read / write | 14.9 to 15.0 ms / 15.0 ms | one transfer, 29 segments, 3 runs | measured | `logs/run1.txt` |
| Frames a second, classic, 500 kbit/s | 4,193 | 3,000 back-to-back 8 byte frames, each returned and compared; identical in 3 runs | measured | `logs/run1.txt` |
| Frames a second, classic, 1 Mbit/s | 8,386 | same | measured | `logs/run1.txt` |
| CAN FD, 500 kbit/s arbitration, 2 / 4 / 5 / 10 Mbit/s data | 8,671 / 11,153 / 11,830 / 13,464 | same, 8 byte payload; 8 Mbit/s data is refused by the driver on a 100 MHz clock | measured | `logs/run1.txt` |
| CAN FD, 1 Mbit/s arbitration, 10 Mbit/s data | 23,660 | same | measured | `logs/run1.txt` |

`EXPECTATION.txt`, written before the build, expected 28 to 33.5 kB of flash and 10.8 to 11.5 kB of RAM (both missed, see below), 530 to 575 us for a read and 545 to 590 us for a write (missed: faster), 4,169 and 8,338 frames a second within 1 % (held), FD at 10 Mbit/s data 13,800 to 14,400 (missed: 13,464) and 21 of 21 checks (held). Its addendum gives each miss and what the numbers say about it. Loopback ignores the pins, so these numbers leave out transceiver and cable delay and say nothing about a real bus.

## Limits

- Internal loopback only. No bus, no second node, no termination and no bus timing were tested; the pins were not looked at with an instrument, and whether the board's transceiver is wired to PA11 and PA12 was not checked.
- The stack sends classic frames; CAN FD was exercised with raw frames from the console.
- One clock (200 MHz CPU, 100 MHz CAN clock) and one optimization (`-Os`).
- Receive and transmit paths on a real bus, error handling, bus-off recovery and sleep are untested, as on the other two boards.

## If you see this

| What you see | Do this |
|---|---|
| `error: use of undeclared identifier 'APP_MCAN_0_INT'` | The SysConfig output for this chip defines no such name, with the MCAN interrupt option off or on; use `MCAN0_INT_IRQn` (FAQ; `logs/build-error-repro.txt`) |
| `Program verification successful`, then `Failed: Target is not halted` | Harmless here; the image ran (FAQ) |
| `BENCH nom=500 data=8000 refused` | Not an error; the 100 MHz CAN clock cannot make 8 Mbit/s (FAQ) |
| `unexpected manufacturer ID in DID=0x00000000` or `Timeout waiting for flash command completion` from `frl restore` | Did not happen in this folder (`logs/restore.txt`); the DSLite route is in `../liquid-dsp/FAQ.md` (FAQ) |

The rest are in [FAQ.md](FAQ.md).

## Where these facts come from

Checked 2026-12-13 on one LP-AM13E230 and a Mac, CANopenNode v4.1 (`ac21407`). Logs: `logs/run1.txt` to `run3.txt`, `logs/size.txt`, `logs/sections.txt` (a summary of the linker map, which is not tracked), `logs/preflight.txt`, `logs/backup.txt`, `logs/flash.txt`, `logs/restore.txt`, `logs/restore-readback.txt`, and three made without a board afterwards: `logs/versions.txt`, `logs/rebuild-time.txt` (a rebuild, not the flashed build) and `logs/build-error-repro.txt`. Rows: `RESULTS-ROWS.csv`. Expectation: `EXPECTATION.txt`. Board facts: [`am13e230/AGENTS.md`](../../am13e230/AGENTS.md) and [`am13e230/FAQ.md`](../../am13e230/FAQ.md). Siblings: [`ports/canopennode/README.md`](../canopennode/README.md), [`ports/canopennode-g3507/README.md`](../canopennode-g3507/README.md). Agent notes: [AGENTS.md](AGENTS.md).
