# Stream variables from a 50 kHz interrupt on the LAUNCHXL-F2800137 to a Mac

A small C library (`scope/scope.c`, 2.55 kB of code) copies named variables out of an interrupt with one call per sample, and the main loop sends them as CRC-checked binary frames over the probe's serial port at 921,600 baud. One channel streams at 39.4k samples a second for 60 s with nothing lost (the highest rate tried, in 3 percent steps). The call costs 11 counts (0.09 microseconds) when it only counts down a decimation and 94 counts (0.8 microseconds) when it stores a sample. A counter ramp in the stream had 0 missing and 0 repeated samples in every clean run.

Terms: [vocab](../../docs/vocab.md), the [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md). A **count** is one 120 MHz clock cycle (8.33 ns). **Decimation** D stores one sample in every D interrupts. The **ring buffer** is the RAM queue between the interrupt and the main loop. The **critical section** is a short interrupt-off region around ring updates. **SCI-A** is the chip's serial port wired to the probe. A **RAM image** runs from RAM and writes nothing to flash. 1 kB = 1,024 bytes; words are 16 bits.

## The proof numbers

Measured on 2026-12-14 (rates) and 2026-12-19 (call costs, triggered captures, and the 1-channel rate again after a change to the trigger) on one LAUNCHXL-F2800137, RAM image, cl2000 25.11.1.LTS at `--opt_level=2`, Mac host. `EXPECTATION.txt` and `EXPECTATION-PRETRIGGER.txt` were written before the runs. Every row, run count and log, and the host test, is in [RESULTS.md](RESULTS.md).

| What | Result | Log |
|---|---|---|
| Skipping call (counts down the decimation) | 11 counts, always | `logs/pretrigger-cost-run1-summary.txt` to `-run3` |
| Storing call, 1 / 2 / 4 / 8 channels | 94 / 107 / 146 / 224 counts, 3 runs | same |
| Triggered capture, 64 samples before and 192 after | all 865 captures of 3 runs hold exactly 64 before, the trigger sample and 192 after; 278 to 295 captures in 5 s | `logs/trigger-capture-pretrigger.txt` |
| Highest rate tried with 0 lost, in 3 percent steps (not a proven maximum), 3 runs of 60 s | 1 channel 39.4k samples a second; 2 channels 19,822; 4 channels 8,174; 8 channels 3,694 | `logs/rate-n1-summary.txt` and `-n2`, `-n4`, `-n8` |
| Counter ramp on the Mac | 0 missing, 0 repeated, 0 other in all 65 clean runs | every `confirm` block |

Past the clean rate the ring fills and the interrupt drops and counts samples (`drops` in every frame header). At 1.5 times the clean rate 30.7 / 30.5 / 32.2 / 31.7 percent of samples were lost, and at 1.1 times 5.1 / 5.0 / 7.5 / 6.9 percent; no frame was lost and no CRC failed. The 1-channel log at 1.1 times has 2 runs: run 3 stops at its header, was not re-measured, and that log shows neither a result nor a fault for it. At 50 kHz the call takes 1.3 percent of the CPU for 1 channel at decimation 4 and 0.9 percent for 8 channels at decimation 20.

## What you get

- **`scope/scope.h` and `scope/scope.c`**: no board code inside. The interrupt calls `scope_sample(&s)`; the main loop calls `scope_drain(&s)`. Up to 8 channels of 16-bit or 32-bit integers or floats, decimation, free run, and a level trigger with the set number of pre-trigger samples. The frame layout is in `scope/scope.h`.
- **Two functions the board supplies**: `scope_uart_write` (never blocks) and `scope_cs_enter` / `scope_cs_exit`. `board/main.c` shows both, with a 50 kHz ePWM1 interrupt that makes five test signals.
- **`host/scope_read.py`**: reads the port, counts lost frames, bad CRCs, drops and ramp errors, writes CSV.

## Run it

You need CCStudio 21.0.1, cl2000 25.11.1.LTS, C2000Ware 26.02.00.00 and one LAUNCHXL-F2800137 (`logs/tool-versions.txt`). Run from `ports/stream-scope-f2800137`. Set `FRL_C2000WARE` and `FRL_C2000_CGT` if the tools are elsewhere.

