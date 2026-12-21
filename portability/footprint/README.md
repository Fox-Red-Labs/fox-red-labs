# Smallest blink each vendor example gives: flash and RAM bytes, nine boards

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes.

TI's smallest ready-made blink takes from 440 bytes of flash on the LP-MSPM0L1306 to 11.5 kB on the LP-CC1354P10-1. RAM runs from 256 bytes to 18.6 kB, most of it stack and heap that the linker file reserves.

Each board builds the blink its vendor ships, at the optimisation level that example's makefile or project sets, with that SDK's own startup code and linker file. The numbers show how much room a vendor's blink takes before you add anything. They do not show how small a blink could be on that chip.

Rebuild the numbers without a board:

```bash
python3 portability/footprint/footprint.py            # every board whose tools you have
python3 portability/footprint/footprint.py mspm0l1306 # one board
python3 portability/footprint/footprint.py --list      # examples and flags, no build
```

The script copies each vendor example into a temporary folder, builds it there with TI Arm Clang, and prints flash bytes, RAM bytes, the stack and heap the linker file reserves, and `MATCH` or `DIFFERS` against the stored result row in `data/results/<board>.csv`. A board whose SDK is not installed prints `not built` and the reason. Nothing is flashed and no probe is touched. It finds the SDKs, SysConfig and the compiler the way `frl` does (TI's install folders, or `FRL_MSPM0_SDK`, `FRL_MSPM33_SDK`, `FRL_F3_SDK`, `FRL_AM13_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG`). The seven boards that rebuilt took about 45 seconds together.

## The table

Flash and RAM are the "used" column of `MEMORY CONFIGURATION` in the linker map (`<name>.map`, written beside the image). The flash region is `FLASH` (`FLASH_BANK0` on the AM13E230). The RAM regions are `SRAM` (`RAM_S` plus `RAM_C` on the AM13E230). The second size command, `tiarmsize <image>`, gives text, data and bss for the same image. On the CC2340R5 and CC2755P10 it reads higher than the map because its text also counts the CCFG (and on the CC2755P10 the SCFG) configuration block that sits outside the flash region.

| Board | Example, under the SDK folder | Compiler, flags | Flash | RAM | Stack and heap inside the RAM figure | Rebuilt 2026-12-19 |
|---|---|---|--:|--:|--:|---|
| LP-MSPM0L1306 | `examples/nortos/LP_MSPM0L1306/driverlib/gpio_toggle_output` (MSPM0 SDK 2.11.00.07) | TI Arm Clang 5.1.1.LTS, `-O2` | 440 | 256 | 256 stack, no heap | 440 and 256, equal to the stored row |
| LP-MSPM0G3507 | `examples/nortos/LP_MSPM0G3507/driverlib/gpio_toggle_output` (MSPM0 SDK 2.11.00.07) | TI Arm Clang 5.1.1.LTS, `-O2` | 472 | 512 | 512 stack, no heap | 472 and 512, equal |
| LP-MSPM0G5187 | `examples/nortos/LP_MSPM0G5187/driverlib/gpio_toggle_output` (MSPM0 SDK 2.11.00.07) | TI Arm Clang 5.1.1.LTS, `-O2` | 528 | 256 | 256 stack, no heap | 528 and 256, equal |
| LP-MSPM33C321A | `examples/nortos/LP_MSPM33C321A/driverlib/gpio_toggle_output` (MSPM33 SDK 1.04.00.00) | TI Arm Clang 5.1.1.LTS, `-O2` | 800 | 256 | 256 stack, no heap | 800 and 256, equal |
| LP-EM-CC2340R5 | `examples/nortos/LP_EM_CC2340R5/drivers/empty` (F3 SDK 9.21.00.36) | TI Arm Clang 5.1.1.LTS, `-Oz` | 5,741 | 10,129 | 1,024 stack and 8,192 heap | 5,741 and 10,129, equal |
| LP-AM13E230 | `examples/driverlib/gpio/gpio_toggle_output` (AM13E230x SDK 26.01.00.03) | TI Arm Clang 5.1.1.LTS, `-O2`, the SDK's prebuilt libraries | 7,152 | 9,189 | 4,096 stack and 4,096 heap | 7,152 and 9,189, equal |
| LP-EM-CC2755P10 | `examples/nortos/LP_EM_CC2755P10/drivers/empty` (F3 SDK 9.21.00.36) | TI Arm Clang 5.1.1.LTS, `-Oz` | 7,169 | 10,357 | 1,024 stack and 8,192 heap | 7,169 and 10,357, equal |
| LAUNCHXL-F2800137 | C2000Ware `driverlib/f280013x/examples/led/led_ex1_blinky`, `CPU1_LAUNCHXL_FLASH` configuration | TI C2000 compiler 25.11.1.LTS, optimisation off (TI's projectspec) | 8,552 | 1,512 | 1,024 stack | Not rebuilt (see below) |
| LP-CC1354P10-1 | `examples/nortos/LP_EM_CC1354P10_1/drivers/empty` (F2 SDK 8.33.00.16) | TI Arm Clang 5.1.1 | 11,780 | 18,999 | stack and heap reservations, sizes not recorded | Not rebuilt: the F2 SDK was not installed |

Rebuilt on an Apple Silicon Mac, macOS 26.5, with SysConfig 1.28.0. The stored rows were measured on an Intel Mac in October 2026. The images are not host-dependent, and 7 of 7 rebuilt boards gave the stored flash and RAM bytes exactly.

## What the RAM column counts

RAM is the number that depends most on the vendor's linker file, so read it with the last column.

- On the four MSPM0 and MSPM33 boards the whole RAM figure is the stack. The example uses no other RAM.
- The CC2340R5 and CC2755P10 linker files reserve 8 kB for a heap and 1 kB for the stack. Without those, the example's own RAM is 0.9 kB on the CC2340R5 and 1.1 kB on the CC2755P10.
- The AM13E230 reserves 4 kB for the stack and 4 kB for a heap. Without them its RAM is 1.0 kB.
- The F2800137 figure counts 1 kB of stack. The register-level version of the same example is 5.2 kB of flash and 2.8 kB of RAM on that board (stored row note).

Flash figures are not equal in kind either. The CC rows build the driver-based `empty` example, which pulls in the SDK's GPIO, power and clock drivers. The MSPM0 and MSPM33 rows call the DriverLib directly. A smaller number means a thinner vendor example, not a better chip.

## Not rebuilt, and why

- **LAUNCHXL-F2800137.** The TI C2000 compiler is installed, but the stored row came from the lab's own project builder, which is not in this copy. No row of the stored build data matches the `CPU1_LAUNCHXL_FLASH` configuration, so the 8.4 kB of flash and 1.5 kB of RAM are stored values that this copy cannot reproduce. Treat them as the least checked row.
- **CC1354P10.** The F2 SDK 8.33.00.16 was not installed on the machine that rebuilt the others. The script has a route for it and prints `not built` when the SDK is missing; that route has not been run.
- **LP-AM263P** is left out. Its LaunchPad boots from external flash, so there is no on-chip flash figure, and its 93.8 kB of RAM holds the program as well as its data.

## Where the stored rows live

Tests `blink_flash_bytes` and `blink_ram_bytes`, variant `bare`, in `data/results/<board>.csv`. Print them from the root of this repository with:

```bash
python3 -c "
import csv,glob
for f in sorted(glob.glob('data/results/*.csv')):
    for r in csv.DictReader(open(f,encoding='utf-8')):
        if r['test'] in ('blink_flash_bytes','blink_ram_bytes') and r['variant']=='bare':
            print(r['board'],r['test'],r['status'],r['value'])"
```
