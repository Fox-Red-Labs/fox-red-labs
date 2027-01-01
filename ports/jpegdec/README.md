# JPEGDEC on the LP-MSPM0L2228: a JPEG decoder in 207.7 kB of flash

> **Not in this repository:** `mspm0l2228/bench/dsflash.sh`. The steps on this page that use it will not run from a clone.

Yes. JPEGDEC (bitbank2/JPEGDEC 1.8.5, Apache-2.0, source unmodified) decodes baseline colour, 4:4:4 colour, greyscale and restart-marker JPEGs on the LP-MSPM0L2228 at full size, 1/2, 1/4 and 1/8, with pixels identical to a Mac build of the same source in every one of 62 configurations. The decoder's state is 17.5 kB (19.7 kB of 32 kB of RAM in use, with a 2 kB stack) and the image is 207.7 kB of flash, of which 151.0 kB are the test pictures. A 640x480 picture decodes in 2.03 s at 32 MHz (0.151 megapixels a second); at 1/8 it takes 0.32 s. 64 of 64 checks pass in each of three runs. A progressive JPEG decodes DC-only, as upstream documents. **Status: Works.**

Upstream: [bitbank2/JPEGDEC](https://github.com/bitbank2/JPEGDEC) version 1.8.5, commit `ff585f2fd2bdc2c5776a368aaae818071e1b60a5` (2026-11-14), Apache-2.0, source unmodified. Raw proof logs: `logs/`.

Contents: [Vendor example and what changed](#vendor-example-and-what-changed), [The board](#the-board), [What is here](#what-is-here), [Ten-minute path](#ten-minute-path), [How the port is shaped](#how-the-port-is-shaped), [Changes to upstream and to checks](#changes-to-upstream-and-to-checks), [What was measured](#what-was-measured), [Proof](#proof), [Pillow and the independent decoder](#pillow-and-the-independent-decoder), [Size ladder](#size-ladder), [Progressive JPEGs](#progressive-jpegs), [If it does not work](#if-it-does-not-work), [Not measured](#not-measured), [Put the board back](#put-the-board-back).

Terms: [vocab](../../docs/vocab.md). **NEON** is the Arm SIMD instruction set on Apple-silicon Macs (the board's Cortex-M0+ has none). **CRC-32** is a 32-bit checksum, here over the decoded pixel bytes. **4:2:0** and **4:4:4** say how much colour detail a JPEG keeps (4:2:0 stores colour at half width and height; 4:4:4 stores it in full). A **restart marker** lets a decoder resynchronise inside the file. **DC-only** means decoding just the average of each 8x8 block. The **draw callback** is the function JPEGDEC calls with each block of finished pixels. 1 kB = 1,024 bytes. Checked 2026-12-05 on an Apple-silicon Mac, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite from CCStudio 21.0.1, one LP-MSPM0L2228 (Rev. A silkscreen) with nothing stacked on it.

## Vendor example and what changed

Vendor example: no JPEG example was found in the MSPM0 SDK 2.11.00.07; upstream ships Arduino sketches, a Linux example for timing (`linux/examples/jpeg_perf_test`) and a note that Cortex-M0+ is the simplest tested target, but nothing for TI parts or for a bare-metal serial proof. What was done: a command loop and a draw callback around the class, built with the board's SDK and compiler, compared with a Mac build. Problems: nothing in the decoder; the Mac-side build fault below, under "If it does not work".

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0L2228: Cortex-M0+ at 32 MHz (SYSOSC), 256 kB flash, 32 kB RAM (`mspm0l2228/README.md`) |
| Console | UART0, PA10 TX and PA11 RX, the probe's first serial port, 921600 baud |
| Not used | LEDs, LCD, buttons. No display is fitted: the draw callback keeps nothing |

## What is here

| Part | File |
|---|---|
| JPEGDEC, as shipped | `third-party/jpegdec/` (Apache-2.0, `LICENSE` kept; commit ff585f2, 2026-11-14, in `PINNED.md`; the decoder, its README and four test images as C arrays) |
| One decode with one set of options, drawn into a callback that counts pixels and folds them into a CRC-32 | `board/jd_core.cpp`, `board/jd_core.h` (the same file builds on the board and on the Mac) |
| Serial command loop, UART, SysTick, hard-fault report | `board/main.c`, `board/board.c`, `board/jpegdec.syscfg` |
| Test pictures | `images/` (made by `host/make_images.py`; `host/gen_images_h.py` turns them into flash arrays at build time) |
| Build | `build.sh` (board), `host/build_mac.sh` (Mac references) |
| Proof | `host/jpegdec_host.py`, `host/three_runs.sh`; `host/check_pillow.py`, `host/mac_native_vs_scalar.py`, `host/ladder.sh`; `host/rows.py` makes `RESULTS-ROWS.csv` |
| Logs | `logs/` |

## Ten-minute path

Run everything from the repo root. Back the flash up first (this build never writes the boot configuration):

```bash
python3 tools/frl/frl.py backup --board mspm0l2228 --probe <probe serial>   # `python3 tools/frl/frl.py detect` lists the serial
export PROBE_SERIAL=<probe serial>
ports/jpegdec/build.sh                 # writes out-jpegdec/jpegdec.out, jpegdec.map, size.txt
mspm0l2228/bench/dsflash.sh out-jpegdec/jpegdec.out
OUT=out-jpegdec-mac ports/jpegdec/host/build_mac.sh
python3 ports/jpegdec/host/jpegdec_host.py run out-jpegdec/jpegdec.out out-jpegdec-mac/jd_host_board out-jpegdec/try --no-flash
```

`PROBE_SERIAL` (or `--board-serial <probe serial>` on `jpegdec_host.py`) picks the probe's serial port, `/dev/cu.usbmodem<probe serial>1`. The host script talks to the port directly, so it needs no pyserial. `dsflash.sh` fills the repo's LP-MSPM0L2228 connection file with the serial in `PROBE_SERIAL` (or takes your own file in `CCXML`) and finds DSLite in your CCStudio install (or `DSLITE`); you can also flash with `python3 tools/frl/frl.py flash --board mspm0l2228 --image out-jpegdec/jpegdec.out --probe <probe serial>` and keep `--no-flash` on the last line.

The board answers one line per command on UART0 at 921600 baud, 8N1: `I` (state size), `N` (image list), `D <image> <options> <pixel type> <crc 0|1>` (decode), `C <ms>` (wait on the board's clock).

## How the port is shaped

Upstream is a C++ class around portable C (`jpeg.inl`), and the C functions are reached through the class, so the board build compiles `JPEGDEC.cpp` as C++ (`-fno-exceptions -fno-rtti`, no C++ library linked). The pictures are `const` arrays in flash and are opened with `openFLASH`. The draw callback is handed each block of pixels, adds `iWidthUsed * iHeight` to a pixel count and, in the checking run, folds the pixel bytes into a CRC-32 in call order. It keeps no picture.

No line of upstream changes. The board build defines `__MCUXPRESSO`, one of the defines the header already tests for, so that the header does not include `Arduino.h`. The size ladder uses a scratch copy of `JPEGDEC.h` with three `#define` values edited (the library's own size macros); `third-party/` is not touched.

## Changes to upstream and to checks

No line of upstream source changes. One of the upstream test pictures is kept in a changed form: `zebra.jpg` came with an EXIF block, a Photoshop block (APP13) and an ICC colour profile, which hold a photographer's name and camera data. `host/make_images.py` now copies the file's bytes without those segments (everything except JFIF and the Adobe colour-transform marker); the quantisation tables, Huffman tables, frame header and scan data are untouched, and nothing is re-encoded. The file went from 42.6 kB to 39.2 kB and its decoded pixels are bit-identical to the original (compared in Pillow, 320x240 RGB). `thumb_test.jpg` keeps its EXIF block because the EXIF-thumbnail check reads it; it holds the camera make and model, date and exposure data, no name and no GPS data.

## What was measured

All times are on the chip, 32 MHz SYSOSC, TI Arm Clang `-O2`, timed with the 32-tick-per-microsecond SysTick counter around `decode()` only. The callback only counts pixels in the timed run (the CRC fold costs: tulips at full size takes 2.44 s with the CRC callback against 2.03 s without). The 1 ms SysTick interrupt stays on (about 0.06 percent of the time). Each figure is the median of three decodes, then the median of three runs; the spread between the three runs' medians is at most 10 microseconds in any row (3 microseconds for tulips at full size).

| Image | Size | Compressed | Full | 1/2 | 1/4 | 1/8 |
|---|---|---|---|---|---|---|
| tulips (upstream, 4:2:0, restart every MCU row) | 640x480 | 54.7 kB | 2,029.0 ms | 1,535.5 ms | 391.7 ms | 322.9 ms |
| st_peters (upstream, 4:2:0) | 240x320 | 28.8 kB | 637.8 ms | 514.4 ms | 162.0 ms | 144.6 ms |
| zebra (upstream, 4:4:4, metadata removed) | 320x240 | 39.2 kB | 953.7 ms | 790.7 ms | 234.0 ms | 215.1 ms |
| base_160x120 (4:2:0) | 160x120 | 2.3 kB | 113.6 ms | 80.7 ms | 17.2 ms | 12.8 ms |
| grey_160x120 | 160x120 | 1.6 kB | 53.4 ms | 45.5 ms | 12.9 ms | 11.2 ms |
| rst_odd_157x93 (restart every 7 MCUs) | 157x93 | 2.2 kB | 89.4 ms | 64.7 ms | 14.0 ms | 10.6 ms |
| prog_160x120 (progressive) | 160x120 | 2.2 kB | 6.9 ms (DC only) | 29.9 ms | 6.9 ms | 6.9 ms |

Megapixels a second, counted as output pixels over decode time (`RESULTS-ROWS.csv` has all 28): tulips 0.151 at full size, 0.050 at 1/2, 0.049 at 1/4, 0.015 at 1/8. The rate falls with scale because the decoder reads all the compressed data at every scale; only the output shrinks.

**Against the published numbers.** Upstream's README chart (`third-party/jpegdec/perf.png`) lists a Cortex-M0+ at 48 MHz, board not named, on the same tulips picture: 1,387,280 us full, 1,014,248 us half, 273,962 us quarter, 224,808 us eighth. Time multiplied by clock gives cycles, if time scales with clock; this ignores flash wait states on both chips. Upstream: 66.6, 48.7, 13.2 and 10.8 million cycles. Here: 64.9, 49.1, 12.5 and 10.3 million. The two agree within about 5 percent at every scale.

## Proof

`host/jpegdec_host.py` asks the board to decode each configuration and runs the Mac build on the same one. A configuration passes when width, height, type, bits per pixel, subsampling, return code, error code, pixel count, byte count, draw-call count and pixel CRC are all equal. The matrix is 62 configurations: seven images at full size, 1/2, 1/4 and 1/8 in RGB565; the five colour images also in RGB8888 (full, 1/8), luma-only (`JPEG_LUMA_ONLY`, four scales) and, for two of them, big-endian RGB565; the greyscale file with luma-only; and the EXIF thumbnail of `thumb_test` (`JPEG_EXIF_THUMBNAIL`). With the flash and the board's first answer that makes 64 checks.

| Run | Passed |
|---|---|
| 1 | 64 of 64 |
| 2 | 64 of 64 |
| 3 | 64 of 64 |

Each run starts with a fresh flash. Logs: `logs/run1-stdout.txt` to `run3-stdout.txt`, with summaries in `run*-summary.json`.

**Which Mac build is the reference.** The Apple-silicon default build of upstream uses NEON, a 64-bit bit buffer and unaligned reads. The board takes the scalar path with a 32-bit bit buffer. The two do not produce the same pixels: 37 of the 62 configurations differ in CRC (same sizes and call counts; `logs/mac-native-vs-board-path.txt`). The reference for the board is therefore a Mac build of the same source with those two switches turned off in a scratch copy of the header (`host/build_mac.sh`), and the board matches that build exactly.

**Stack.** The 2,048-byte stack was painted before each decode: the high-water mark is 1.4 kB (616 bytes never touched in the worst of three runs), including the command loop's frames.

**Board clock.** The board waits 8 s by its own tick counter and the Mac times the exchange: the three runs read 0.22, 0.32 and 0.25 percent over. An 8 s window through USB cannot resolve a clock error at that level, so none is stated; the decode times above are in the board's own ticks.

## Pillow and the independent decoder

The Mac reference itself is checked against Pillow 13.0.0 (libjpeg-turbo) in `host/check_pillow.py`, using JPEGDEC's RGB8888 output on the board-path build. Largest difference in any one colour channel, full size: tulips 30, st_peters 46, zebra 13, base_160x120 21, rst_odd_157x93 20, greyscale 2 (mean 0.5 to 1.9). For the 4:2:0 colour images the cause is chroma upsampling: Pillow smooths chroma, JPEGDEC repeats it. Against `djpeg -nosmooth` (same library, plain upsampling) the largest differences fall to 7, 9, 5 and 4 for tulips, st_peters, base_160x120 and rst_odd_157x93. Zebra is 4:4:4, which has no upsampling, and keeps its 13 against both. Of that 13, part is a decoding defect in the library; the rest is not explained (see "What each difference is" below). With RGB565 output the largest differences reach 49 from the 5 and 6 bit quantising.

At 1/2 the largest difference is 5 to 12. At 1/4 it is 140 (tulips), 90, 92, 76 and 50 (greyscale), with a mean of 3 to 8. At 1/8 it is up to 69 for 4:2:0 colour images, against 4 for the 4:4:4 zebra and 0 for greyscale.

`logs/pillow-check.txt` has every row of the Pillow check (made 2026-12-05).

### What each difference is (Mac only, against `djpeg`)

From the logs `chroma-check-2026-12-07.txt`, `chroma-check-quarter-fix-2026-12-07.txt` and `full-size-compare-2026-12-07.txt` (scripts `host/chroma_check.py`, `host/full_cmp.py`). Pixels where either decoder clamped a colour channel are left out of the chroma figures, because the clamp changes the chroma computed from RGB. The pictures here are decoded with the library as shipped; no correction below is in this port.

| Difference | What it is | Evidence |
|---|---|---|
| Luma at 1/4 (up to 140) | A defect in the library: the 2x2 transform uses the quantiser table that already holds the fast-transform pre-scale (1.387 for the first AC terms, 1.924 for the diagonal one), so the AC terms come out 1.4 and 1.9 times too strong. | On upstream's `demo.jpg` (commit `ff585f2`, checked 2026-12-05; that script is not in this folder), the mean luma error against the exact 4x4 average was 4.4, against 0.24 for libjpeg-turbo; dividing the pre-scale out gave 1.3. |
| Chroma at 1/4 (JPEGDEC against `djpeg -nosmooth -scale 1/4`: max 26 to 64, mean 1.8 to 2.5; max 8 for 4:4:4 zebra) | Two things. The same AC weights apply to Cb and Cr. And libjpeg-turbo transforms 4:2:0 chroma at the size of the luma (a 4x4 transform of each 8x8 chroma block), while JPEGDEC makes one chroma sample for 2x2 output pixels. | With the weights corrected, JPEGDEC is within 3 to 5 of a model "exact average, one chroma sample per 2x2 output pixels" (mean 0.5 to 0.7); libjpeg-turbo is within 3.5 of the exact average (mean 0.2 to 0.3). The resolution is a choice; the weights are the defect. |
| Chroma at 1/8 (max 16 to 48, mean 2.1 to 3.2) | A choice. JPEGDEC takes the DC of each chroma block (one sample for 2x2 output pixels); libjpeg-turbo uses a 2x2 transform of it. | JPEGDEC is within 1.3 to 2.1 of the model "average of the chroma block, repeated 2x2" on all four 4:2:0 pictures; libjpeg-turbo is within 2.3 of the exact average. The library's own limit, not a wrong value. |
| Chroma at 1/2 (max 2.5 against libjpeg-turbo) | Rounding: colour-conversion constants and the 2x2 averaging of RGB. | Mean 0.5 to 0.6. |
| Zebra's 13 at full size | Part is a defect in the library: a large AC coefficient whose Huffman code ends near the end of the bit buffer may have its extra bits read as zeros. With a two-line refill the largest difference is 11 (pixels above 8: 53 to 31), and at 1/2 it is 9 (12 before). The rest is not explained: rounding the pre-scale as well brought it to 10 (17 pixels above 8). | `full-size-compare-2026-12-07.txt`. The other four pictures do not change with the refill. |

The test's own comparison is not the cause of any of these: both sides use the same pixels, the same picture size and the same plain chroma upsampling (`-nosmooth`). The board's "identical to the Mac build" results are identical to a Mac build with the same defects.

## Size ladder

The default configuration fits, so no reduction is needed. The library's three buffer macros give smaller states, each checked against a Mac build with the same macros (64 of 64 in each step, quick run without timing):

| Step | MAX_BUFFERED_PIXELS | JPEG_FILE_BUF_SIZE | FILE_HIGHWATER | Decoder state | RAM used |
|---|---|---|---|---|---|
| default | 2048 | 2048 | 1536 | 17.5 kB | 19.7 kB |
| px1024 | 1024 | 2048 | 1536 | 15.5 kB | 17.7 kB |
| px512 | 512 | 2048 | 1536 | 14.5 kB | 16.7 kB |
| file1024 | 2048 | 1024 | 768 | 16.5 kB | 18.7 kB |
| file512 | 2048 | 512 | 256 | 16.0 kB | 18.2 kB |
| small | 512 | 1024 | 768 | 13.5 kB | 15.7 kB |

Flash is 207.6 to 207.8 kB in every step. The Huffman tables (10 kB of the state) have no macro, so about 12 kB is the floor without changing upstream. Not tried: the pixel buffer below 512 entries, and dithered output.

## Progressive JPEGs

A progressive file opens (`type=1`) and is decoded DC-only at 1/8 size whatever scale is asked, as the upstream README documents ("thumbnail (DC-only) decoding of progressive JPEG images"). At full size the 160x120 file therefore yields 300 pixels. Asking for 1/2 yields a 4,800-pixel picture (the library gives the half-size request priority over the forced 1/8), and both builds produce identical pixels in all four cases. No refusal or error code appears.

## If it does not work

**`unknown type name 'uint8x16_t'` when building the Mac reference.** Tag: Third-party behavior. `JPEGDEC.h` defines `HAS_NEON` on arm64 even with `NO_SIMD` set, while `jpeg.inl` includes `arm_neon.h` only without `NO_SIMD`. Use `host/build_mac.sh`, which builds from a scratch copy of the header with the arm64 switches off. It also needs `__MCUXPRESSO` defined (the board build does) so the header does not look for `Arduino.h`.

**A full decode ends with error 2.** Tag: Setup or handling. The file is cut short: `thumb_test.jpg` is a 4032x3024 picture truncated to 20 kB, so only its EXIF thumbnail is decoded.

**The Mac and the board give different pixels (CRC differs in 37 of 62 configurations).** Tag: Setup or handling. The Apple-silicon default build uses NEON and a 64-bit bit buffer; build the reference with `host/build_mac.sh`.

**The host script cannot open the serial port.** Tag: Setup or handling. Set `PROBE_SERIAL` (or `--board-serial`) to your probe's serial number; the port is `/dev/cu.usbmodem<probe serial>1`.

**A progressive JPEG gives a tiny picture.** Tag: Third-party behavior. It is decoded DC-only, as upstream documents.

## Not measured

Power, decode while the UART is busy, speed with the code in RAM, dithered output, and pictures larger than 640x480 (they do not fit in flash as an array next to the test set).

## Put the board back

Restore the flash from the read-back backup you took before flashing:

```bash
python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>
```

then read main flash back and compare. The shipped image is also restorable with the command in `mspm0l2228/AGENTS.md`. This build never writes the boot configuration area.
