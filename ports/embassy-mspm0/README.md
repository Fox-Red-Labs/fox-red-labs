# Embassy (async Rust) on the LP-MSPM0C1104

Yes. Embassy's MSPM0 HAL runs two async tasks on the LP-MSPM0C1104 LaunchPad development kit, a chip with 16 kB of flash and 1 kB of RAM. The program is 7,112 bytes (6.9 kB) of flash (43 percent) and 448 bytes of static RAM; 200 of 200 serial command round trips were right in each of 3 runs, and the LED toggled 60 or 61 times in 30 s on a 500 ms Embassy timer. 1 kB = 1,024 bytes. Checked 2026-12-04 on one board (probe firmware as shipped), rustc 1.100.1.

Embassy is a community project (embassy-rs, MIT OR Apache-2.0), not a TI product. Upstream: `https://github.com/embassy-rs/embassy`, commit `55e5cfcfbd070dd195951201c6898e7ace3ec103` (read 2026-12-04; the `embassy-mspm0` crate name on crates.io is an empty placeholder, so the program depends on the git commit). This folder holds only our program; Embassy is not copied here.

## What is here

| Path | What |
|---|---|
| `c1104/src/bin/proto.rs` | The program: task `blink` toggles PA22 every 500 ms; task `serial` answers a line protocol on UART0 (PA27 TX, PA26 RX, 115200 8N1) |
| `c1104/Cargo.toml`, `Cargo.lock`, `memory.x`, `build.rs`, `.cargo/config.toml` | Workspace pinned to the commit; 16 kB flash and 1 kB RAM |
| `host/check.py` | Host script: round trips, toggle count, tick drift (a 60 s two-point reading) |
| `host/tick_fit.py`, `host/clock_fit.py`, `host/ntp_fit.py` | Line fits of `Instant::now()`, of the C image's counters, and of the Mac's clock |
| `clockcheck/` | Plain C image (LFCLK timer, BUSCLK timer, frequency clock counter, SysTick probe) and `build.sh` |
| `build.sh` | Build and size |
| `logs/` | Three check runs, the clock fits, build logs, upstream sizes |
| `EXPECTATION.txt`, `EXPECTATION-second-look.txt` | What was expected before the measurements |
| `RESULTS-ROWS.csv` | The measured rows |

## Install

Rust is not on a fresh Mac. The install used `rustup`'s documented script with the minimal profile and the `thumbv6m-none-eabi` target, with the toolchain and cargo home in folders outside the home folder and no shell profile edited:

```
RUSTUP_HOME=<rust-root>/rustup CARGO_HOME=<rust-root>/cargo sh rustup.sh -y --profile minimal -t thumbv6m-none-eabi --no-modify-path
```

rustc 1.100.1 (2026-11-25), cargo 1.100.1. `<rust-root>` is any folder with about 3 GB free (Rust 0.6 GB, crates, three upstream builds and ours). The target must be set in `.cargo/config.toml`: without it cargo builds for the Mac and fails with "invalid Mach-O section specifier" in the register crate.

## Build and run

```
RUST_ROOT=<rust-root> bash ports/embassy-mspm0/build.sh          # builds and prints the size
python3 ports/embassy-mspm0/host/check.py --port <port>          # needs pyserial; <port> is /dev/cu.usbmodem<probe serial>1
```

A good run prints `PASS round trips 200/200` and `PASS toggle count`.

## The program

Commands end in a line feed; each reply is one line.

| Command | Reply |
|---|---|
| `ping` | `pong` |
| `count` | LED toggles so far |
| `ticks` | Embassy `Instant::now()` in microseconds |
| `led on`, `led off` | `ok`; sets PA22 |
| `led` | `1` or `0`, read back from the pin's input register |
| anything else | `err` |

The UART uses the HAL's interrupt-driven buffered driver (16 B receive and 24 B transmit buffers). The LED pin is a `Flex` pin in input-and-output mode so one pin can be driven and read back. The read-back goes through the chip's input stage; the LED was not watched.

## Results

Flash is text plus data, RAM is data plus bss, both from TI Arm Clang's `tiarmsize` on the ELF. rustc `opt-level = "z"`, link-time optimisation, `panic = "abort"`.

| Program | Flash | Static RAM |
|---|---|---|
| Our line-protocol program | 6.9 kB | 448 B (576 B left for the stack) |
| Upstream `mspm0c1104` blinky, unchanged | 6.9 kB | 148 B |
| TI's C `gpio_toggle_output` blink (`data/results/mspm0c1104.csv`) | 424 B | 64 B |

The Rust blink is about 17 times the size of the C blink. The time driver, the executor, the GPIO and clock set-up, and the panic path are in the image; the C blink has none of them. Upstream's blinky also carries defmt, the logging crate, which needs a probe-rs RTT reader this bench does not have.

Host script, three runs (`logs/check-run1.txt` to `3`):

| Check | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| 200 round trips, every reply checked | 200 | 200 | 200 |
| Median round trip | 1.6 ms | 1.6 ms | 1.5 ms |
| Worst round trip | 28.6 ms | 3.0 ms | 6.1 ms |
| LED toggles in 30 s (60 expected) | 60 | 61 | 60 |
| `Instant::now()` against the Mac clock, two points 60 s apart | +0.571 percent | +0.567 percent | +0.566 percent |

