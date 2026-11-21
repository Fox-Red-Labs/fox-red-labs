# An STM32 open-source FOC library on the LAUNCHXL-F2800137

Short answer: the portable maths of sirojudinMunir/stm32-FOC (MIT) builds for the C28x with one changed line and one preinclude, and the same test vectors give the same outputs on the chip as on a Mac: 14 of 16 lines equal, the other two sums within 0.06 percent. The STM32 HAL PWM driver in the same project is mapped to ePWM calls in the porting tables but not moved: its calls each ran in the building-block suite, not inside this library.

Terms: [vocab](../../docs/vocab.md). Checked 2026-11-13 on one LAUNCHXL-F2800137 (probe CL371081), C2000Ware 26.02.00.00, cl2000 25.11.1.LTS, `--c11 -O1`, FPU32.

| File | What it is |
|---|---|
| `../../third-party/stm32-foc/` | the upstream files, unmodified (commit `3070769`) |
| `c28x-lut-size.patch` | the one changed line: `LUT_SIZE` 4096 to 512 (two tables of 4096 floats are 16 k words, all the RAM the generic linker file gives) |
| `c28x_preinclude.h` | `typedef unsigned char uint8_t;` for the library files (FOC_math.c uses it for a sector number) |
| `test_core.c`, `test_host.c`, `test_c28x.c` | one test source for both targets: 7 groups (sine table, Clarke and Park round trip, SVPWM, PI, second-order filter, PLL, sliding-mode observer), 16 output lines |
| `build.sh` | `build.sh host` or `build.sh c28x` |
| `host.log`, `c28x.log` | the two outputs |

Lines changed: 1 of 616 library lines (`FOC_math.c` 248, `pid_utils.c` 146, `pll.c` 50, `sliding_mode_observer.c` 136, `lpf.c` 36), plus the 3-line preinclude. Image: 90 kB `.out`, RAM load.

## What differs between the host and the chip

`pi_sum` 29976 against 29992 and `lpf_sum` 97249 against 97252: sums of 200 values scaled by 1000, so the two builds differ by under 0.1 of a count per value. Cause not isolated (float library functions differ between a Mac's libm and the C28x runtime).

## What did not move

`lib/DRV8302_Driver/DRV8302.c` calls `HAL_TIM_PWM_Start`, `HAL_TIMEx_PWMN_Start` and writes `TIMx->CCR1..3`, `ARR`, `PSC` directly. `python3 tools/port/tricks.py map third-party/stm32-foc --to f2800137` lists 25 call sites, 9 distinct, all with an entry, and 3 of the 5 idioms with a proven C2000 implementation (start channel, complementary dead band, config channel; the proofs are in `c2000-launchpad/bench/driver-tests/`). Two idioms have no C2000 implementation yet: `gpio.write` and `clock.system_config` (the library reads the ST bus clock tree). The direct register writes to `TIMx->CCRn` are not covered by any HAL call and would need a small shim.

## Not tried

SimpleFOC (C++11) cannot build here: cl2000 25.11.1 compiles C++03 only (`c2000-launchpad/AGENTS.md`). No motor or phase current was involved.
