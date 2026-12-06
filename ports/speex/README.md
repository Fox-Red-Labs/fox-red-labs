# Speex speech codec on the LP-AM13E230 LaunchPad development kit

Yes, it runs, and it matches the Mac build. At all 110 settings tried, the board's packets and decoded samples equal the Mac build of the same fixed-point code on 6,400 of 6,400 frames, and the codec checks passed in each of 3 runs (run 3 also had one clock check outside its limit, see Clock); 122.5 kB of flash. Proof: `logs/host-run1.txt`, `logs/host-run2.txt`, `logs/host-run3.txt`. Rebuild: `ports/speex/build.sh` (below).

Speex is a CELP speech codec (the Xiph.Org Foundation's, 8 and 16 kHz) with a fixed-point build meant for chips without a floating-point unit. This port runs the encoder and the decoder on the LP-AM13E230 (Cortex-M33 with FPU, 200 MHz, 512 kB of flash, 128 kB of RAM). The board has no microphone and no speaker: the host sends 16-bit speech samples over the serial port, the board encodes each 20 ms frame and returns the packet, and decodes packets back to samples. Result on 2026-12-05: **122.5 kB of flash and about 16 kB of RAM; at all 110 settings tried (narrowband quality 0 to 10 at 6 complexities, wideband quality 0 to 10 at 4) the chip's packets and decoded samples equal the Mac build of the same fixed-point code on 6,400 of 6,400 frames, in each of 3 runs; the narrowband encoder at quality 8, complexity 3 (15.2 kbit/s) takes 38 percent of real time, the decoder 3 percent.**

1 kB = 1,024 bytes. Upstream: xiph/speex, tag `Speex-1.2.1` (commit `5dceaaf3e23ee7fd17c80cb5f02a838fd6c18e01`, 2022-06-11), BSD three-clause licence (`third-party/speex/COPYING`: Xiph.Org Foundation and others). The repository's other copy, `third-party/speexdsp/`, is a different library (echo canceller, resampler) and was not touched. Terms: a **frame** is 20 ms of speech (160 samples at 8 kHz, 320 at 16 kHz); **quality** is Speex's 0 to 10 setting (higher is more bits); **complexity** is its 1 to 10 encoder search effort; **percent of real time** is cycles per frame over 4,000,000 (20 ms at 200 MHz), so 100 is the limit of keeping up; **segmental SNR** is the mean over frames of the signal-to-error ratio in dB.

## What is here

| Path | What |
|---|---|
| `board/speex_run.c`, `speex_run.h` | One runner around libspeex (open, encode a frame, decode a packet, count allocations). The same file is built for the chip and for the Mac. |
| `board/main.c`, `board/speex.syscfg`, `board/spx_alloc.h` | Chip side: 2 Mbaud UART command loop, cycle counter, stack painting; SysConfig for clock, UART and LED; the allocator hook. |
| `config/speex/speex_config_types.h` | The types header Speex generates at configure time, written by hand. |
| `build.sh`, `flash.sh` | Build an image (`MODE=fixed` or `MODE=float`; build only); flash it with DSLite. |
| `host/speex_host.py`, `run3.sh` | The proof: drives the board, compares with the Mac build, prints pass counts and timings. |
| `host/speex_ref.c`, `build_ref.sh` | The Mac reference build of the same runner. |
| `host/make_clip.py`, `snr_control.py`, `summarize.py`, `make_rows.py` | Cut the clip; the SNR controls; the timing tables; the result rows. |
| `host/listen.py` | Saves what the board decodes as WAV files at three settings, with the input clip, for listening on the host. It compares nothing. |
| `clip/speech16k.raw` | The 4 s test clip (16 kHz, 16-bit mono, 128 kB). |
| `logs/` | `host-run1..3.txt`, `float-run1.txt`, `host-after-reflash.txt`, `size.txt`, `timing-tables.md`, `preflight.txt`. |
| `EXPECTATION.txt`, `RESULTS-ROWS.csv`, `PORT-ENTRY.json` | Expectation written before the first measurement; result rows; registry entry. |

## Build, flash, run

```bash
ports/speex/build.sh                     # MODE=fixed (default) or MODE=float; TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, AM13E2x SDK 26.01.00.03; writes out-speex-<mode>/speex.out
python3 tools/preflight_image.py am13e230 out-speex-fixed/speex.out --map out-speex-fixed/speex.map
ports/speex/flash.sh out-speex-fixed/speex.out <probe serial>
ports/speex/host/run3.sh <probe serial> <scratch folder> <python with pyserial, numpy and scipy>
```

The host scripts need pyserial, numpy and scipy (`pip install pyserial numpy scipy` in a virtual environment; see the pyserial entry in [`am243x/FAQ.md`](../../am243x/FAQ.md)).

`flash.sh` ends with `Failed: Target is not halted` after `Program verification successful`; that is harmless here. Back the board up first (`am13e230/AGENTS.md`). The floating-point timings come from `MODE=float` flashed and run with `speex_host.py --mode float` (one run; the fixed image's mean cycles per setting were identical in all 3 runs).

Build options (upstream's own, from its manual's "Memory optimisation" section): `FIXED_POINT` and `DISABLE_FLOAT_API` with KISS FFT (the fixed-point configuration); `FLOATING_POINT` with `smallft` (the float configuration); `VAR_ARRAYS`, so the codec's scratch arrays are C99 variable-length arrays on the stack instead of a fixed scratch block inside each state; `EXPORT=` (an empty visibility macro). Upstream's default scratch blocks, from `nb_celp.c` and `sb_celp.c`, would be `NB_ENC_STACK` 32 kB, `NB_DEC_STACK` 16 kB, `SB_ENC_STACK` 40 kB and `SB_DEC_STACK` 24 kB in fixed point (counted from the source, not built). An allocator hook (`spx_alloc.h`, force-included) counts every allocation so the state sizes are measured; the heap itself is the C library's.

## Memory

| Item | Fixed point | Float |
|---|---|---|
| Flash (main flash, one 256 kB bank) | 122.5 kB: `.text` 112,224, `.rodata` 12,752 | 126.6 kB |
| Static RAM (`.data` and `.bss`) | 3.9 kB, mostly the command buffer and the frame buffer | 3.9 kB |
| Stack high-water mark (painted, read back) | 7.4 kB of 24.0 kB reserved; wideband quality 7 at complexity 10 is the worst | 14.3 kB |
| Narrowband encoder state / decoder state | 1.7 kB / 1.5 kB | |
| Wideband encoder state / decoder state | 2.3 kB / 2.1 kB | |
| Reserved by the image | 64.0 kB heap in the 96 kB data RAM, 28.0 kB in the 32 kB code-bus RAM | same |

The codec needs about 16 kB of RAM in the worst case tried (3.9 kB static, 7.4 kB stack, 4.3 kB of wideband states, plus the bit buffers); the image reserves more so the stack painting has room. The 512 kB flash holds two banks of 256 kB, and the image sits in the first, as `tools/preflight_image.py` requires (`logs/preflight.txt`: no check fired).

## Results

Three runs of `host/speex_host.py` against the fixed-point image (`logs/host-run1..3.txt`) ended `passed=241 failed=0`, `passed=241 failed=0` and `passed=240 failed=1`. Each run has 240 codec checks, all passed: 120 passes over a setting times two (the packets, then the decoded samples), 6,400 frames each way per run (the 110 settings over the first 40 frames of the clip, and 10 of them again over the whole 200-frame clip). The one failed check is the clock check of run 3 (see Clock), not the codec. A fourth short run after reflashing the same bytes (`logs/host-after-reflash.txt`, 2 frames per grid setting) passed 241 of 241.

Speech quality and bit rate, ten settings over the whole 4 s clip (complexity 3 unless stated; `nb` is 8 kHz, `wb` is 16 kHz):

| Setting | Bit rate (kbit/s) | Packet (B) | Segmental SNR (dB) | Encode, percent of real time | Decode, percent of real time | Stack high-water (B) |
|---|---|---|---|---|---|---|
| nb quality 0 | 2.40 | 6 | -1.3 | 14.5 | 1.8 | 2,672 |
| nb quality 2 | 6.00 | 15 | 5.1 | 20.6 | 3.0 | 3,056 |
| nb quality 5 | 11.20 | 28 | 5.6 | 51.2 | 3.0 | 5,248 |
| nb quality 8 | 15.20 | 38 | 5.7 | 38.3 | 3.1 | 3,640 |
| nb quality 10 | 24.80 | 62 | 5.9 | 55.8 | 3.5 | 3,704 |
| nb quality 5, complexity 1 | 11.20 | 28 | 5.5 | 36.1 | 3.0 | 4,600 |
| nb quality 5, complexity 10 | 11.20 | 28 | 5.6 | 97.0 | 3.0 | 6,208 |
| wb quality 3 | 10.00 | 25 | 8.6 | 38.5 | 6.6 | 3,680 |
| wb quality 6 | 20.80 | 52 | 9.9 | 56.7 | 6.8 | 3,880 |
| wb quality 9 | 34.40 | 86 | 10.5 | 93.4 | 7.3 | 4,912 |

The bit rates are the library's own (2.15 to 24.6 kbit/s nominal in narrowband); the measured figures count whole bytes per packet. Segmental SNR is computed on the Mac from the board's decoded samples (which equal the Mac's) against the input, after finding the delay that lines them up (79 samples narrowband, 222 wideband), with each frame clamped to between -10 and 35 dB. It is low in absolute terms because a CELP codec matches the sound's spectrum and pitch, not its waveform, and because the clip is a noisy 1962 broadcast recording; it rises with quality and with the wideband band. `host/snr_control.py` gives the controls (Mac build, narrowband, complexity 3):

| Quality | Segmental SNR (dB) | Decoder enhancer off | Same decoded audio shifted one frame (20 ms) |
|---|---|---|---|
| 2 | 5.1 | 5.3 | -2.5 |
| 5 | 5.6 | 5.9 | -2.7 |
| 8 | 5.7 | 5.9 | -2.7 |
| 10 | 5.9 | 6.0 | -2.8 |

An all-zero output scores 0 dB and the same audio one frame out of line scores below it, so the 5.1 to 5.9 dB of narrowband quality 2 to 10 and the 8.6 to 10.5 dB of wideband quality 3 to 9 show the codec following the input. Narrowband quality 0 scores -1.3 dB, below the all-zero score. The clip's content was chosen by a voicing detector (179 of 200 frames voiced), not by ear. The board's decoded audio was listened to once, observed 2026-12-05 and not saved: one listener, laptop speakers, the input clip and then the board's output at narrowband quality 2 (6.0 kbit/s), narrowband quality 8 (15.2 kbit/s) and wideband quality 9 (34.4 kbit/s), saved by `host/listen.py`. All three were understandable speech, each step up in rate sounded a little better, and the wideband clip was the best.

### Speed

Cycle counts are the Cortex-M33's DWT counter read around each `speex_encode_int` and `speex_decode_int` call on the chip, not through the USB link, with code running from flash at 200 MHz. They were identical to the cycle in all three runs. The grid is the first 40 frames of the clip at every quality and at six (narrowband) or four (wideband) complexities. Percent of real time per 20 ms frame, fixed point with the single-precision FPU build in brackets, **encode**, narrowband (columns: complexity):

| Quality | c1 | c2 | c3 | c5 | c8 | c10 |
|---|---|---|---|---|---|---|
| 0 | 14.5 (21.6) | 14.5 (21.6) | 14.5 (21.6) | 14.5 (21.6) | 14.5 (21.6) | 14.5 (21.6) |
| 1 | 25.0 (34.9) | 25.0 (34.9) | 26.6 (37.4) | 27.9 (39.6) | 30.9 (44.1) | 32.5 (46.4) |
| 2 | 18.4 (28.3) | 18.4 (28.3) | 20.6 (31.7) | 22.5 (34.5) | 26.7 (40.7) | 29.0 (44.0) |
| 3 | 21.5 (30.9) | 24.1 (34.1) | 32.6 (45.3) | 40.1 (55.1) | 53.2 (72.2) | 61.3 (82.7) |
| 4 | 21.5 (30.9) | 24.1 (34.1) | 32.6 (45.3) | 40.1 (55.1) | 53.2 (72.2) | 61.3 (82.7) |
| 5 | 36.1 (46.5) | 38.6 (49.7) | 51.2 (65.5) | 62.6 (80.1) | 84.2 (107.2) | 97.0 (123.0) |
| 6 | 36.1 (46.5) | 38.6 (49.7) | 51.1 (65.5) | 62.6 (80.1) | 84.2 (107.2) | 96.9 (123.0) |
| 7 | 25.8 (35.5) | 29.1 (39.4) | 38.2 (50.9) | 50.3 (65.8) | 72.8 (93.5) | 86.5 (110.2) |
| 8 | 25.8 (35.5) | 29.1 (39.4) | 38.3 (50.9) | 50.3 (65.8) | 72.8 (93.5) | 86.5 (110.2) |
| 9 | 50.1 (61.5) | 53.4 (65.4) | 72.4 (87.9) | 94.3 (113.9) | 137.3 (164.6) | 161.7 (193.2) |
| 10 | 37.3 (49.6) | 40.6 (53.5) | 55.8 (72.7) | 73.3 (94.6) | 108.5 (138.3) | 129.5 (163.8) |

Wideband:

| Quality | c1 | c3 | c5 | c10 |
|---|---|---|---|---|
| 0 | 20.3 (33.0) | 20.3 (33.0) | 20.3 (33.0) | 20.3 (33.0) |
| 1 | 30.8 (46.2) | 32.4 (48.8) | 33.8 (50.9) | 38.4 (57.8) |
| 2 | 24.2 (39.7) | 26.5 (43.0) | 28.3 (45.9) | 34.9 (55.3) |
| 3 | 27.4 (42.3) | 38.5 (56.6) | 45.9 (66.4) | 67.1 (94.0) |
| 4 | 41.9 (57.8) | 56.9 (76.8) | 68.4 (91.3) | 102.7 (134.3) |
| 5 | 31.6 (46.8) | 44.0 (62.2) | 56.1 (77.1) | 92.4 (121.5) |
| 6 | 41.4 (58.1) | 56.7 (77.4) | 71.1 (95.6) | 115.8 (151.6) |
| 7 | 65.7 (84.1) | 90.7 (114.3) | 115.1 (143.8) | 190.9 (234.5) |
| 8 | 80.7 (100.5) | 109.9 (135.8) | 138.6 (170.3) | 228.3 (277.3) |
| 9 | 67.8 (88.6) | 93.4 (120.5) | 117.6 (151.0) | 196.1 (247.9) |
| 10 | 91.0 (115.0) | 123.4 (155.9) | 154.5 (195.0) | 255.4 (320.0) |

Qualities 3 and 4, 5 and 6, 7 and 8 share a library mode, so their rows match. Quality 0 ignores complexity. 62 of the 66 narrowband settings and 32 of the 44 wideband settings tried keep up in real time (encode at or under 100 percent); the narrowband ones that do not are quality 9 and 10 at complexity 8 and 10.

**Decode** does not depend on complexity: narrowband 1.8 percent at quality 0, 3.0 at quality 2 to 6, 3.1 at 7 to 9, 3.5 at quality 10; wideband 5.4 at quality 0, 6.6 at 2 to 4, 7.7 at quality 10 (`logs/timing-tables.md` has every cell, both builds). The enhancer is on, as in upstream's default.

**Fixed point against float on this chip:** the fixed-point build is faster. Encode: float takes 1.20 to 1.64 times the cycles (median 1.35); decode: 2.19 to 3.28 times (median 2.71). Stack: 14.3 kB against 7.4 kB. Flash: 126.6 kB against 122.5 kB. The float image's packets equal the Mac float build's on 3,546 of 4,400 frames and its decoded samples on 42 of 4,400: the chip and the Mac differ in the last bits of float results, which was not chased. The Mac float and fixed builds also give different packets (checked at narrowband quality 5). Only the fixed-point build is required to match the Mac, and it does.

### Clock

The cycle counter against the host clock over 15 s: -0.001, -0.036 and +0.224 percent in the three fixed-point runs, and -0.013 percent in the float run. The +0.224 percent of run 3 is outside the 0.1 percent limit and was not traced (a host-side delay of 34 ms in the 15 s window would produce it, but that was not shown). It is a row, `clock_error_percent`.

## Comparison with a published number on another microcontroller

NXP application note AN4372, "Building a Speex Dictaphone Application on the Freescale KwikStik", Rev 0, July 2014 (nxp.com/docs/en/application-note/AN4372.pdf), Tables 1 and 2: the Speex library in fixed point on a Kinetis K60N512 (Arm Cortex-M4, 100 MHz), quality 3 (narrowband) and complexity 1, 20 ms frames, high compiler optimisation. Our rows are quality 3, complexity 1:

| Per 20 ms frame | K60N512, Cortex-M4 at 100 MHz (published) | LP-AM13E230, Cortex-M33 at 200 MHz (this port) | This port against the published cycles |
|---|---|---|---|
| Narrowband encode, 20 B packet | 586k cycles (29.3 percent of real time) | 861k cycles (21.5 percent) | 1.47 times |
| Narrowband decode | 100k cycles (5.0 percent) | 119k cycles (3.0 percent) | 1.19 times |
| Wideband encode, 25 B packet | 844k cycles (42.2 percent) | 1.09M cycles (27.4 percent) | 1.30 times |
| Wideband decode | 216k cycles (10.8 percent) | 264k cycles (6.6 percent) | 1.22 times |
| Program memory, narrowband / wideband | 48,776 / 60.4 kB | 122.5 kB (both modes, both directions, all quality tables) | |
| RAM, narrowband / wideband | 21,628 / 25.7 kB (stack 1,280, heap 17,664 or 20,480) | about 16 kB (stack 7,624, states 3,328 or 4,424) | |

At twice the clock this chip spends 19 to 47 percent more cycles per frame, so about 0.6 to 0.7 of the K60's share of real time. The note's wideband figure is labelled quality 4, but its 25-byte packets match wideband quality 3 here (10 kbit/s), which is the setting compared. Possible reasons for the extra cycles, not isolated here: the code runs from flash at 200 MHz with wait states, and the library's generic fixed-point multiplies (`fixed_generic.h`) do not use the DSP multiply-accumulate instructions that the Cortex-M4 and M33 both have, which the note's compiler may have found anyway. The note names no compiler or flags beyond "high level 4". Upstream's manual (version 1.2 beta 3, Table 9.2) gives narrowband complexity in mflops at the lowest complexity (14 for quality 5 and 6, 11 for 7 and 8, 17.5 for 9, 14.5 for 10) and 0.5 to 1 for the decoder; those count floating-point operations, not cycles, and name no chip. This port's 72 million cycles a second at quality 5 and complexity 1 (36.1 percent of 200 MHz) is about 5 cycles per listed mflop.

## The line

Vendor example: no Speex code was found in the AM13E2x SDK 26.01.00.03. What existed: a BSD library with documented embedded options (fixed point, no float API, variable-length-array scratch) and a published run on another Cortex-M. What was done: the library kept unchanged, one runner (`board/speex_run.c`) for both the chip and the Mac, an allocator hook to count state sizes, and a host script that streams frames over a UART. Problem met: stack painting must start from the linker's `__stack` and `__STACK_END`, not from the stack pointer at `main` minus the stack size, which is 48 bytes below the stack section (start-up code has already used some) and writes outside RAM, a precise bus fault. Verdict: it runs, bit for bit, at 110 settings; narrowband speech at 8 to 15 kbit/s encodes in under 40 percent of real time at complexity 3 and decodes in 3 percent.

## Changes to the library and the checks

- Library source: no line changed. Removed from the copy in `third-party/speex/`: everything but `libspeex/`, `include/speex/` and `COPYING`, and from those the `testenc*.c` programs and the automake files.
- `config/speex/speex_config_types.h` is written by hand (upstream makes it from `speex_config_types.h.in` with configure).
- Expected against measured (`EXPECTATION.txt`): flash 110 to 130 kB, measured 122.5 kB (in range). Stack 4 to 12 kB, measured 7.6 kB (in range). State sizes about 2 kB narrowband and 3 kB wideband, measured 1.8 and 1.5 kB narrowband, 2.3 and 2.1 kB wideband (a little under). Narrowband encoder at complexity 3: expected 10 to 25 percent of real time, measured 21 to 56 percent from quality 2 to 10 (38 at quality 8), slower than expected. Decoder: expected 2 to 6 percent, measured 3 (in range); wideband about double, measured 2.2 times (in range). Float within 0.6 to 1.5 times the fixed-point cycles: measured 1.2 to 1.6 for the encoder (about in range) and 2.2 to 3.3 for the decoder (outside). Bit-exact packets and samples: yes at every setting.
- The clock check compares the cycle counter with the host clock over 15 s, with each host time taken at the middle of its request and reply (the host's own turn-around of tens of milliseconds on this USB serial link would otherwise sit inside the window). The limit is 0.1 percent. Run 3 reads +0.224 percent and is reported above. The codec checks (packets and samples equal the Mac's) have no tolerance.
- The proof clip's window is the one with the most voiced frames by autocorrelation (179 of 200), picked by `make_clip.py`.

## Test clip

`clip/speech16k.raw`: 4.0 s, 16 kHz, 16-bit mono, peak scaled to half of full scale. It is a window cut by `host/make_clip.py` from a recording of a 1962 speech at Rice University: Wikimedia Commons file "Jfk rice university we choose to go to the moon.ogg", credited there to the John F. Kennedy Presidential Library and Museum and marked Public domain ("Copyrighted: False"); the window starts 714.96 s into the file. The narrowband runs use the same clip decimated by two with `scipy.signal.resample_poly` and rounded to 16 bits, in `speex_host.py`; the board and the Mac receive identical samples.

## Limits

- No microphone, speaker, ADC or codec chip was used; the host streams samples, so the chip never ran against a live source.
- Constant bit rate, narrowband and wideband only. Variable bit rate, discontinuous transmission, voice activity detection, ultra-wideband, stereo and packet loss were not tried; echo cancellation and resampling live in `speexdsp`, not here.
- One 4 s clip, whose content was not checked by ear. The grid timings use its first 40 frames; cycle cost depends on the signal.
- Timing is per call with code in flash; no RAM-resident variant was tried. Start-up time to ready was not measured.
- Segmental SNR is a plain waveform measure and Speex is built to sound right, not to match the waveform. No scored perceptual test was run; one person listened once (see Results).
- The float image does not match the Mac float build bit for bit; only the fixed-point image is checked that way.

## What the board holds

The LP-AM13E230 holds the fixed-point Speex image (`speex.out`, 122.5 kB) afterwards. Restore the board from the read-back backup you took before flashing with `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`, or, if that fails, with DSLite from a hex made out of `main-flash.bin` (see the "Restore" entry in `am13e230/FAQ.md`). A live voice link would need a microphone and a speaker on the board; none was wired.
