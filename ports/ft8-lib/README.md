# FT8 encoder and decoder (ft8_lib) on the LP-AM13E230 LaunchPad development kit

Yes, it runs, and it matches the Mac build. Three runs on the board decoded 4 of 4 recorded slots to the same lines as the Mac build of the same code (26 of 26 checks each run), at 33.7 kB of flash and 0.37 to 1.54 s per 15 s slot. Proof: `logs/host-run1.txt`, `logs/host-run2.txt`, `logs/host-run3.txt`. Rebuild: `ports/ft8-lib/build.sh` (below).

ft8_lib is a C implementation of the FT8 amateur-radio mode: a message encoder, and a decoder that finds signals in 15 seconds of audio and corrects them with an LDPC code. This port runs both on the LP-AM13E230 (Cortex-M33 with FPU, 200 MHz, 512 kB of flash, 128 kB of RAM). There is no radio and no audio input on the board: the host sends audio samples over the serial port and the chip decodes them. Result on 2026-12-05: 33.7 kB flash, 115.0 kB of 128 kB RAM, 1.98 ms per 160 ms symbol, 0.37 to 1.54 s per slot, the same 79 tones on 18 of 18 messages, in each of 3 runs. The chip decodes 25 of the 34 messages that upstream expects inside the 1,050 Hz band it keeps.

Upstream: kgoba/ft8_lib, commit `9fec6ca39886edbf96f4f5e71edc76da5074e871` (2025-08-24), MIT licence (`third-party/ft8_lib/LICENSE`, Copyright 2018 Karlis Goba). 1 kB = 1,024 bytes. Terms: a **slot** is one 15 s FT8 transmission window; a **symbol** is one of its 79 tones, 160 ms each; the **waterfall** is the table of signal strength by time and frequency that the decoder searches. **LDPC** is the error-correcting code FT8 uses, **WSJT-X** is the reference FT8 program, **DWT** is the Cortex-M33 cycle counter, **DSLite** is TI's command-line flash tool, and to **decimate** is to low-pass and drop samples to lower the sample rate.

## What is here

| Path | What |
|---|---|
| `board/ft8_run.c`, `ft8_run.h` | One runner around the library (monitor, candidate search, LDPC decode, encode). The same file is built for the chip and for the Mac. |
| `board/main.c`, `board/ft8.syscfg` | Chip side: 2 Mbaud UART command loop, cycle counter, SysConfig for clock, UART and LED. |
| `build.sh`, `flash.sh` | Build the image (build only); flash it with DSLite. |
| `host/ft8_host.py`, `run3.sh` | The proof: drives the board, builds the Mac reference, compares, prints pass counts. |
| `host/ft8_ref.c`, `build_ref.sh` | The Mac reference build of the same runner. |
| `host/sweep.py` | Mac-only comparison of reduced configurations over all 60 upstream slots. |
| `logs/` | `host-run1..3.txt`, `size.txt`, `sweep-mac.txt`, `preflight.txt`. |
| `EXPECTATION.txt`, `RESULTS-ROWS.csv` | Expectation written before the first measurement; result rows. |

Upstream's test recordings are used for four slots only, in `third-party/ft8_lib/test/wav/`: `191111_110130`, `191111_110615`, `websdr_test5` and `20m_busy/test_01` (each a 12 kHz, 15 s mono wav with its expected list). If that folder holds only the expected lists, run `ports/ft8-lib/fetch_wavs.sh` first: it fetches the four recordings from upstream at the commit above. The other 56 were removed from the copy in this repository; the sweep above ran on a fresh clone of the same commit.

## Build, flash, run

```bash
ports/ft8-lib/build.sh                      # TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, AM13E2x SDK 26.01.00.03; writes out-ft8/ft8.out
python3 tools/preflight_image.py am13e230 out-ft8/ft8.out --map out-ft8/ft8.map
ports/ft8-lib/flash.sh out-ft8/ft8.out <probe serial>
ports/ft8-lib/host/run3.sh <probe serial> <scratch folder> <python with pyserial and numpy>
```

