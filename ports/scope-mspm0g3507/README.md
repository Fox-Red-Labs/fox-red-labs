# LP-MSPM0G3507 oscilloscope library: timer-paced capture at 2.5 Msps

On the LP-MSPM0G3507, 12-bit capture of ADC1 into RAM passed a sine-frequency check at 2.5 million samples per second (Msps) in all three runs. 3.2 to 4.0 Msps passed in some runs only; the data sheet's 4 Msps was reached, and passed, in run 2 only. The library (`scope/scope.c`, `scope/scope.h`, 816 of 816 host checks) triggers on an edge with a pre-trigger window and sends the buffer over USB serial in CRC-checked frames. The signal is the chip's own DAC read by ADC1 with no wire, so this is a self-test: nothing outside the chip was measured.

| What | Number | Level |
|---|---|---|
| Highest rate that passed in 3 of 3 runs | 2.5 Msps (12-bit, 2 ADC clocks of sample time) | measured |
| 3.17 to 3.33 Msps; 3.5 to 4.0 Msps | each passed 2 of 3 runs | measured |
| 2.79 to 2.85 Msps | never passed | measured |
| 10-bit and 8-bit | 2.0 Msps passed 3 of 3 | measured |
| Highest sine within 1 dB | 280, 260 and 260 kHz (see "Odd numbers") | measured |
| ENOB, 5 kHz sine at 500 ksps | median 8.94, 8.40, 7.73 bits (runs 1, 2, 3) | measured |
| UART, one 1,024-frame buffer | 2.2 kB in 27.49 ms in all runs; 79.0 of 90.0 kB/s | measured |
| Flash and RAM | 10.2 of 128 kB; 9.7 of 32 kB | measured |

Terms: [docs/vocab.md](../../docs/vocab.md), [LP-MSPM0G3507 FAQ](../../mspm0g3507/FAQ.md). **DAC**: the chip's digital-to-analog converter, here the signal source. **DMA**: the copy engine that fills a **ring** of 2,048 frames in RAM. **Trip**: one pass through the ring; the trip-timed rate is frames per second from 64 trips against SysTick, the CPU's 80 MHz counter. **ENOB**: effective number of bits after a sine fit. **SysConfig**: TI's pin and peripheral tool. **OpenOCD**: the programmer software that `frl`, the Fox Red Labs flash tool (`tools/frl/frl.py`), calls. 1 kB = 1,024 bytes; 1 count = one ADC step.

All three runs, every rate and each table are in [RESULTS.md](RESULTS.md); logs are `logs/run1.txt` to `logs/run3.txt` (`host/measure.py`, a chip reset before each), 2026-12-14, one board. A rate "passed" when a 100 kHz DAC sine fitted over 256 frames came out within 0.3 percent; the check looks at frequency only.

## Read these numbers as

- Self-loop only: DAC and ADC share one chip, one supply (VDD is both references) and one 40 MHz clock. DAC noise, staircase and distortion are inside every ENOB, response and residual number.
- No input range or probe protection was designed (0 V to VDD, no attenuator, buffer or clamp). One channel, one board.

## Odd numbers

- **Sine-fit residual jumps above 1 Msps.** At 12 bits the residual is 2.3 to 17.4 counts at 0.5 and 1 Msps and 72 to 118 counts in every capture above 1 Msps that passed the frequency check. The captures that failed it read 184 to 689 counts (`RESULTS.md`). Rates above 1 Msps passed on frequency alone. Cause: Unknown; suspected, not tested: skipped or late conversions.
- **Effect on the other numbers.** ENOB was measured at 500 ksps, below the jump, and is not affected. The frequency response was measured at 2 Msps, above it: the 10 kHz reference has 13.9 counts of residual and points above 100 kHz have 85 to 417, so the 1 dB point (260 to 280 kHz) is rough (-1.23 dB at 260 kHz, -0.99 at 280 in run 1). The 1 Msps DAC staircase accounts for the roll-off: the corrected values stay within 0.7 dB of zero in run 1 and within 0.75 dB in runs 2 and 3. No second source confirms that.
- **2.79 to 2.85 Msps never passed** while 3.17 to 4.0 Msps passed in 2 of 3 runs. Cause: Unknown. Above 2.5 Msps the trip-timed rate is often below the timer rate (3.5 Msps when the timer asks for 4.0), and why the same setting gives 3.5 or 4.0 Msps is Unknown; suspected, not tested: the ADC skips triggers.
- **ENOB:** the worst capture of 20 was 5.3 to 5.8 bits against a median of 7.7 to 8.9; cause Unknown, so read the median. A 1 Msps capture gave 2.74, 28.59 and 2.86 counts of residual in runs 1, 2, 3, and the ramp residual was 45.2, 2.6 and 7.3. Not explained.
- **Retries:** 13, 9 and 12 captures (runs 1, 2, 3) came back `OVERWRITTEN` and were asked for again. Suspected, not tested: the CPU scan falls behind the ring at a high rate.

## Ten-minute path

Step 3 replaces the program on the board. Back it up first and restore it last:

```
python3 tools/frl/frl.py backup --board mspm0g3507 --probe <probe serial>
python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>
```

