# FastLED 3.10.9 on the LP-MSPM0G3507 LaunchPad development kit

Yes, with a platform layer of 8 patched upstream files plus 8 new ones. FastLED 3.10.9 builds its four stock examples (Blink, ColorPalette, Cylon, DemoReel100) unchanged for the LP-MSPM0G3507 through this repo's Arduino core, and on the board every pixel buffer, every packed wire frame and every bit stream of 500 shows matches the same effect code built for the Mac, in 3 of 3 runs. A 100-pixel `FastLED.show()` takes 3.57 ms (280 frames a second); the Arduino core's Adafruit_NeoPixel path takes 3.47 ms.

Upstream: FastLED/FastLED, release 3.10.9, commit `dfbe01557ab6d30d0c351fd2838208048cded812`, MIT licence (`third-party/fastled/LICENSE`, kept). Proof logs, three runs of four effects: `logs/proof.log.1.Blink.txt` to `logs/proof.log.3.DemoReel100.txt` (12 files), summary `logs/proof.log`; speed: `logs/bench-fastled_bench.log`, `logs/bench-neopixel_bench.log`. Rebuild: `ports/fastled/build.sh stock`. It needs arduino-cli ([install guide](https://arduino.github.io/arduino-cli/latest/installation/)) and the `foxredlabs:mspm0` core from this repository: run `ports/arduino-core-ti/pack.sh`, serve its `out/` folder (`python3 -m http.server 8765 --directory out`), then `arduino-cli core install foxredlabs:mspm0 --additional-urls http://127.0.0.1:8765/package_foxredlabs_index.json`. The package is not published yet; `ports/arduino-core-ti/README.md` (Install) has the details.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0G3507 FAQ](../../mspm0g3507/FAQ.md). 1 kB = 1,024 bytes. Checked 2026-12-04 with TI Arm Clang through arduino-cli, core `foxredlabs:mspm0`, chip at 32 MHz.

## The line

What existed: FastLED (MIT) has no platform for this chip. In the repo's Arduino library sweep it was the one library that failed to build ("Unknown STM32 core"), because the core reports itself as an STM32F1xx and a PSoC 6 at once.

What was done: a new platform folder `src/platforms/arm/mspm0/` (new files, listed below) and 11 small hunks in 8 upstream files that make FastLED pick it. The output driver packs each frame the way FastLED's own clockless drivers do (colour order, scaling, temporal dithering) and hands the bytes to the core's `psoc6_show()`, the bit-banged WS2812 output the NeoPixel library already uses on PB8. FastLED's code is otherwise untouched.

What broke:
- `uint32_t` is `unsigned int` with this compiler, so FastLED's own 32-bit type names clashed. Cost: a new `int.h`. One hunk in `fl/math/qfx.h` for the same reason.
- The host and board output first differed after about 100 frames. Cause: FastLED turns temporal dithering off while it measures a frame rate below 100 a second, and its frame clock came from the wall clock. Fix: the proof sketches and the Mac harness both use a fixed frame clock (`get_millisecond_timer()`).
- The board's `micros()` loses SysTick ticks while a show runs with interrupts masked, so long shows read too fast. Speed is timed on the Mac from serial markers because the board's `micros()` loses SysTick ticks during a show.
- Flashing printed FRL-E032 twice; `frl verify-image` then read the image back exactly. The restore of the original image failed its verify once and passed on the second try (`logs/restore-try2.txt`: flash and non-main read back and match the backup).

Verdict: runs. The stream is proven by data, not by a pin: see Limits.

## What is here

| Part | File |
|---|---|
| FastLED 3.10.9 source, unchanged (src, four examples, licence) | `third-party/fastled/`, or fetched at the pinned commit by `build.sh stage` when that folder holds only its `README.md` and `LICENSE` |
| New platform files | `board/overlay/src/platforms/arm/mspm0/`: `is_mspm0.h`, `int.h`, `led_sysdefs_arm_mspm0.h`, `fastled_arm_mspm0.h`, `fastpin_arm_mspm0.h`, `pin_mspm0.hpp`, `mspm0_pack.h`, `clockless_arm_mspm0.h` |
| Upstream patch (11 hunks, 8 files) | `board/fastled-3.10.9-mspm0.patch` |
| Build | `build.sh` (`stage`, `stock`, `sketch <dir> <name>`) |
| Proof sketch, effects converted from the stock examples | `test/fastled_proof/`, `test/gen_effects.py` |
| Speed sketches | `test/fastled_bench/`, `test/neopixel_bench/` |
| Mac harness and the scripts that compare | `host/harness.cpp`, `host/build_host.sh`, `host/run_proof.py`, `host/run_bench.py`, `host/waveform_check.py` |
| Logs | `logs/` |

## Changed in upstream

The patch (`board/fastled-3.10.9-mspm0.patch`, 11 hunks) edits 8 upstream files. Every change adds a branch for the MSPM0 platform (`FL_IS_MSPM0`) or removes a type clash; no FastLED behaviour changes.

| Upstream file | What changed |
|---|---|
| `src/fl/math/qfx.h` | Skips the `int` overload of two `operator*` (2 hunks), because `uint32_t` is `unsigned int` with TI Arm Clang and the overload clashes with the 32-bit one. |
| `src/led_sysdefs.h` | Includes the new `led_sysdefs_arm_mspm0.h` for this platform. |
| `src/platforms.h` | Includes the new `fastled_arm_mspm0.h`. |
| `src/platforms/arm/is_arm.h` | Includes `is_mspm0.h` and counts `FL_IS_MSPM0` as an Arm platform. |
| `src/platforms/arm/fastpin_arm.h` | Picks `fastpin_arm_mspm0.h` (the clockless driver writes through the core, so there is no FastPin). |
| `src/platforms/arm/stm32/is_stm32.h` | Stops claiming this core: the TI core defines `STM32F1xx` for another library, but it is not an STM32. |
| `src/platforms/int.h` | Includes the new `int.h` with this compiler's integer types. |
| `src/platforms/pin.h` | Includes the new `pin_mspm0.hpp`. |

The pin is fixed at PB8 (`FL_PIN_CLOCKLESS_1 40`); FastLED's compile-time pin tables are skipped (`FASTLED_NO_PINMAP`). The eight new files are listed in the table above; the patch is applied to a copy at build time, never to `third-party/fastled/`.

## Build and run

```
OUT=<folder> ports/fastled/build.sh stock        # the four stock examples, unchanged
OUT=<folder> ports/fastled/build.sh sketch ports/fastled/test/fastled_bench fastled_bench
```

The proof sketch needs two defines that ride in `CPPX` (the package's `platform.txt` has no extra-flags hook); `host/run_proof.py` and `host/build_host.sh` show the exact command. Flash with `python3 tools/frl/frl.py flash`, then run `host/run_proof.py`.

## Results

Flash and RAM come from the arduino-cli size line and include the core (an empty core sketch is 1.5 kB flash and 2.5 kB RAM).

| Example (stock, unchanged) | Flash | RAM |
|---|---|---|
| Blink | 13.4 kB | 8.1 kB |
| Cylon | 15.9 kB | 8.6 kB |
| DemoReel100 | 19.5 kB | 8.5 kB |
| ColorPalette | 20.0 kB | 8.4 kB |

Proof, 4 effects x 500 shows, 3 runs: the pixel buffer CRC, the packed wire bytes CRC and the SPI1 loopback bit stream match the Mac build in 500 of 500 shows for every effect in every run (12 of 12 example runs pass; `logs/proof.log`). The loopback stream was decoded back to pixel values at 7 sampled shows per run and matched (7 of 7).

Speed: 500 back-to-back `show()` calls, nothing wired, timed on the Mac. Three runs agree within 1 percent.

| Pixels | FastLED | Adafruit_NeoPixel (core) |
|---|---|---|
| 8 | 537 us, 1,863 a second | 558 us, 1,792 a second |
| 24 | 1,037 us, 964 a second | 1,065 us, 939 a second |
| 100 | 3,567 us, 280 a second | 3,466 us, 289 a second |

The wire takes 31.5 us a pixel (42 core cycles a bit at 32 MHz). FastLED adds a 280 us wait after each frame and about 1.4 us a pixel of packing; Adafruit_NeoPixel waits 300 us. The two are within 4 percent at every size.

## Limits

- The pulse widths are not measured on a pin. The design widths (437.5 ns, 875 ns, period 1,312.5 ns) sit inside the WS2812B limits with at least 75 ns of margin (`logs/waveform-design.txt`), but PB8 has no internal capture path here.
- The SPI1 loopback proves the encoder and the stream shape. It does not run the bit-bang assembly that drives the pin.
- FastLED switches temporal dithering on only when it measures 100 or more frames a second, so a real strip's output depends on the frame rate.
- No LED was watched.
- The board's `micros()` is not reliable across a long show (see above).

## Still open

To watch the effect: wire the 24-pixel WS2812B ring: DIN to J2 pin 15 (PB8), ring GND to J2 pin 20 (GND), ring 5V to J3 pin 21 (5V). Flash `DemoReel100` or `Cylon` and watch the effect.

To measure the pulses: with a scope on J2 pin 15 (PB8) and the ring's DIN disconnected, measure T0H, T1H and the period of the `Blink` output against the WS2812B limits.
