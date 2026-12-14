# An STM32 open-source FOC library on the LAUNCHXL-F2800137

Short answer: the portable maths of sirojudinMunir/stm32-FOC (MIT) builds for the C28x with one changed line and one preinclude, and the same test vectors give the same outputs on the chip as on a Mac: 14 of 16 lines equal, the other two sums within 0.06 percent. The STM32 HAL PWM driver in the same project is mapped to ePWM calls in the porting tables but not moved: its calls each ran in the building-block suite, not inside this library.

Terms: [vocab](../../docs/vocab.md). Checked 2026-11-13 on one LAUNCHXL-F2800137, C2000Ware 26.02.00.00, cl2000 25.11.1.LTS, `--c11 -O1`, FPU32.

| File | What it is |
|---|---|
| `../../third-party/stm32-foc/` | the upstream files, unmodified (commit `3070769`) |
| `c28x-lut-size.patch` | the one changed line, in `FOC_math.h`: `LUT_SIZE` 4096 to 512. Two tables of 4096 floats are 0x4000 words and the linker file puts `.bss` in one 0x2000-word block ([FAQ](../../c2000-launchpad/FAQ.md#why-does-the-stm32-foc-library-not-link-on-the-f2800137-until-lut_size-is-cut-to-512)) |
| `c28x_preinclude.h` | `typedef unsigned char uint8_t;` for the library files (FOC_math.c uses it for a sector number; [FAQ](../../c2000-launchpad/FAQ.md#why-does-a-library-written-for-arm-fail-on-the-c28x-with-error-20-identifier-uint8_t-is-undefined)) |
| `test_core.c`, `test_host.c`, `test_c28x.c` | one test source for both targets: 7 groups (sine table, Clarke and Park round trip, SVPWM, PI, second-order filter, PLL, sliding-mode observer), 16 output lines |
| `build.sh` | `build.sh host` or `build.sh c28x` |
| `host.log`, `c28x.log` | the two outputs. The first line of `c28x.log`, `host_ms=49`, is the host-side wall time from run to the end-of-test breakpoint, probe latency included (`c2000-launchpad/tools/c2krun.js`), not a measurement of the maths |

Lines changed: 1 of 616 library lines (`FOC_math.c` 248, `pid_utils.c` 146, `pll.c` 50, `sliding_mode_observer.c` 136, `lpf.c` 36). The changed line is in `FOC_math.h`, which is not among the 616 counted `.c` lines. The preinclude adds 1 line of code (3 lines with comments). Image: 87.9 kB `.out`, RAM load (1 kB = 1,024 bytes). More: [experiment write-up](../../docs/experiments/2026-11-13-f2800137-driver-tests-and-foc-math.md), which also holds the 114 driver test cases that passed in 3 of 3 runs (a separate result from this library comparison).

## If it fails

Without the preinclude, cl2000 25.11.1.LTS stops on the first file: `"FOC_math.c", line 156: error: identifier "uint8_t" is undefined` (printed without an error number; the general FAQ entry quotes the numbered form, `error #20`).

Without the `LUT_SIZE` patch, the compile passes and the link fails (checked in a scratch copy, 2026-12-13):

```
"280013x_generic_ram_lnk.cmd", line 50: error: program will not fit into available memory, ...
fails for section ".bss" size 0x4c80 page 0.  Available memory ranges:
RAMLS0       size: 0x2000       unused: 0x2000       max hole: 0x2000
```

Fixes and reasons: [FAQ, Libraries written for 8-bit bytes](../../c2000-launchpad/FAQ.md#libraries-written-for-8-bit-bytes) and [FAQ, an STM32 FOC library's math on the C28x](../../c2000-launchpad/FAQ.md#an-stm32-foc-librarys-math-on-the-c28x).

## What differs between the host and the chip

`pi_sum` 29976 against 29992 and `lpf_sum` 97249 against 97252: sums of 200 values scaled by 1000, so the two builds differ by under 0.1 of a count per value. The cause was not isolated. Suspected: the Mac compiler and the C28x compiler round float operations differently (for example fused multiply-add), or their float library functions differ. What would prove it: print all 200 values on both targets and find the first one that differs, or rebuild the host test with `-ffp-contract=off` and see whether the sums move to 29992 and 97252 ([FAQ](../../c2000-launchpad/FAQ.md#why-do-pi_sum-and-lpf_sum-differ-between-the-mac-and-the-f2800137)).

## What did not move

`lib/DRV8302_Driver/DRV8302.c` calls `HAL_TIM_PWM_Start`, `HAL_TIMEx_PWMN_Start` and writes `TIMx->CCR1..3`, `ARR`, `PSC` directly. The driver is written on STM32 HAL types and register names, so it does not compile for the C28x ([FAQ](../../c2000-launchpad/FAQ.md#why-is-the-drv8302-hal-pwm-driver-not-moved-to-the-f2800137)). `python3 tools/port/tricks.py map third-party/stm32-foc --to f2800137` lists 25 call sites, 9 distinct, all with an entry, and 3 of the 5 idioms with a proven C2000 implementation (start channel, complementary dead band, config channel; the proofs are in `c2000-launchpad/bench/driver-tests/`). Three things are not moved:

- `gpio.write`. Our translation table has no C2000 entry for it.
- `clock.system_config`. The library reads the ST bus clock tree, which has no C2000 counterpart in the table.
- Direct writes to `TIMx->CCRn`. They are not HAL calls, so no table entry covers them; they would need a small shim.

## Not tried

SimpleFOC (C++11) cannot build here. cl2000 25.11.1 compiles C++03 only (`c2000-launchpad/AGENTS.md`; [FAQ](../../c2000-launchpad/FAQ.md#why-does-a-c-library-fail-to-compile-for-the-c28x-with-invalid-storage-class-for-a-template-declaration-or-may-not-have-a-parameter-of-type)). No motor or phase current was involved.
