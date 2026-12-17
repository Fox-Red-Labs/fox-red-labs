# LVGL 9.6 on the LP-MSPM0G3519, no screen needed

LVGL 9.6.0, with no change to its source, draws a fixed scene (a label, a button, a bar, an arc and a line chart) into a 240 x 135 RGB565 frame (16 bits a pixel, 63.3 kB) held in RAM on the LP-MSPM0G3519, and the frame's CRC-32 checksum matches the one from a Mac build of the same library in 15 of 15 frames over three flashed runs and 200 of 200 frames in a 324 s capture. The image is 136.4 kB of flash (of 512 kB) and 101.2 kB of RAM (of 128 kB). One full-frame render takes 54.2 ms at 80 MHz by the board's own counter; the first frame is done 73.6 ms after clock set-up. **Status: runs**, with one limit: no panel is wired, so nobody looked at the pixels on a screen; they were compared by checksum against the Mac render.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0G3519 FAQ](../../mspm0g3519/FAQ.md). 1 kB = 1,024 bytes. Checked 2026-12-14 with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS and SysConfig 1.26.3 (`logs/tool-versions.txt`), on one LP-MSPM0G3519.

![The scene as the Mac build renders it; the board's frame has the same checksum. Not a photo of the board.](host-render.png)

## Before you flash

The flash step erases the firmware on the board. Back it up first with `python3 tools/frl/frl.py backup --board mspm0g3519 --probe <probe serial>`, and put it back later with `python3 tools/frl/frl.py restore <backup folder>`. `<probe serial>` is the serial that `python3 tools/frl/frl.py detect` prints for your probe.

## Ten-minute path

Run from the top of the repository. You need the board, its USB cable, the MSPM0 SDK, TI Arm Clang and SysConfig ([mac-setup](../../mac-setup/README.md)), and pyserial.

```bash
ports/lvgl-mspm0/build.sh
ports/lvgl-mspm0/host/build_host.sh
python3 -m pip install pyserial
python3 ports/lvgl-mspm0/host/lvgl_host.py --probe <probe serial> --runs 3 --frames 5
```

`build.sh` ends with `built .../lvgl_ram.out`; `build_host.sh` builds the Mac reference renderer. The last command flashes the board for each run, reads the console at 115200 baud, and ends with `TOTAL 15 of 15 frames match the Mac render (PASS)`. Each frame line looks like this:

```text
LVGLRAM n=0 crc=AF9C62C2 bytes=64800 first_us=73641 render_us=54222 flush=7 crc_us=25202 batch10_us=542563
```

`first_us` runs from the start of the SysTick counter (after clock set-up) to the end of the first render. `render_us` is one full-frame render after a forced redraw of the whole screen. `flush` is the number of strips LVGL handed to the flush callback (it copies each strip into the RAM frame): 7 strips of 20 rows, the last one 15. `crc_us` is the CRC-32 time, and `batch10_us` is ten more renders back to back.

## What is here

| Part | File |
|---|---|
| LVGL v9.6.0 (MIT), shared by every board | `third-party/lvgl/` |
| LVGL configuration, the same on the board and the Mac | `board/lv_conf.h` |
| The scene | `board/scene.c` |
| Board layer (125 lines): clock and UART0 set-up, SysTick tick, flush callback, CRC-32, one line a second | `board/main.c`, `board/crc32.h`, `board/lvgl_ram.syscfg` |
| Builds | `build.sh`, `host/build_host.sh` |
| Mac reference renderer and proof script | `host/host_render.c`, `host/lvgl_host.py` |
| Logs | `logs/` |

## Measured

| What | Number | Method | Limit |
|---|---|---|---|
| Frame CRC against the Mac build | 15 of 15 (3 runs of 5), then 200 of 200 | CRC-32 of the whole frame, board against `host_render` (`logs/runs-summary.txt`, `logs/clock-fit-summary.txt`) | Same config, scene and strip height on both sides; the check cannot see a difference both builds share |
| Flash | 136.4 kB at -Os; 129.3 kB at -Oz; 179.2 kB at -O2; 115.1 kB at -Os with this repository's optional size patch | `tiarmsize` and the linker map (`logs/size.txt`) | Only the -Os image ran; the others were built, not run |
| RAM | 101.2 kB: 63.3 kB frame, 24 kB LVGL heap, 9.4 kB strip buffer, 4 kB stack, 0.5 kB other | Linker map, recomputed in `logs/ram-breakdown.txt` | The heap peak was not read; 24 kB was enough for this scene |
| Full-frame render | 54.22 ms (54.222 or 54.223 in all 200 frames); ten renders 542.56 ms | SysTick down-counter in microseconds | Counter accuracy: see the clock row |
| First frame | 73.64 ms | Same counter | Excludes reset, clock set-up and panel start-up |
| Clock | Over 324 s the board's counter read 0.32 percent more time than the Mac | Line fit through 200 timestamps (`logs/clock-fit-summary.txt`) | Three earlier 7 s windows gave the opposite direction; see the FAQ |

The render time came in under the 150 to 400 ms expected (`EXPECTATION.txt`), so the Mac's clock also timed the gap between console lines, which holds ten renders, one render, the CRC, the print and a 1 s wait. Over 324 s that agrees with the board's counter to 0.3 percent. The earlier panel demo (`mspm0g3507/lvgl-g3507/README.md`) used a different scene and SPI transfer, so its times do not compare.

## What the port changes

Nothing in `third-party/lvgl/` was changed. `board/lv_conf.h` comes from this repository's LVGL configuration for the LP-MSPM0G3507, with the size-patch switch (`LV_DRAW_SW_SLIM`) left at 0 so the drawing is upstream's, the slider and switch widgets off, and the heap size given on the command line. `strnlen` is defined in `board/main.c` because TI's C library does not declare it. The frame does not fit one 64 kB SRAM bank: frame, heap and strip buffer alone are 96.7 kB. The two banks are contiguous (0x20200000 to 0x2021FFFF), so `build.sh` joins them in the linker script.

## What this does not show

- No panel, no touch, no DMA copy: nobody looked at the scene on a screen. A flush callback that sends strips over SPI to a panel is not written.
- The scene is static, so animation and input are not tested.
- The early clock windows disagree with the long one (FAQ below), so the 54.2 ms is certain to within about 1 percent, not better.

## FAQ

### Start-up hangs in `SYSCFG_DL_SYSCTL_CLK_init`. What do I change?

Set `SYSCTL.validateClkStatus = false` in `board/lvgl_ram.syscfg`. The suspected cause is an earlier program that left the 32 kHz crystal on, so the check for the internal low-frequency oscillator never passes until a boot reset. With the check off, the 80 MHz clock set-up completes and the image ran in every run above.

### The 7 s timing windows and the 324 s window disagree. Which one is right?

Not explained. Three 7 s windows gave Mac time over board time of 1.009 to 1.010 (the board counter looked about 1 percent slow, `logs/runs-summary.txt`); the 324 s window gave a Mac-to-board ratio of 0.9978 (0.2 percent, `mac_clock/board_clock` in `logs/clock-fit-summary.txt`) and a line-fit slope of 0.99676 (0.32 percent, `fit_slope` in the same log; the board counter read fast either way). Oscillator warm-up is a guess, not a measurement. Trust the 324 s figure and expect up to 1 percent error in the render time.

### The link fails because `.bss` does not fit `SRAM_BANK0`.

Join the two banks: `build.sh` rewrites the linker script so `SRAM_BANK0` is 0x20000 long and drops `SRAM_BANK1`. The generated linker script describes 64 kB of RAM per bank. `logs/ram-breakdown.txt` has the sizes.

## Source and license

This port builds LVGL v9.6.0 (MIT, `third-party/lvgl/LICENCE.txt`; commit and source in `third-party/lvgl/SOURCE.md`). The upstream source sits in `third-party/lvgl/`; `board/lv_conf.h` is derived from LVGL's configuration template, and no other file in this folder is upstream code. A product that ships this code distributes code under the MIT license, and its maker reads the license terms.

Next: for the board's other known traps, read the [LP-MSPM0G3519 FAQ](../../mspm0g3519/FAQ.md).
