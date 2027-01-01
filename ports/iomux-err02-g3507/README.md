# IOMUX_ERR_02 on the LP-MSPM0G3507: pin-control reads above 40 MHz

No wrong read showed up on this unit. TI's errata document for the MSPM0G3x0x family ([SLAZ742H](https://www.ti.com/lit/er/slaz742/slaz742.pdf), advisory IOMUX_ERR_02) says IOMUX (pin-control) register reads may return incorrect values when the CPU clock exceeds 40 MHz. This port read them 125.2 million times with the CPU at 80 MHz, in 3 runs of 3 rounds, and every read matched the reference value. A second program on 2026-12-20 mixed 72 million reads with writes, the way a driver reconfigures a pin, and every read matched too.

The 32 MHz image read 120.6 million times with no error either, and a control register outside the IOMUX gave none. This is one result on one unit, die revision C (`DEVICEID.VERSION` 2; the advisory lists revisions B, C and D), with temperature and supply not measured. It does not show the erratum is absent or safe to ignore; these access patterns did not trigger it here.

```text
IOMUX-PROBE cpuclk=80000000
TEST plain60 reads=1800000 bad=0
TEST ldm4 reads=1800000 bad=0
TEST vote3 reads=1800000 bad=0
TEST after-switch reads=512000 bad=0
```

Terms: [vocab](../../docs/vocab.md). **PINCM** registers hold one pin's setting each. **MCLK** is the CPU's main clock; **SYSOSC** is the on-chip 32 MHz oscillator and **SYSPLL** makes 80 MHz from the 40 MHz crystal. 1 kB = 1,024 bytes.

Writing the image replaces the program in main flash. Step 2 below backs the board up first and step 3 restores that backup, so the board returns to what it held. NONMAIN is read, never written (`build.sh` stops if the map uses it).

## The board

| Part | Fact | Read from |
|---|---|---|
| Chip | MSPM0G3507, Arm Cortex-M0+, up to 80 MHz, 128 kB flash, 32 kB RAM | `mspm0g3507/AGENTS.md` |
| 80 MHz clock | 40 MHz crystal on PA5 and PA6, PLL, `CPUCLK_FREQ` 80,000,000; clock status register 0x22200B10 | `logs/run-80mhz-1.txt`, `board/iomux-80mhz.syscfg` |
| 32 MHz clock | SYSOSC default, `CPUCLK_FREQ` 32,000,000; clock status register 0x02007800 | `logs/run-32mhz-1.txt` |

## What it does

The image takes a reference value for PINCM1 to PINCM60, then reads them again and again without writing any, and counts reads that differ. In the 80 MHz image the reference is taken with MCLK switched to SYSOSC, as the advisory's workaround 2 says. Each round prints one line per test:

