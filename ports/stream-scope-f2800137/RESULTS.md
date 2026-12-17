# Streaming scope on the LAUNCHXL-F2800137: every measurement

Measured on 2026-12-14 on one LAUNCHXL-F2800137, RAM image, cl2000 25.11.1.LTS at `--opt_level=2`, SCI-A at 921,600 baud, Mac host (macOS 26.5.1). Versions: `logs/tool-versions.txt`. Terms: [vocab](../../docs/vocab.md). The summary and steps are in [README.md](README.md). A **count** is one 120 MHz clock cycle (8.33 ns). 1 kB = 1,024 bytes; words are 16 bits.

## Cost of one call (3 runs of 6 s, at least 10,995 calls per row)

| What | Result | Log |
|---|---|---|
| `scope_sample()` that only counts down the decimation | 11 counts (min = mean = max) | `logs/cost-run1-summary.txt` to `cost-run3-summary.txt` |
| Call that stores one sample, 1 / 2 / 4 / 8 channels | 97 / 110 / 149 / 227 counts, identical in every run except one 8-channel row (below) | same |
| Armed for a trigger and storing, 2 / 4 / 8 channels | min 141 / 180 / 258, mean 166.2 / 198.2 / 282.8, max 232 / 271 / 349 | same |
| Whole example interrupt, signal generation included | mean 164 to 173 counts of the 2,400 in a 50 kHz period | same, "chip:" lines |

One 8-channel row, decimation 20 at the 50 kHz interrupt in `cost-run2-summary.txt`, read mean 227.43 and max 349 net where the other five 8-channel rows read exactly 227. Cause not measured.

Share of the CPU at 50 kHz: 1 channel at decimation 4 is 1.354 percent (75,061 stores of 97 counts plus 225,183 skips of 11 in the run); 8 channels at decimation 20 is 0.905 to 0.908 percent.

## Highest rates tried with nothing lost

The rates are the highest tried, in 3 percent steps, not a proven maximum. Each was run 3 times for 60 s with the interrupt rate varied (`logs/rate-n1-summary.txt`, `-n2`, `-n4`, `-n8`).

| Channels | Samples a second | Bytes a sample | Line bound (computed) | Share of bound | Next 3 percent step |
|---|---|---|---|---|---|
| 1 | 39,396 | 2 | 43,945 | 89.6 percent | lost samples in a 60 s run |
| 2 | 19,822 | 4 | 21,973 | 90.2 percent | lost samples in a 60 s run |
| 4 | 8,174 | 10 | 8,789 | 93.0 percent | lost samples in a 10 s run (`logs/rate-n4-refine-summary.txt`) |
| 8 | 3,694 | 22 | 3,972 | 93.0 percent | lost samples in a 10 s run (`logs/rate-n8-refine-summary.txt`) |

The line bound comes from the 937,500 baud line and the frame layout (16 bytes of header and CRC per frame), not from a log. Why the measured rate stays below it: cause not measured. The library has one staging buffer; a second one was not built.

With the interrupt fixed at 50 kHz and whole decimations, 3 runs of 30 s each (`logs/rate50k-n1-summary.txt` to `-n8`): 1 channel decimation 2 (25k samples a second), 2 channels decimation 3 (16,667), 4 channels decimation 7 (7,143), 8 channels decimation 14 (3,571).

## Past the clean rate

| Rate | Samples lost, 1 / 2 / 4 / 8 channels | Log |
|---|---|---|
| 1.1 times the clean rate | 5.1 / 5.0 / 7.5 / 6.9 percent | the "pushed past" lines of `logs/rate-n*-summary.txt` |
| 1.5 times | 30.7 / 30.5 / 32.2 / 31.7 percent | `logs/rate-n1-push150-run1-summary.txt` to `run3` (1 channel); the `x1.50` lines of `logs/rate-n2-summary.txt`, `-n4` and `-n8` |

At 1.1 times, 1 channel has 2 runs, because `logs/rate-n1-summary.txt` ends at the header of run 3 with no data (the run was cut off); 2, 4 and 8 channels have 3 runs. That log shows neither a result nor a fault for run 3. Frames lost 0 and bad CRC 0 in every run listed. The delivered rate stays near the line limit: 1 channel about 40.3k samples a second at 1.5 times, 8 channels about 3,730.

## Other checks