1. Host test, no board: `python3 host/test_codec.py`. You should see `Ran 9 tests ... OK`.
2. Packages: `python3 -m venv venv && venv/bin/pip install pyserial`, then `PY=$PWD/venv/bin/python`.
3. Back up the flash: `python3 ../../tools/frl/frl.py backup --board f2800137 --probe <probe serial>`. You should see `read twice, identical`. Keep the sha256 it prints.
4. Build: `bash build.sh`. You should see `ram_used_words=13443` and `flash_used_words=0`.
5. Load into RAM and start: `PROBE=<probe serial> bash load.sh`. You should see `firmware running`. Nothing is written to flash. The board runs this RAM image until the next reset. Step 9 resets it, and the flash image runs again.
6. Stream: `$PY host/scope_read.py /dev/cu.usbmodem<probe serial>1 --start 4 2 --seconds 10 --check-ramp 0 --csv logs/mine.csv --stats`. You should see `lost 0`, `bad-crc 0` and `ramp ch0 step 4: missing 0 repeated 0`.
7. Triggered capture: `$PY host/scope_read.py /dev/cu.usbmodem<probe serial>1 --arm 1 2 --seconds 5 --csv logs/trig.csv`. The example triggers on channel 1 (the sine, rising through 0), 64 samples before and 192 after. You should see `lost 0`, `bad-crc 0` and a `captures` count of about 278 to 295 (`logs/trigger-capture-pretrigger.txt`). The CSV has one row per sample; `from_trigger` is 0 at the trigger sample. Each capture has 257 rows: 64 before, the trigger sample and 192 after. The library starts the level test only after the 64 pre-trigger samples have been stored since the last capture, so `python3 host/trigger_lengths.py logs/trig.csv` prints `samples before the trigger 64 to 64`.
8. Every measurement of this page: `PROBE=<probe serial> PY=$PY bash run_all.sh`; it prints `done` (duration not timed). Then `python3 host/summarize.py logs` writes `*-summary.txt`.
9. Check the flash is untouched: run step 3 again. You should see `read twice, identical` and the same sha256 as the first backup (`151767ad795d0c73`, 256 kB here, `logs/readback-after.txt`). Equal hashes mean nothing was written to flash. 

## Use the library in your own interrupt

```c
static scope_t sc; static uint16_t ring[4096], tx[256];
extern volatile int16_t  iq;        /* any 16-bit variable */
extern volatile uint32_t angle;     /* or a 32-bit one */

scope_init(&sc, ring, 4096, tx, 256);
scope_add(&sc, &iq, SCOPE_T_S16);
scope_add(&sc, &angle, SCOPE_T_U32);
scope_start(&sc, 4);                /* one sample in 4 interrupts */

__interrupt void fastISR(void) { /* ...control code... */ scope_sample(&sc); }
for (;;) { scope_drain(&sc); }      /* main loop */
```

`ring` is in words: one per 16-bit channel and two per 32-bit channel or float. Size it for the longest main-loop pause: at 1 channel and 12.5k samples a second, 8.2k words hold 0.66 s.

## Limits on this chip

16-bit `char`, the aliasing build flag, reply-array size and command replies under overload are in `RESULTS.md`. One rule for speed: keep the fields the interrupt uses in the first 64 words of the struct. That saved about 6 counts (103 to 97 for 1 channel, `logs/first-layout/`; it reads 94 since the trigger change).

## What this does not show

- Nothing on a real signal: the example channels are made in software.
- The 2, 4 and 8 channel clean rates were measured before the trigger change and not repeated; the 1-channel rate was repeated and held (`logs/pretrigger-freerun60-summary.txt`).
- The clean rates are the highest tried, in 3 percent steps; the next step up lost samples (`RESULTS.md`). Why the clean rate sits at 90 to 93 percent of the calculated line bound (from the 937,500 baud in `RESULTS.md`) is not known.
- Code in flash, a second SCI port, other baud rates, Linux, Windows, a second board.
- Misses against `EXPECTATION.txt` (store cost, clean rates 5 to 8 percent low, decimations 7 and 14 against 6 and 13) have no measured cause; see `RESULTS.md`.

## FAQ

**The storing call costs more than expected.** Cause not measured. It is 94 counts for 1 channel and 224 for 8, against 25 to 45 and 90 to 160 expected (`logs/pretrigger-cost-run1-summary.txt`).

**Samples are dropped.** Lower the sample rate or raise the decimation until `drops` in the frame header stays 0.

**`tools/preflight_image.py` refuses the image** with `ELF entry point 0x0000b0b6 is outside this chip's flash` (`logs/preflight.txt`). Its checks are for flash images; this one goes to RAM. Step 9 shows the flash was untouched.

**`skipped-bytes` is not 0 in a clean run.** It reads up to 252 with 0 lost frames; cause not measured.

## Where these facts come from

Mac with macOS 26.5.1, one LAUNCHXL-F2800137 with its XDS110 probe. Data: `RESULTS-ROWS.csv`, `PORT-ENTRY.json`, `BOARD-DOC-LINES.md`. Reused from `ports/bode-c2000/`: SCI-A set-up, `board/ram_lnk.cmd`, `host/ccxml.js`, `host/load.js`, `load.sh`, `readback.sh`. No upstream code; C2000Ware 26.02.00.00 driverlib and device files are used from your own install and are not copied here.

Next: copy the example above into your interrupt and time your own cost with CPU timer 2 (`host/bench.py` shows how).
