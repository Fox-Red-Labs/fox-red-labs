# libcanard (Cyphal/CAN) with CAN FD on the LP-AM13E230

Works: libcanard 5.0 (MIT, unedited, the pinned copy in `third-party/libcanard`) sends and receives Cyphal/CAN transfers through the LP-AM13E230's CAN FD block (MCAN0) in internal loopback and passes all 100 self-checks. CAN FD moves a 300-octet transfer 5.65 times faster than classic CAN. Internal loopback only: see "What this does not show".

| What | Number | Source |
|---|---|---|
| Self-checks | 100 of 100 pass in each of 3 resets (49 classic CAN, 51 CAN FD); 184 of 184 compared lines equal the Mac's | `logs/run1.txt` to `logs/run3.txt`, `logs/compare-run1.txt` to `logs/compare-run3.txt` |
| Through the CAN block | 86 of 100 checks, 0 frames lost, every frame back with the same identifier, length, FD flag and BRS flag | `logs/run1.txt`, `LINKSUM` lines |
| One 64-octet FD frame | 197.5 us with BRS, 622.0 us without: 3.15 times faster | `BRSTIME` lines |
| 300 octets, CAN FD | 1,251 us, 5 frames of 64 octets | `TIME fd` lines |
| 300 octets, classic CAN | 7,069 us, 44 frames of 8 octets | `TIME classic` lines |
| Payload rate | about 240,000 octets a second with CAN FD, 42,400 classic | the two rows above |
| Flash and RAM | 45.6 kB flash (8.9 percent of 512 kB); 44.1 kB RAM including a 4 kB stack and 20.5 kB of block pools for the checks | `logs/size.txt`, `logs/size-objects.txt` |

Cycle counts, minimums and every other measurement are in [RESULTS.md](RESULTS.md) and `RESULTS-ROWS.csv`; the cause of the lost frames is in `diag/RESULT.md`.

Terms: [vocab](../../docs/vocab.md). **Cyphal/CAN** (and its older sibling DroneCAN) is a publish-subscribe protocol for drones and robots on a CAN bus; **libcanard** is its C library. **CAN FD** is CAN with up to 64 data octets per frame and a faster data phase that **BRS** (bit-rate switching) turns on. An **octet** is a byte; **DLC** is the frame's 4-bit length code. **MCAN** is the chip's CAN FD block; its **message RAM** holds the frames, and a **FIFO** is a first-in first-out queue. **Internal loopback** keeps the frames inside the chip. **SysConfig** is TI's pin tool, **SysTick** the core's 24-bit timer, **DSLite** the flasher in UniFlash, **NONMAIN** the boot configuration area. 1 kB = 1,024 bytes. Checked 2026-12-14 on macOS with TI Arm Clang 5.1.1.LTS, AM13E2x SDK 26.01.00.03, SysConfig 1.28.0, UniFlash 9.6.0, pyserial 3.5. Related: [ports/libcanard-c2000](../libcanard-c2000/README.md) (the same checks on a classic-CAN chip), [ports/canopennode-am13](../canopennode-am13/README.md).

## The board and the checks

No vendor example exists for this: the SDK's `mcan_loopback` examples send one frame, not a protocol stack. The port uses the SDK's MCAN driver calls and the MCAN set-up of `ports/canopennode-am13/board/CO_driver.c`, adds a frame link for libcanard on MCAN0, and runs the C2000 port's check list twice (classic limit, then FD limit) with FD-only checks added.

| Part | Fact | Read from |
|---|---|---|
| Chip | AM13E23019, Cortex-M33, 200 MHz core, 100 MHz CAN clock | `flash.sh`, `build.sh`, `logs/run1.txt` (`INFO board`) |
| CAN | MCAN0, internal loopback, 29-bit identifiers; 1 Mbit/s arbitration phase and 4 Mbit/s data phase, transmitter delay compensation offset 19 | `logs/run1.txt` (`INFO mcan`) |
| Pins | PA12 (TX) and PA11 (RX); console on UC4, PA0 and PA1, 115200 baud, the probe's port ending in 1 | `board/libcanard.syscfg` |
| Message RAM | 4 receive and 4 transmit FIFO elements of 72 bytes, one frame in flight | `board/main.c` |