The 61 is a window-edge count (the check allows plus or minus 1.5). One toggle is 1.7 percent of a 30 s window, so the toggle count cannot show a rate error under about 2 percent. The 60 s two-point reading of `Instant::now()` is also loose: with a 2 ms round trip it still spans +0.55 to +0.62 percent from window to window.

## The clock, traced

`Instant::now()` and the 500 ms timer both run 0.58 percent fast against the Mac, and they agree with each other. The cause is the chip's low-frequency oscillator (LFOSC, the 32 kHz clock Embassy's timer counts), which runs at about 32,958 Hz instead of 32,768 Hz. It is inside the data sheet's tolerance. No software error was found.

What to do about it: to keep time to better than 0.5 percent, count against a known reference once and scale (the chip's frequency clock counter, FCC, does this against an external pulse), or use the crystal input (LFXT) on a board that has one; this LaunchPad kit has none on the MCU. The rest of this section is the evidence.

| Measurement | Result | Log |
|---|---|---|
| `Instant::now()` against the Mac, line fit through 331 samples over 660 s | +0.5842 percent (std error 0.5 ppm; fitting on send time, midpoint or receive time gives the same slope) | `logs/tick-fit-run1.txt` |
| LED toggle rate, same run | 2.0117 per second = 497.09 ms each, +0.585 percent; 1,328 toggles in 660 s where 1,320 are expected on the Mac clock, and 1,328 in 663.9 s of Embassy time | `logs/tick-fit-run1.txt` |
| C image, LFCLK timer (TIMG14, the timer Embassy uses) against the Mac | +0.581 and +0.583 percent in two 660 s runs (32,958.3 and 32,959.1 Hz) | `logs/clock-fit-run1.txt`, `run2.txt` |
| C image, BUSCLK timer (TIMG8, from SYSOSC) against the Mac | +0.543 and +0.549 percent (24,130,279 and 24,131,807 Hz) | same |
| C image, frequency clock counter, SYSOSC cycles per 32 LFCLK periods (about 587,000 readings each) | 23,428.5 and 23,429.5 per reading, a ratio of 732.140 and 732.173 against 732.422 nominal: LFCLK is 0.034 to 0.039 percent faster than SYSOSC relative to nominal, so both oscillators run fast: LFCLK by 0.58 percent and SYSOSC by 0.54 percent | same |
| The Mac's clock against network time (SNTP, 154 answers over 652 s) | +6 ppm, std error 4.5 ppm | `logs/ntp-fit-run1.txt` |

What follows from it:

- **Arithmetic.** The time driver runs TIMG14 from LFCLK with the clock divider at 1 and the prescaler at 0, and counts 32,768 ticks a second (the `tick-hz-32_768` crate feature). `embassy-time` converts ticks to microseconds as `ticks * 15625 / 512` (the 64-bit tick count, after dividing out the common factor 64 of 32,768 and 1,000,000), and a 500 ms wait is exactly 16,384 ticks. There is no rounding step that gives a fixed offset (under 1 microsecond a read). The `Instant::now()` and the toggle rate being equal is therefore expected.
- **Host.** A constant USB latency moves only the intercept of the fit. The round trip is a median 2.2 ms (95 percent under 2.3 ms; one outlier of 48 ms), and the Mac's clock agrees with network time to 6 ppm. The host is not the cause.
- **Oscillators.** Both are above nominal by about the same amount, and the on-chip ratio between them (the frequency clock counter, FCC, counts SYSOSC cycles, the chip's main internal oscillator, per 32 LFOSC periods; FCC and the two timers agree to 0.003 percent) matches what the Mac sees.
- **Limits.** LFOSC is specified at 32,768 Hz with plus or minus 3 percent from -40 to 85 degrees C (data sheet SLASF90E, September 2026, section 7.9.2, "LFOSC accuracy"). SYSOSC with the frequency correction loop off is specified at plus or minus 2.5 percent over -40 to 125 degrees C (section 7.9.1; `SETUSEFCL=0` leaves the loop off, `SYSOSCCFG.FREQ=00` selects 32 MHz); the C image does not turn the loop on. +0.58 and +0.54 percent are inside both. The reason the two sit so close together on this one board was not found; no other board was measured, so this is not shown to be common to the family.

The line-fit method is `host/tick_fit.py` (Embassy over the serial port) and `host/clock_fit.py` (the C image in `clockcheck/`, read from RAM over the debug port); `host/ntp_fit.py` checks the Mac. The Embassy `host/check.py` toggle count is kept as a function check only.

## SysTick on this chip

The SysTick registers read 0 and ignore writes, from the running program (it wrote `LOAD`, `VAL` and `CTRL = 5` and read `CTRL` back as 0) and from the debugger with the core running (`logs/second-look-systick-probe.txt`; `CPUID` reads 0x410CC601, a Cortex-M0+). The data sheet (SLASF90E) does not list a system tick timer anywhere in its CPU section (8.1) or feature list. The C-series technical reference manual (SLAU893C, section 3.4.2) describes one (24-bit, clocked by MCLK, `SYST_CALIB` not implemented) and the SDK header names `SysTick_IRQn`. On this part the timer is not there; the manual's section does not apply to it. That matches `mspm0c1104/FAQ.md`.

## Build only: the L2228 and G3519 examples

Upstream examples for those chips build unchanged (`logs/up-*.log`). Sizes, text plus data and bss, in bytes, defmt included:

| Example | MSPM0L2228 flash / bss | MSPM0G3519 flash / bss |
|---|---|---|
| blinky | 10,876 / 1,100 | 10,876 / 1,100 |
| button | 9,456 / 1,124 | 9,456 / 1,124 |
| clk_out | 11,192 / 1,108 | 11,196 / 1,108 |
| uart | 13,516 / 1,088 | 13,520 / 1,088 |
| wwdt | 11,540 / 1,116 | 11,560 / 1,116 |
| trng | 14,368 / 1,192 | none upstream |

C1104 upstream, same method: blinky 7,016 / 148, button 7,132 / 172, clk_out 7,124 / 148, uart 6,620 / 132, wwdt 7,332 / 164. Those two boards were not flashed. Their flash images are not checked against each board's own memory map here; the examples target the chip's full flash.

## Which drivers exist, and which peripherals have none

At the pinned commit `embassy-mspm0/src` has: `adc`, `dma`, `executor`, `gpio`, `i2c` (controller), `i2c_target`, `low_power`, `mathacl`, `sysctl`, `tim` (with `simple_pwm`), `time_driver`, `trng`, `uart` (blocking and buffered) and `wwdt`. No SPI, no CRC, no comparator, no DAC, no CAN, and nothing for the AES block, the LCD controller or the RTC. From the register crate's peripheral list for each chip:

| Chip | Peripherals with no Embassy driver |
|---|---|
| MSPM0C1104 | SPI, CRC, VREF (set up only inside the ADC driver), event fabric; the debug and flash controllers are not meant to have one |
| MSPM0L2228 | SPI (2), CRC, COMP, LCD, AESADV, KEYSTORECTL (key store), LFSS (the low-frequency subsystem) |
| MSPM0G3519 | SPI (3), CRC, COMP (3), DAC, CANFD (2), AESADV, KEYSTORECTL, RTC_B, LFSS |

On the C1104 the UART driver exists but the 1 kB RAM sets the limit: an async DMA UART or an I2C buffer set competes with a 576-byte stack. SPI is the largest missing piece on all three chips. The register data for all peripherals is in the generated `mspm0-metapac` crate, so a driver can be written without new register work.

## The line

No Rust example was found in the MSPM0 SDK 2.11.00.07; Embassy's `examples/mspm0c1104` is community work and the only Rust path found. What existed: five upstream C1104 examples that build as shipped but report over defmt/RTT and expect probe-rs. What was done here: a program with the same HAL that reports over the board's serial port and checks itself from the host. Problem: the write truncation, below. Verdict: Embassy is usable on this chip for GPIO, timers and UART within its 1 kB of RAM, at about 7 kB of flash for the runtime; nothing beyond GPIO, timers, UART, ADC, I2C and the watchdog has a driver.

## Flashing and the board

Flashed with xPack OpenOCD 0.12.0 through the LaunchPad kit's built-in probe: `openocd -f interface/xds110.cfg -c "adapter serial <probe serial>" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c init -c "reset halt" -c "program <image> verify" -c "reset run" -c shutdown`; no mass erase and no boot-area write. The serial console is that probe's USB serial port, so no wires. `tools/preflight_image.py mspm0c1104` found no problem before the flash. The board runs this program afterwards. Restore: write back the backup taken before the first flash (`frl backup`, main flash 16,384 bytes (16 kB) read twice, identical) or `mspm0c1104/data/oob-flash.bin`, then `reset run`.

## Changes to upstream

None. Embassy is used as a git dependency; the three example folders (C1104, L2228, G3519) were built from a plain clone.

## If it does not work

**`cargo build` fails with "invalid Mach-O section specifier" in the register crate.** Cause: cargo is building for the Mac, because the target is not set. Fix: keep `.cargo/config.toml` (it sets `thumbv6m-none-eabi`) and install that target.

**Replies come out truncated (`o` for `ok`).** Cause: the HAL's `write()` returns how many bytes it took, which is fewer than offered where its ring buffer wraps. Fix: write the reply in a loop until all bytes are taken.

**`AtomicU32::fetch_add` does not compile.** Cause: the Cortex-M0+ has no atomic read-modify-write. Fix: with one writer, use a load and a store, as the toggle counter does.

**SysTick registers read 0.** Cause: this chip has no system tick timer (see above). Fix: use a peripheral timer, as Embassy's time driver does (TIMG14).

**`build.sh` stops at "set RUST_ROOT".** Cause: the variable is required. Fix: point it at the folder that holds rustup, cargo and target.

**The clock reads 0.58 percent fast.** Cause: the low-frequency oscillator, inside the data sheet's tolerance (see "The clock, traced"). Fix: count against a known reference once and scale.