A good run ends with `RESULT run1 passed=26 failed=0`. `flash.sh` reads `am13e230/AM13E23019_<probe serial>.ccxml`, so copy the existing `.ccxml` there and change the serial for your probe. The script writes the image, verifies it and starts it; the flash is rewritten. `ft8_host.py` opens `/dev/cu.usbmodem<probe serial>1` at 2 Mbaud; there is no port option.

The host scripts need pyserial and numpy (`pip install pyserial numpy` in a virtual environment; see the pyserial entry in [`am243x/FAQ.md`](../../am243x/FAQ.md)).

`flash.sh` ends with `Failed: Target is not halted` after `Program verification successful`; that is harmless here (see below). Back the board up first (`am13e230/AGENTS.md`).

## Why a reduced configuration, and the memory arithmetic

The library's waterfall is `uint8 [blocks][time_osr][freq_osr][bins]`, where `blocks` is 93 (15 s over 160 ms), a bin is 6.25 Hz (the tone spacing, `bins = band in Hz x 0.16`), and the two oversampling numbers subdivide time and frequency. Upstream's demo uses the whole 200 to 3,000 Hz band at 2 x 2: 93 x 2 x 2 x 449 = **163.1 kB**, more than the chip's 128 kB.

The monitor's FFT size is `sample rate x 0.16 s x freq_osr`. At the demo's 12 kHz that is a 3,840-point FFT, with a window, a frame and tables of about 90 kB on top of the waterfall. So the host first decimates the recording to 4k samples a second (a low-pass at 1,960 Hz, then every third sample, rounded to 16 bits). One symbol is then 640 samples and the FFT 1,280 points. Pocket FT8 on a Teensy 3.6 does the same thing with a 3,200 Hz audio rate and a 2,048-point FFT (see the comparison below).

The image keeps the band 800 to 1,850 Hz (bins 128 to 296, 169 bins, so signals whose eight tones lie wholly between 800 and 1,850 Hz) at 2 x 2:

| Item | Bytes |
|---|---|
| Waterfall 93 x 2 x 2 x 169 | 62,868 |
| FFT window, 1,280 floats | 5,120 |
| Last analysis frame, 1,280 floats | 5,120 |
| KISS FFT tables for 1,280 real points | 13,088 |
| Heap needed | 86,196 |
| Heap set (in the 96 kB data RAM; 90,112) | 90,112 |
| Data, bss and stack (in the 32 kB code-bus RAM) | 27,597, of which 16,384 stack |

`build.sh` puts the heap in the 96 kB data RAM and the stack, data and bss in the 32 kB code-bus RAM, the split the MLPerf Tiny port uses. Per-block scratch (1,280 floats in, 641 complex out) lives on the stack. A wider band does not fit at 2 x 2: 200 more Hz is 11.6 kB more waterfall, over the heap. Time and frequency oversampling at 2 x 1 or 1 x 2 halve the waterfall (30.7 kB for this band) and lose decodes (see the sweep).

## Results

Three runs of `host/ft8_host.py`, each `passed=26 failed=0` (`logs/host-run1..3.txt`): 18 encodes equal to the Mac build, 4 decodes whose message set equals the Mac build's, 4 decodes that produced messages. In every slot the board's lines (frequency, time, sync score and text) are identical to the Mac build's, not just the text.

| Slot (12 kHz recording) | In band: decoded of expected | Expected in all | Candidates | Search ms | Decode ms |
|---|---|---|---|---|---|
| 191111_110130 | 2 of 2 | 5 | 22 | 102 | 266 |
| 191111_110615 | 7 of 9 | 22 | 98 | 102 | 1,183 |
| 20m_busy/test_01 | 9 of 12 | 24 | 121 | 102 | 1,441 |
| websdr_test5 | 7 of 11 | 27 | 84 | 102 | 986 |