`board/test_core.c` is one file for the Mac and the board. Three nodes (11, 22, 33) share one frame link; the expected frames come from the Cyphal/CAN rules written in the test, not from the library. It covers messages of 1 to 300 octets, services, anonymous transfers, filtering, transfer-ID timeout and wrap, bad frames, queue overflow, out of memory in each allocator, and in the FD pass lengths 8 to 63 padded with the right DLC and an FD node beside a classic node.

## Reader steps

Run these from `ports/libcanard-am13`. `<probe serial>` is your probe's serial number (`python3 ../../tools/frl/frl.py detect` prints it). Install the TI tools listed above in their usual folders (the compiler ships inside CCStudio 21.0.1); the scripts take `AM13_SDK`, `TICLANG`, `SYSCFG_PATH` and `DSLITE` to point elsewhere. `python3 ../../tools/frl/frl.py doctor --board am13e230` lists what is missing. Step 2 needs a C compiler (`cc`).

1. Build: `bash build.sh`. You should see `am13e230 libcanard opt=-Os flash_used=46664 ram_s_used=45094 ram_c_used=64 stack_bytes=4096`.
2. Run the same checks on the Mac: `bash host/build_host.sh logs/my-host-output.txt`. You should see `CANARD CHECK: PASS (100 checks passed, 0 failed)`.
3. Back up the flash: `python3 ../../tools/frl/frl.py backup --board am13e230 --probe <probe serial>`. You should see `OK: backed up` and a `Backup:` folder; note it for step 7.
4. Check the image: `python3 ../../tools/preflight_image.py am13e230 out/canard.out` (you should see `SAFE`). Write it: `bash flash.sh out/canard.out <probe serial>`. You should see `Program verification successful`; the `Failed: Target is not halted` line after it is DSLite's usual ending, and the image is running.
5. Capture one run: `python3 -m venv out/venv && out/venv/bin/pip install pyserial`, then `bash run.sh <probe serial> out/venv/bin/python3 logs/my-run1.txt`. The file holds a `CANARD CHECK: PASS (100 checks passed, 0 failed)` line and `BRSTIME` lines after it. The image waits for the byte `R`, then resets itself, so the script holds the port open for the whole boot.
6. Compare the board with the Mac: `python3 host/compare.py logs/my-host-output.txt logs/my-run1.txt`. You should see `184 equal, 0 different` and `FRM lines equal: True`.
7. Restore the board with DSLite: `bash restore_dslite.sh "<backup folder>" <probe serial>`. You should see two `MATCH` lines (main flash and NONMAIN).

Logs for each step: `logs/reader-steps-check.txt` (steps 1, 2, 6), `logs/backup.txt`, `logs/preflight.txt`, `logs/flash.txt`, `logs/run1.txt`, `logs/restore.txt`.

## What this does not show

- **A wire.** MCAN0 is in internal loopback: no frame reaches PA12, the board's CAN transceiver or a second node, and nothing was measured at the pins. That PA12 and PA11 are the transceiver's pins is taken from the SDK example, not verified ([am13e230/AGENTS.md](../../am13e230/AGENTS.md)).
- **A real bus.** Arbitration, acknowledgement by another node (loopback acknowledges its own frames), termination, cable and the 4 Mbit/s data phase through a transceiver were not tested; transmitter delay compensation 19 is untested against a real transceiver.

## FAQ

- Frames written to the last transmit elements never come back: the chip's message RAM is 1 kB, and 8 transmit plus 8 receive elements of 72 bytes need 1.1 kB. With 64-octet frames the last two elements lose frames (16 of 64 in `diag/logs/run1.txt`, `fifo-8-8-fd`); with 8-octet frames the last one does (3 of 24 in `logs/diag-tx-rx-8-8-elements.txt`, 0 of 24 with 4 and 4 in `logs/diag-tx-rx-4-4-elements.txt`). Keep the total at 14 elements or fewer (8 and 6 lost 0 of 64 in `diag/logs/run1.txt`); this port uses 4 and 4.

More problems for this board: [am13e230/FAQ.md](../../am13e230/FAQ.md).
