# nanopb on the LP-EM-CC2755P10: passes, 3 runs

Yes. nanopb 0.4.9.3 runs on the LP-EM-CC2755P10 with no nanopb file edited. The board decodes a length-prefixed Protocol Buffers command from the Mac, acts on it and replies with an encoded report. It passed all 3 runs of the same host test the LP-MSPM0L1306 passed, with 0 failed checks: 12,200, 12,182 and 12,244 checks per run (1,000 valid messages and 200 malformed frames each, seeds 1 to 3). The whole image is 18.9 kB of flash and 3.3 kB of RAM, and a command decodes in a median 3.5k cycles (0.037 ms at 96 MHz). The program uses no radio.

Terms: [vocab](../../../../docs/vocab.md). 1 kB = 1,024 bytes; exact byte counts are in `RESULTS-ROWS-cc2755p10-2026-12-08.csv`.

Build (`bash boards/cc2755p10/build.sh`, no board needed; SimpleLink Low Power F3 SDK 9.21.00.36 LTS, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3): the same nanopb 0.4.9.3 files and the same generated `sensor.pb.[ch]` as the LP-MSPM0L1306 build. `main.c` here is that build's application with the board layer changed: TI Drivers UART2 on the XDS110 backchannel at 921,600 baud, GPIO for the red LED on DIO16, the DWT cycle counter for cycles and for milliseconds, no temperature read. The linker file is the SDK's with the stack at 1 kB and the heap at 0 (no malloc is linked). `host/nanopb_test_cc2755p10.py` is the L1306 test without the temperature read. Run it from a Python virtual environment with `protobuf`, `grpcio-tools` and `pyserial`:

```
python3 host/nanopb_test_cc2755p10.py --port <backchannel port> --seed 1
```

The image goes on with `frl flash --board cc2755p10 --image out/cc2755p10/nanopb.out`. This chip's write erases the whole chip first, including the boot configuration, so take `frl backup` before the first write; the image carries its own CCFG and SCFG, so the debug port stays open.

| What | Number | Method |
|---|---|---|
| Flash, whole image | 18.9 kB | linker map, `-Oz`, includes the TI Drivers, start-up and C library |
| Flash, nanopb runtime | 6.4 kB | decoder with common code 4.3 kB, encoder 2.1 kB (L1306: 7.2 kB) |
| Flash, generated tables, application | 328 B, 946 B | linker map |
| RAM, whole image | 3.3 kB | linker map, includes the 1 kB stack reservation |
| Worst stack | 680 B of 1 kB | stack painted with 0xA5, read back after full-size messages and every kind of malformed frame; same in all 3 runs (L1306: 720 B) |
| Decode of one command | median 3.5k cycles (0.037 ms at 96 MHz), worst of 3,000 messages 10,675 | DWT cycle count around `pb_decode`; commands of 2 to 70 bytes; 2-byte commands about 2.8k cycles, 61 to 70 bytes about 10,600 |
| Encode of one report | median 9.2k cycles (0.095 ms), worst 13,942 | DWT cycle count around `pb_encode`; reports of 10 to 95 bytes (the cycles come back in the next reply) |
| Round trip, host side | median 29.8 ms | includes the Mac's USB serial latency; not a board number |

Medians of the three runs' medians; the run medians for decode were 3,514, 3,497 and 3,509, for encode 9,154, 9,022 and 9,189. The cycle counts include a few cycles of the counter read itself. The 96 MHz CPU clock is the configured value; the board's clock was not compared with the Mac's, so no clock row is claimed.

Logs: `logs/cc2755p10-run1.txt`, `-run2.txt`, `-run3.txt` (and the `.json` of each), `logs/cc2755p10-flash-2026-12-08d.txt` (the write of the image that ran), `logs/cc2755p10-restore.txt`, `logs/cc2755p10-size-split.txt`, `logs/cc2755p10-size.txt`, `logs/cc2755p10-backup.txt`. Expectation, written before the first link, with the measured numbers added below it: `boards/cc2755p10/EXPECTATION.txt`. Expected against measured: flash came in about 1 kB under the predicted range, RAM, stack and both cycle counts inside it (decode at its bottom edge), and the pass counts were two inside and one 44 checks above the predicted range.

## What went wrong on the way

Three things, in order.

- **The first write failed.** `frl flash` ended `FRL-E033 FAILED: DSLite could not write the board` after 20 s (`logs/cc2755p10-flash.txt`). A full read afterwards showed main flash, CCFG and SCFG identical to the backup, so the write had not erased anything. That attempt addressed the probe by a serial that was not the one the debug probe reported when the write ran (the same unit appeared under two serials that day). The same command with the probe's serial as `frl detect` listed it wrote the image in 8.8 s and read it back. This is the likely cause, not a proven one: the failed run's DSLite output was not kept.
- **The LED pin was never an output.** The first image ran, but every reply read back the LED pin as low, so the pin read-back checks failed. `GPIO_CFG_OUT_STD | GPIO_CFG_IN_NOPULL | GPIO_CFG_OUT_LOW` looks like "output with the input buffer on", but on the CC27xx TI Drivers `GPIO_CFG_IN_NOPULL` carries the flag that makes the pin an input, so the pin stayed an input and the LED never lit. `GPIO_CFG_OUT_STD` already turns the input buffer on, so the read-back works with `GPIO_CFG_OUT_STD | GPIO_CFG_OUT_LOW`. A first guess (that the read returned a nonzero byte other than 1) changed nothing and was reverted. The test and its limits were not changed.
- **One run did not start.** In the first image's run 1 the host's first command got no reply and the script stopped. It did not repeat in the six runs after, and no cause was found.

The chip was erased and written three times (once for each image that ran). Afterwards `frl restore` put the backup back: the CCFG and SCFG matched the backup byte for byte, and main flash matched except sector 0xE6800, where the original firmware had written its own settings after it started (`logs/cc2755p10-restore.txt`).