Misses, by slot, frequency and expected text: 110615: 1049 Hz `CQ UB3AQS KO85 EU Russia`, 1201 Hz `G1XJM HA7JIV JN97`. test_01: 1158 Hz `CQ HA1BF JN86`, 1285 Hz `MM0IMC 4U1A -06`, 1345 Hz `CQ 4U1A JN88`. websdr_test5: 1028 Hz `LZ2KV SV8LMQ 73`, 1218 Hz `OZ0JD SM5NAS R-08`, 1503 Hz `CQ DO1RPK JO32 Germany`, 1766 Hz `ON6OM DL8FBD 73`. test_01 also decodes `JO1COV PA0CAH JO21` at 1,615.6 Hz, which upstream's list does not hold. Upstream's expected lists come from WSJT-X, the reference decoder, which finds more weak signals than this library does even at full settings; the Mac sweep below puts a number on that.

Timing (the board's DWT cycle counter at 200 MHz, read around each call, not through the USB link):

- **Per-block step** (two 1,280-point real FFTs and the magnitude scan for one symbol of audio): 1.98 ms, the same for all 372 blocks in a run. The step takes 1.98 ms of each 160 ms, so live audio would keep up with about 81 times the time it needs. This counts the step alone; a real receiver also spends time moving samples in, which no audio input here measured.
- **Candidate search:** 102 ms, the same for every slot (it scans the whole waterfall).
- **LDPC decode of the candidates:** 266 to 1,441 ms, rising with the number of candidates (22 to 121).
- **One slot, search plus decode after the last block:** 0.37 to 1.54 s of the 15 s slot.
- **Encode:** 129 us on average for text to 79 tones.
- **Clock:** the cycle counter against the host clock over 10 s: +0.016, -0.003 and -0.003 percent in the three runs, inside the 0.1 percent limit.

Mac sweep over all 60 upstream slots (`logs/sweep-mac.txt`, Mac build only):

| Band (Hz) | Oversampling (time x freq) | FFT points | Waterfall bytes | Decoded of expected in band | Decoded, not in upstream's list |
|---|---|---|---|---|---|
| 800 to 1,850 (this image, 4 kHz audio) | 2 x 2 | 1,280 | 62,868 | 395 of 572 (69 percent) | 12 |
| 800 to 1,850 | 2 x 1 | 640 | 31,434 | 335 of 572 | 3 |
| 800 to 1,850 | 1 x 2 | 1,280 | 31,434 | 334 of 572 | 8 |
| 600 to 1,900 | 2 x 1 | 640 | 38,874 | 408 of 696 | 3 |
| 200 to 3,000 (upstream demo settings, 12 kHz audio) | 2 x 2 | 3,840 | 167,028 | 942 of 1,298 (73 percent) | 27 |

The reduced image gives up four points of recall (69 against 73 percent) for two fifths of the waterfall; most of the gap to WSJT-X's list is the library's, not the reduction's.

## The line

Vendor example: no FT8 code was found in the AM13E2x SDK 26.01.00.03. What existed: an MIT library written for microcontrollers, whose demo targets a PC (a 15 s float buffer, the whole audio band, 163.1 kB of waterfall). What was done: kept the library unchanged, wrote one runner (`board/ft8_run.c`) that keeps its demo's thresholds (minimum sync score 10, 140 candidates, 25 LDPC iterations), shrank the stream to fit RAM (4 kHz audio, 800 to 1,850 Hz), and fed it block by block over a UART. Problems on the chip: none in the code; DSLite prints `Failed: Target is not halted` after a good flash (below). Verdict: it runs, exactly as the Mac build does, and it keeps up with live audio by a large margin; it cannot hold the whole band in this chip's RAM at the library's default oversampling.

## Changes to the library and the checks

- Library source: no line changed. The build passes `-D"LOG_PRINTF(...)=((void)0)"` (a hook the library offers) so its `fprintf` log lines compile away, and `-DHAVE_STPCPY`.
- Removed from the copy in `third-party/ft8_lib/`: 56 of upstream's 60 test recordings (see above). Nothing else.
- The monitor's `monitor_reset()` does not clear its last analysis frame (upstream's demo is a live loop, so the tail of one slot flows into the next). The runner clears it at the start of each slot so that every slot starts from silence, as a one-shot file decode does; the callsign table is cleared at slot start too. Both are in `ft8_run.c`.
- The Mac reference is built with the same band as the image (800 to 1,850 Hz): the defaults in `ft8_run.c` equal the image's and `run3.sh` builds the Mac side the same way.
- Upstream's expected lists carry a region and country that WSJT-X appends to some CQ lines (`CQ R7IW LN35 EU Russia`); a decode matches an expected line when it is identical, or is the expected text without up to three trailing words on a `CQ` line (`same_message` in `host/ft8common.py`). The board-versus-Mac check is not loosened: it compares the whole message set, and the log also compares frequency, time and score.