- Counter ramp on the Mac: 0 missing, 0 repeated, 0 other in all 65 clean runs, about 19.6 million samples in all (17.5 million in the 30 s and 60 s runs).
- `skipped-bytes` (bytes the reader skipped to find a sync word) reads 0 to 252 in clean runs; cause not measured. Frames lost and bad CRC stayed 0.
- Interrupt rate: the chip's own timer reads 49,996 to 50,000 Hz (worst -0.008 percent). The Mac line fit of the three 60 s runs reads +0.051, +0.008 and +0.007 percent; the 6 s cost runs scatter from -1.1 to +0.2 percent. Cause of the scatter not measured.
- Host test of the C packer against the Python decoder: 8 of 8 tests in each of 3 runs (`logs/host-test-run1.txt` to `-run3.txt`). The same C test under the compiler's undefined-behavior check ran clean (`logs/host-test-ubsan.txt`, with the command).
- RAM image: 26.25 kB, of which the ring is 16 kB; library code 2.54 kB (`logs/size.txt`, `logs/library-size.txt`). Flash used: 0 words.

## What missed the expectation

`EXPECTATION.txt` is unchanged since before the first run.

- **Cost of a storing call.** Expected 25 to 45 counts for 1 channel and 90 to 160 for 8; measured 97 and 227, about 87 counts of fixed cost plus 13 per word. Cause not measured. A first layout of the library measured 103 (1 channel) and 233 (8 channels) net (`logs/first-layout/`); putting the fields the interrupt uses in the first 64 words of the struct saved about 6 counts. The first 2-channel probe, before the inline skip path, read 137 counts for a store and 42 for a skip, net of the timer reads (`logs/v1-probe-2ch.txt`); the example now reads 110 and 11.
- **Cost of a skipping call.** Expected 8 to 15; measured 11. Met.
- **Two timer reads back to back.** Expected 3 to 6 counts; measured 1. Cause not measured.
- **Highest clean rate.** Expected 43,000 / 21,500 / 8,600 / 3.9k samples a second; measured 39,396 / 19,822 / 8,174 / 3,694, which is 8, 8, 5 and 5 percent lower. The expectation assumed 200-byte frames; the real frame is 256 bytes for 1, 2 and 4 channels and 236 bytes for 8 channels (10 samples of 22 bytes plus 16 bytes of header and CRC).
- **50 kHz decimations.** Expected 2, 3, 6 and 13; measured 2, 3, 7 and 14. Cause not measured.
- **Where a loss shows.** Expected dropped samples with a clean frame sequence. Met: 0 frames lost and 0 bad CRCs at 1.5 times the clean rate.
- **Interrupt rate.** Expected 50,000 Hz within 0.02 percent of the Mac. Met on the chip's timer; the Mac fits do not resolve better than about 0.05 percent over 60 s.

## The wire format

SCI-A on GPIO29 (TX) and GPIO28 (RX) is the probe's serial port. The chip's LSPCLK is 30 MHz (`DEVICE_LSPCLK_FREQ`, SYSCLK / 4). Asking for 921,600 baud gives 937,500 baud, +1.7 percent, by the calculation in `EXPECTATION.txt`; no log reads the divider back. Every clean run had 0 bad CRCs. A frame is: sync word, 16-bit sequence number, channel count, samples, 32-bit sample number, the chip's drop count, payload, CRC-16. The exact layout is in `scope/scope.h`. A 32-bit value is two words, low word first, which is the byte order on the wire (`<I`, `<i`, `<f` on the host).

## Notes for the C28x

- **16-bit `char`.** The library never uses `char`. A byte on the wire is a `uint16_t` holding 0 to 255, every packed word is masked, and the host test fails if any word above 0xFF reaches the UART function.
- **The host test shows the logic, not the C28x arithmetic.** It runs the same source with 32-bit `int`; the board runs check the C28x build.
- **Aliasing.** A 32-bit variable is read as two `uint16_t` words through a pointer. cl2000 accepts it; the host test builds with `-fno-strict-aliasing`.
- **Reply arrays.** Size them to the words written. The example's reply array holds 32 words (`board/main.c`).
- **Command replies under overload.** `scope_send_user` queues the frame; the drain sends it before the next data frame.

## Not run

- Nothing on a real signal: the example channels are made in software.
- Code in flash, a second SCI port, any baud rate other than 921,600, USB cable length, Linux, Windows, a second board.
- Live plotting. The reader writes CSV and statistics.
- Double-buffered staging and a lower-cost store path.
- The values inside a triggered window on the board. Length and trigger position were checked: all 1,040 captures of three runs cross 0 at the trigger sample and hold 192 samples after it and 1 to 64 before it (`logs/trigger-capture.txt`); the host test checks the values.