| Test | What it reads | Reads a round |
|---|---|---|
| `plain16` | the first 16 registers in turn | 1,600,000 |
| `plain60` | all 60 in turn | 1,800,000 |
| `plain60-uart-busy` | all 60 while the UART sends | 1,800,000 |
| `back2back-PINCM21` | PINCM21 (PA10) in a row | 1,000,000 |
| `ldm4` | four registers per instruction (`ldm`), 60 registers | 1,800,000 |
| `vote3` | every register read 3 times, the value two of them agree on (the majority vote from Embassy issue 7493, not the advisory's workaround 3, which was not run); counted once, so 5.4 million physical reads | 1,800,000 |
| `control-GPIOA-DOE` | a register outside the IOMUX, the GPIO A output-enable | 1,800,000 |
| `workaround2` (80 MHz image only) | all 60 with MCLK on SYSOSC | 1,800,000 |
| `after-switch` (80 MHz image only) | 64 reads of 4 registers right after MCLK goes from SYSOSC back to the PLL, 2,000 times | 512,000 |

`ldm` fills registers in number order, so the four variables in the `ldm4` test are pinned to r0 to r3 (`board/main.c`). Without the pin the compiler picks other registers and the test reports wrong values that do not come from the chip.

The second program, `board/main2.c`, writes as well as reads. It uses PINCM30 (PB13) and PINCM31 (PB14), two spare header pins, and every value it writes has PC = 0, so neither pin is connected to a function. The value each written pattern reads back is taken first with MCLK on SYSOSC.

| Test | What it does | Reads a round |
|---|---|---|
| `altcomp` | two registers holding nearly opposite bits, read in turn | 2,000,000 |
| `write-read` | writes one of 8 patterns, reads it straight back | 1,000,000 |
| `rmw` | reads, compares with a copy kept in software, changes one bit in the copy, writes the copy (the read-then-write order of a driver's read-modify-write) | 1,000,000 |
| `after-gpio` | reads a GPIO register, then the PINCM register | 2,000,000 |
| `twice-first`, `twice-second` | the advisory's workaround 3: interrupts off, two reads in a row; the first and the second are counted apart | 1,000,000 each |
| `control-GPIOA-DOE` | the control register | 2,000,000 |

## Build and run

1. Build both images (no probe touched):

   ```bash
   bash ports/iomux-err02-g3507/build.sh
   python3 tools/preflight_image.py mspm0g3507 ports/iomux-err02-g3507/out-80mhz/iomux.out
   ```

   Sizes and the `cpuclk` values: `logs/size-80mhz.txt`, `logs/size-32mhz.txt`. For the second program: `MAIN=main2.c TAG=mix bash ports/iomux-err02-g3507/build.sh` writes `out-80mhz-mix/` and `out-32mhz-mix/`; flash one and capture with `run3.sh <probe serial> mix80mhz`.
2. Back up the board, write the image, and capture three runs with a reset before each (needs pyserial):

   ```bash
   python3 tools/frl/frl.py backup --board mspm0g3507 --probe <probe serial>
   python3 tools/frl/frl.py flash --board mspm0g3507 --image ports/iomux-err02-g3507/out-80mhz/iomux.out --probe <probe serial>
   bash ports/iomux-err02-g3507/host/run3.sh <probe serial> 80mhz
   python3 ports/iomux-err02-g3507/host/summarize.py ports/iomux-err02-g3507/logs/run-80mhz-*.txt
   ```

   Each run should show `bad-total 0`.
3. Put the board back: `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>` (ends `OK: restored and read back`, `logs/backup-restore.txt`).

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| IOMUX reads with the CPU at 80 MHz | 125.2 million, 0 wrong | 3 runs of 3 rounds, all tests above except `workaround2` and `control-GPIOA-DOE`, `vote3` counted as 3 reads | measured | `logs/summary.txt`, `logs/run-80mhz-1.txt` to `run-80mhz-3.txt` |
| IOMUX reads with MCLK on SYSOSC (workaround 2) | 16.2 million, 0 wrong | same runs | measured | `logs/summary.txt` |
| IOMUX reads with the CPU at 32 MHz | 120.6 million, 0 wrong | 3 runs of 3 rounds, all tests above except `control-GPIOA-DOE` (and `workaround2`, `after-switch`, which that image lacks), `vote3` counted as 3 reads | measured | `logs/summary.txt`, `logs/run-32mhz-1.txt` to `run-32mhz-3.txt` |
| Control register reads, each image | 16.2 million each, 0 wrong | same runs | measured | `logs/summary.txt` |
| Reads right after the clock switch to the PLL | 4.6 million, 0 wrong | 18,000 switches in the 9 rounds | measured | `logs/summary.txt` |
| Reads mixed with writes, CPU at 80 MHz | 72 million, 0 wrong | 3 runs of 3 rounds of `board/main2.c`, 2026-12-20; `control-GPIOA-DOE` not counted | measured | `logs/summary-mix.txt`, `logs/run-mix80mhz-1.txt` to `run-mix80mhz-3.txt` |
| Reads mixed with writes, CPU at 32 MHz | 72 million, 0 wrong | the same, 32 MHz image | measured | `logs/summary-mix.txt` |
| Die revision | C (`DEVICEID` 0x2BB8802F, `VERSION` 2) | printed by `board/main2.c` | measured | `logs/run-mix80mhz-1.txt` |
| Flash, 80 MHz image | 7.3 kB text, 1.0 kB bss | linker output, -Os | measured | `logs/size-80mhz.txt` |

Each run is a reset, then three rounds, then the capture stops.

One miss against `EXPECTATION-2026-12-20.txt`: a round of `board/main2.c` at 80 MHz took 4.4 s, about 3 s expected (`logs/run-mix80mhz-1.txt`); the cause was not checked. Three misses against `EXPECTATION.txt`, written before the first flash. Round time: under 2 s expected at 80 MHz, about 8 s measured (`logs/run-80mhz-1.txt`: `ROUND 1` at 1.23 s, `ENDROUND` at 9.17 s). Flash: 6 to 7 kB expected, 7.3 kB measured. RAM: under 1 kB expected, 1.03 kB of bss measured (`logs/size-80mhz.txt`). The cause of none was checked. `logs/run-32mhz-2.txt` shows two banners and a repeated `ROUND 1` (1.67 s and 1.88 s); the read counts are unaffected and the cause is not explained.

## Limits

- One LP-MSPM0G3507 on a USB supply, flash-resident code, die revision C; revisions B and D were not run. Temperature and supply were not measured. A bad read may need heat, cold or a low supply; this run cannot say.
- [Embassy issue 7493](https://github.com/embassy-rs/embassy/issues/7493) is about reads while pins are reconfigured; TI's advisory names only reads above 40 MHz. `board/main2.c` covers that mix on two registers, PINCM30 and PINCM31, not on all 60.
- The reference value comes from a read at 32 MHz (majority of 9). A wrong value that was stable across all reads would pass; the banner of `logs/run-80mhz-1.txt` shows PINCM1 0x04000081, PINCM21 0x00000082, PINCM22 0x00040082, which match `board/iomux-80mhz.syscfg`.
- A second report, the LIN compare interrupt rate ([libxr issue 366](https://github.com/xrobot-org/libxr/issues/366)), was not run here: it needs the LIN module configured as that project does, and no part of this port covers it.

## If you see this

| What you see | Do this |
|---|---|
| `FRL-E032 programming did not verify` | Run `frl verify-image` with the same image ([`FAQ.md`](../../mspm0g3507/FAQ.md)); none appeared here |
| No `IOMUX-PROBE` line | Run `host/run3.sh`, which resets the board with the port already open |
| `ldm`-based read test shows wrong values on every pass | Pin the output variables to r0 to r3 (see What it does) |
| Nothing on the port after a flash | `python3 host/reset.py <probe serial>` resets through the probe without writing flash |

Checked 2026-12-14 and 2026-12-20 on macOS 26.5.1 with one LP-MSPM0G3507 (probe serial `<probe serial>`), TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, OpenOCD xPack 0.12.0+dev (`logs/tool-versions.txt`). Erratum source: MSPM0G3x0x, MSPM0G1x0x, MSPM0G3x0x-Q1 Microcontrollers Errata, SLAZ742H, IOMUX_ERR_02. Expectation: `EXPECTATION.txt`, `EXPECTATION-2026-12-20.txt`. Rows: `RESULTS-ROWS.csv`. Board facts: [`mspm0g3507/AGENTS.md`](../../mspm0g3507/AGENTS.md), [`mspm0g3507/FAQ.md`](../../mspm0g3507/FAQ.md).

Next: if your design reads PINCM registers above 40 MHz, keep the advisory's workaround 2 around the reads, and run `frl` on your own image using the steps above.