## Comparison with a published microcontroller decoder

- **Pocket FT8** (Teensy 3.6, Cortex-M4F), built on this same library: audio at 6.4k samples a second processed at 3,200 Hz, a 2,048-point FFT with 3.125 Hz bins (project manual, oz1bxm.dk/notes/Project Manual_1.0.pdf). The manual gives no decode time. Our 4,000 Hz stream and 1,280-point FFT are the same idea with a smaller transform, bought with the narrow band.
- **STM32F746 (Cortex-M7, 216 MHz) FT8 receiver** (hamskey.com, 2019-05-18, "FT8 (Wsjt-x 2.0) protocol decoding in Cortex-M for experiment"): the author reports decoding delayed "about 2 seconds" behind WSJT-X 2.0, with no RAM or flash figure. Different code, full band, different measuring point; this port's 0.37 to 1.54 s is for a 1,050 Hz band, so the two are the same order of magnitude and not a like-for-like race.

## Limits

- Band 800 to 1,850 Hz only; messages outside it are not seen. Recall inside the band is below WSJT-X's (see the sweep).
- The audio is decimated by the host script. The chip never sees 12 kHz samples, and no audio input, ADC or radio was used.
- Four slots on the chip; the 60-slot sweep ran on the Mac build only.
- Float rounding on the chip and the Mac could differ by one step in rare cases; it did not in 4 slots.
- The callsign table is cleared per slot, so hashed callsigns (`<...>`) resolve only within one slot.
- The stack (16.0 kB) was sized by estimate; its high-water mark was not measured.

## What the board holds

The LP-AM13E230 holds this FT8 image (`ft8.out`, 33.7 kB) afterwards. Restore the board from the read-back backup you took before flashing with `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`, or, if that fails, with DSLite from a hex made out of `main-flash.bin` (see the "Restore" entry in `am13e230/FAQ.md`).

## If it does not work

**`Failed: Target is not halted` appears at the end of a DSLite flash. Did the flash fail?** No. The line comes after `Program verification successful`: DSLite tries one more step after the program has started. The image is written and verified.

**`flash.sh` cannot find `AM13E23019_<serial>.ccxml`.** Cause: the script builds the file name from the probe serial you pass, and only the lab's own file is in `am13e230/`. Fix: copy that file and change the serial.

**`host/ft8_host.py` cannot open the serial port.** Cause: it looks for `/dev/cu.usbmodem<probe serial>1` and has no port option. Fix: check the probe serial you passed, and that no other program holds the port.

**The wav files under `third-party/ft8_lib/test/wav/` are missing.** Cause: only the expected lists are in this repository. Fix: run `ports/ft8-lib/fetch_wavs.sh`, which fetches the four recordings from upstream at the pinned commit.

**The build does not fit in RAM after you widen the band.** Cause: 200 more Hz is 11.6 kB more waterfall, over the heap. Fix: narrow the band, or use 2 x 1 or 1 x 2 oversampling (half the waterfall, fewer decodes; see the sweep).
