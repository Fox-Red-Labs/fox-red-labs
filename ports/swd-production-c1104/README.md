# Programming an MSPM0C1104 over SWD through the LaunchPad kit's on-board probe, with a halt rehearsed on a healthy board

Works through the LaunchPad kit's on-board probe; the halt for a chip that will not connect was rehearsed on a healthy board only. A Mac programs, verifies and starts an MSPM0C1104 over SWD in 0.58 to 0.60 s (3 cycles, one chip); reading all 16 kB back takes another 0.51 to 0.56 s. The halt-then-program step was rehearsed 3 times on a healthy board; no chip in a reset loop was used, no bare-wire jig or custom board was built. The C1104 has no ROM serial bootloader (board FAQ), so SWD is the only way to put a first image on a bare board.

```text
cycle 1: program+verify 0.59 s (ok), readback 0.51 s, cmp=True, blink=PASS
cycle 2: program+verify 0.58 s (ok), readback 0.56 s, cmp=True, blink=PASS
cycle 3: program+verify 0.60 s (ok), readback 0.53 s, cmp=True, blink=PASS
```

Terms: [vocab](../../docs/vocab.md). **SWD** is Arm's two-wire debug link. **nRST** is the chip's reset pin. **OpenOCD** is the open-source debugger program that drives the probe. **XDS110** is the LaunchPad kit's on-board probe. **MEM-AP** is the debug port's door to the chip's memory. **Power access port** is the debug port's side door that can hold the core in reset. **DHCSR** is the core's debug status register; bit 17 set means halted. **DFSR** is the fault status register; the value 8 means a vector catch. **Vector catch** halts the core at its first instruction after reset. **NONMAIN** is the configuration flash the boot ROM reads; nothing here writes it. 1 kB = 1,024 bytes. Board notes: [LP-MSPM0C1104 FAQ](../../mspm0c1104/FAQ.md).

Tested on macOS 26.5.1 with xPack OpenOCD 0.12.0+dev-02228, XDS110 firmware 3.0.0.43, MSPM0 SDK 2.11.00.07 and TI Arm Clang 4.0.4.LTS (`logs/tool-versions.txt`).

## Pins a custom board must bring out

| Signal | Chip pin | Note |
|---|---|---|
| SWDIO | PA19 | From the device data sheet |
| SWCLK | PA20 | From the device data sheet |
| nRST | PA1 / NRST | From the device data sheet |
| Power, ground | VDD, VSS | From the device data sheet |

The pins were not checked on a bare board here. Leave PA19 and PA20 alone in your program so the debug link stays up. If it is cut anyway, the way back is the halt below, or, when the halt does not hold, the factory reset in the board FAQ.

## Before you run: this overwrites flash

`run.sh` overwrites the chip's main flash with the blink image. It first saves a backup of main flash and NONMAIN and prints the backup folder. NONMAIN is read, never written. The restore is not automatic: keep the printed backup folder and, to get the earlier program back, run

```bash
python3 tools/frl/frl.py restore --probe <probe serial> <the backup folder printed by run.sh>
```

This ran after the cycles and the read-back hash matched the backup (`logs/backup-raw.txt`, `logs/restore-raw.txt`). The board FAQ explains why a backup comes first.

## One unit, start to finish

```bash
ports/swd-production-c1104/build.sh
PROBE=<probe serial> OCD=<xPack OpenOCD folder> ports/swd-production-c1104/run.sh
```

Each cycle is two OpenOCD calls and a pin check: halt, program, verify and start; then halt, read back and start. The script times both calls. Programming alone takes 0.58 to 0.60 s for the 424-byte blink, including attach, halt, write, verify and start (`logs/cycles-summary.txt`). The program write erases only the 1 kB sectors it touches: after the blink, 15,960 of the 16 kB read back were not part of the image and 4,339 of them were 0xFF (`logs/leftover-bytes.txt`), so a reused chip keeps whatever the old image left past the new one. This was not checked on a factory-fresh chip.

Reading all 16 kB took 0.51 to 0.56 s per call (`logs/cycles-summary.txt`); the dump itself ran at 132 to 151 KiB/s (`logs/cycle1-readback.log` to `logs/cycle3-readback.log`). After each cycle `tools/check/blink.py` saw PA22 toggle (`logs/cycle1-blink.log`: 7 changes in 16 samples).

Against `EXPECTATION.txt`, written before the first run: programming under 1.5 s was expected and took 0.58 to 0.60 s; the 16 kB read back was expected at 1 to 2 s and took 0.51 to 0.56 s.

## When the chip will not connect: halt first, then program

If you see `Could not find MEM-AP to control the core` while the chip's ID still reads, the cause is most likely a reset loop, not a locked chip (suspected, not established). Do not mass-erase; the C1104 ignores that command. Run

```bash
PROBE=<probe serial> OCD=<xPack OpenOCD folder> ports/swd-production-c1104/host/recover_program.sh <image.bin> <log prefix>
```

It holds the core through the power access port, sets a vector catch, releases the hold so the core stops at its first instruction, then programs with verify and starts the chip with an nRST pulse. The halt log ends `released: DHCSR 0x03030003 (bit 17 set = halted), DFSR 0x00000008 (8 = vector catch)`; the program log has `verified 424 bytes`.

It was rehearsed 3 times on a healthy board: DHCSR bit 17 set and the vector catch flag set each time, 1.03 to 1.11 s for the program step and 1.04 to 1.15 s for the halt (`logs/recover-times.txt`, `logs/recover1-halt.log`), and the pin check passed 3 of 3 (`logs/recover-checks.txt`). The rehearsal shows the sequence works on a running chip. It does not show the halt recovers a board. A real reset loop was recovered this way on 2026-10-19; on the 2026-10-24 loop the halt did not hold (about 72 retries) and a factory reset, which erases main flash, was needed; on two more loops on 2026-10-25 a factory reset was used and no halt attempt is logged ([board FAQ entry](../../mspm0c1104/FAQ.md#the-board-stopped-answering-after-a-ported-example-ran)).

Not explained:

- The halt and program calls run at 100 kHz adapter speed, against 2.5 MHz for the cycles. Halt plus program took 2.07 to 2.26 s over two calls, against about 1 s in one call expected. Whether the slower clock accounts for all of the difference was not tested.
- `logs/recover-checks.txt` shows DFSR `0x000` for the same three runs where the halt logs show `0x00000008`. The cause was not traced.

The board FAQ's recipe needed two changes with this OpenOCD: `dap create` takes `-chain-position`, and the XDS110 works through `interface/xds110.cfg`, so the CMSIS-DAP build the recipe asks for is not needed. The target file is `target/ti_mspm0.cfg`.

## What this does not show

The four wires run through the kit's on-board probe. A separate programmer on bare wires uses the same SWD signals and has not been tried. Power cycling a unit between steps and programming two chips in a row were not run. A next step is to try a real reset loop or a bare-wire jig.

## Files

`build.sh`, `run.sh`, `host/cycle.py`, `host/recover_program.sh`, `EXPECTATION.txt`, `logs/`, `RESULTS-ROWS.csv`. Image: the SDK's `gpio_toggle_output` example for this board, unchanged, 424 bytes of flash and 64 bytes of RAM (`logs/size.txt`). The image is under the SDK's license.