You should see `OK: restored and read back`. In the kept run the backup came before the first flash step, and after the last run main flash and NONMAIN read back equal to it (`logs/backup-restore.txt`; NONMAIN is read only). OpenOCD's own verify failed in its CRC routine during the restore; the read-back comparison is the check.

1. Terminal: `sh ports/scope-mspm0g3507/host/run_tests.sh`. You should see `PASS 816/816` and `OK`.
2. Terminal: `bash ports/scope-mspm0g3507/build.sh`. You should see `built .../out/scope.out`.
3. Terminal: `python3 tools/preflight_image.py mspm0g3507 ports/scope-mspm0g3507/out/scope.out`, then `python3 tools/frl/frl.py flash --board mspm0g3507 --image ports/scope-mspm0g3507/out/scope.out --probe <probe serial>`. You should see `SAFE: no check fired`, then `OK: programmed and read back`.
4. Terminal: `/usr/bin/python3 ports/scope-mspm0g3507/host/measure.py <probe serial> 1 ports/scope-mspm0g3507/logs`, then runs 2 and 3 (it needs only the standard library). You should see `RATE` lines, then `JITTER`, `FREQ`, `ENOB`, `UART` and `DONE`.
5. One capture by hand: `python3 ports/scope-mspm0g3507/host/scope_read.py --help`; the board commands are at the top of `board/main.c`. The first line after power-up is `scope-mspm0g3507 ready`.

Library use: `scope_init`, `scope_arm` (level, edge, pre and post count), `scope_scan` from the main loop until done, then `scope_send_capture`. The board layer is `board/main.c` and `board/scope.syscfg`: timer TIMG0 starts one ADC1 conversion per event, DMA fills the ring, a second DMA channel plays a 100-point DAC table at 1 Msps, and frames leave over UART0 at 921,600 baud. The timer and DMA stop before a capture is sent.

## Source and reuse

Framing follows `ports/stream-scope-f2800137` (nothing imported); set-up follows the SDK examples `adc12_max_freq_dma` and `dac12_dma_sampletimegen`. `board/lockin.c` and `board/lockin.h` are unchanged copies of `ports/lockin-mspm0g3507/lockin/` (sine table only). Lab-written files are BSD-3-Clause; no upstream source is carried here.

## Misses against the expectation

`EXPECTATION.txt` was written before the first build and is not edited.

- **ADC rate.** Expected 2.6 to 3.3 Msps at 12-bit; 2.5 passed every run, 3.2 to 4.0 some. 8-bit expected 3.5 to 4.6; it passed 3 of 3 runs at 2.0 only, and 1 of 3 at 3.33 and at the 5.0 setting (2.5 measured); 10-bit expected 2.8 to 3.4, run only at 2.0.
- **Trigger jitter.** Expected a standard deviation of 0.29 sample for the crossing position; measured 0.42, 0.43 and 0.37 in runs 1, 2 and 3 (`logs/run1.txt` to `run3.txt`, `JITTER`), so above it. The trigger frame was frame 100 in all 450 captures. Suspected, not tested: both follow from the DAC and ADC running from one clock.
- **Frequency response.** Expected -1 dB at 240 to 270 kHz; measured 260 to 280 kHz.
- **ENOB.** Expected 8.5 to 9.5 bits; medians 8.94, 8.40, 7.73.
- **UART.** Expected 24 ms; measured 27.49 ms. Not explained; the CRC and packing between frames are the first suspects, untested.
- **Size.** Expected 7 to 10 kB of flash and 10 to 11 kB of RAM; measured 10.2 and 9.7 kB (`logs/size.txt`).

## Not run

- Two channels on the board (the core and its host tests support them), free-running ADC capture, rates above 4 Msps, ADC clocks above 40 MHz.
- Any signal from outside the chip, any probe, any attenuator.
- The 20-clock maximum rate; ENOB above 500 ksps or with another reference.
- A PNG of a capture; the run 1 CSV files are `logs/capture-sine.csv`, `logs/capture-square.csv`, `logs/capture-ramp.csv`.

## If you see this

| What you see | Cause | Do this |
|---|---|---|
| `OVERWRITTEN` instead of frames | Suspected, not tested: the CPU scan fell behind the ring | Ask again, or use a lower rate |
| Fitted frequency 99,000 or 101,000 Hz | The fit failed; every run at 2.79 to 2.85 Msps. Cause: Unknown | Use 2.5 Msps or lower |
| `TIMEOUT` | The trigger level was never crossed | Scale the level to the bit depth |
| `Q NOTRIPS` | The 64-trip rate check timed out | Run `Q` at 500 ksps, as `measure.py` does |
| Op amp buffer reads 0.982 of the DAC at 1,500 codes | Rail-to-rail input off | |
| 3.5 Msps when you asked for 4.0 | Unknown: the same setting gave 3.5 in runs 1 and 3 and 4.0 in run 2 | Use 2.5 Msps |

## Where these facts come from

Checked 2026-12-14 on macOS 26.5.1 (arm64) with TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0 and MSPM0 SDK 2.11.00.07 (`logs/tool-versions.txt`). Data sheet SLASEX6C, sections 7.12.1 and 7.12.2 (ADC), 7.17 (DAC). The op amp finding is on its own page.

Next: put a real signal source on ADC1 with an input range and clamp; see "Not run".
