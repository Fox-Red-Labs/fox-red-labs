# clangd for TMS320F2800137 C28x code on a Mac: compile_commands.json and a shim header

You get a Mac editor (clangd) that can read the C28x code of this repo. A 47-line script writes `compile_commands.json` for the C28x ports, and a 31-line force-included shim header lets the Mac's own clang read the C2000Ware F280013x driverlib. 18 of 23 source files parse with 0 errors, against 11 of 23 with the same include paths and no shim; clangd `--check` reports 0 errors on 3 of 3 files tried. Status: partial. The check missed its own bar (expected 80 percent, got 78.3 percent), and the chip's 16-bit `char` is not modelled: the host's `char` is 8 bits.

Checked 2026-12-14 on one Apple-silicon Mac with Apple clang and clangd 17.0.0, macOS 26.5.1, C2000Ware 26.02.00.00 and Python 3.13 (`logs/tool-versions.txt`); no board or probe was used. Terms: [docs/vocab.md](../../docs/vocab.md). In short: clangd is the language server that editors such as VS Code use for C; `compile_commands.json` tells it which compiler flags each source file needs; a shim is a header that stands in for what the host compiler lacks; a diagnostic is an error or warning shown in the editor; driverlib is TI's C library for the chip's peripherals; an intrinsic is a function name the C28x compiler turns into a chip instruction.

## Why

With the same include paths and no shim, clang reports `typedef redefinition with different types` on 10 of 23 files, and 2 more fail on a missing `finsh.h` (`logs/check-noshim.txt`). The shim stands in for the TI-only keywords and intrinsics, and the script gives each file the right include paths.

## Results

| What | Value | Log |
|---|---|---|
| Source files tried | 23 (the board folders of the `ports/*-c2000` ports and the FOC test files; `littlefs-c2000` left out) | `logs/gen.txt` |
| Clean with the shim (3 runs) | 18 of 23 in each run | `logs/check-shim-run1.txt`, `logs/check-shim-run2.txt`, `logs/check-shim-run3.txt` |
| Clean without the shim, same include paths | 11 of 23 | `logs/check-noshim.txt` |
| clangd `--check` | 0 errors on 3 of 3 files | `logs/clangd-check-cmac-c2000.txt`, `logs/clangd-check-bode-c2000.txt`, `logs/clangd-check-nanomodbus-c2000.txt` |

The 5 that still fail define their own 8-bit types (`typedef unsigned char uint8_t` in the CANopenNode `CO_driver_target.h` and the RT-Thread `rtconfig_project.h`). On the chip `unsigned char` is 16 bits wide, so that is correct there. On the host it fails with `typedef redefinition with different types ('unsigned char' vs 'unsigned short')`, because TI's `hw_types.h` defines a 16-bit `uint8_t`. Nothing in the shim can fix that without editing those headers.

## What the shim does

- Defines `__TMS320C28XX__` so TI's headers skip their C++-only prototypes.
- Declares `uint8_t` and `int8_t` as 16-bit types before `<stdint.h>` and blocks the Mac SDK's 8-bit versions.
- Turns `__interrupt`, `__far` and similar keywords into nothing, and stubs `__disable_interrupts`, `__sinpuf32`, `__byte`, `__byte_peripheral_32` and a few others. `__byte` is a macro that can be assigned to. The stubs are for editor use only and return placeholder values.

The script adds `-DCPU1 -D_LAUNCHXL_F2800137 -DF280013x=1 -DUSE_PLL_SRC_XTAL -DRAM`, the C2000Ware paths, each file's folder and its parent, and for each quoted include the folder that holds it in `third-party/`, `portability/` or the driver tests. `-I` adds folders for headers that are included from another header (FreeRTOS `portmacro.h`, RT-Thread, nanopb output).

## Run it

You need Apple clang and clangd 17 (Xcode command line tools), Python 3 and C2000Ware 26.02.00.00 at `/Applications/ti/c2000ware_core_26_02_00_00` (or set `C2000WARE=<folder>`).

```
cd ports/clangd-c2000 && bash proof.sh
```

It prints four `files=23 clean=N with_errors=M` lines (18, 18, 18, then 11 without the shim), then `cmac-c2000: All checks completed, 0 errors` and the same for `bode-c2000` and `nanomodbus-c2000`, and writes the logs. For your editor, run this from the repo root and point clangd at the result (`--compile-commands-dir=<folder with the file>`):

```
python3 ports/clangd-c2000/host/gen_compile_commands.py -o compile_commands.json ports/cmac-c2000/board
```

It prints `wrote compile_commands.json: 1 files`. The file holds absolute paths, so do not commit it.

A clean result here does not mean the C28x build is clean.

## Limits

- Host `char` is 8 bits: size, overflow, byte-packing and `sizeof(char)` findings are unreliable, and `--check` cannot tell a 16-bit-`char` bug from a correct one.
- Warnings about 32-bit register addresses cast to pointers are switched off (the host has 64-bit pointers).
- Only C files, only the F280013x, only macOS with Apple's clang and clangd 17. No Linux, no CCS projects, no `.syscfg` generated files.
- The shim's intrinsics return placeholder values: reading code works, evaluating it does not.
- Vendor example: none found in the installed C2000Ware 26.02.00.00 and CCStudio 21.0.1: no `compile_commands.json`, no `.clangd` file, and no mention of clangd in C2000Ware (`logs/vendor-search.txt`, 2026-12-14). CCStudio 21.0.1 does bundle clangd and its VS Code extension, which that log lists. We wrote the script and shim. Use it for reading and navigating, not as a substitute for the real build.

Board FAQ and notes: [c2000-launchpad/FAQ.md](../../c2000-launchpad/FAQ.md), [c2000-launchpad/AGENTS.md](../../c2000-launchpad/AGENTS.md).

## FAQ

**Does clangd on my Mac tell me about 16-bit `char` problems?** No. The host `char` is 8 bits and the C28x `char` is 16, so size and overflow findings about `char` are unreliable. Treat a clean `--check` as a navigation aid, not a build.

**Why do 5 files still fail?** They typedef their own 8-bit `uint8_t`, which clashes with the 16-bit one TI's header defines (`logs/check-shim-run1.txt`).

Next: to clear the 5, guard those 8-bit typedefs with `#ifndef` in the CANopenNode and RT-Thread headers, or leave them and read the failures as known.
