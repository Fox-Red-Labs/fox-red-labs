# Class B style self tests for MSPM0, with the names an ST user expects

Portable C self tests of the kind IEC 60730 Annex H asks for: CPU registers, RAM March C-, flash CRC-32, clock against an independent clock, watchdog reset, stack guard, control-flow counter. It is not a certified library and makes no certification claim. An ST design that calls X-CUBE-CLASSB finds its function names in NAME-MAP.md, with thin wrappers in `src/stl_st_names.h`.

Host: 25 of 25 checks passed in each of 3 runs (`logs/host-run1.log`, `run2`, `run3`). The March C- found every injected fault: 2,048 of 2,048 stuck-at-0, 2,048 of 2,048 stuck-at-1, 2,048 of 2,048 each of cannot-rise and cannot-fall, 4,032 of 4,032 address aliases and 8,064 of 8,064 coupling cases, on a 64-word model memory. The CRC equals an independent table-driven Python reference (`host/crc_ref.py`, `logs/crc-reference.txt`) on 4 vectors, and each of 8,192 single-bit flips in 1 kB changes it. The CPU register test is Arm assembly: **builds only**, not run on any chip.

Builds: LP-MSPM0G3507 11.0 kB, LP-MSPM0G5187 11.5 kB, LP-MSPM0L2228 11.6 kB (the L2228 build used a layer copy from the shared working tree that was not yet on main). No board has run an image. Expectations: `EXPECTATION.txt`. Run plan: `RUN-PLAN.md`.

Terms: [vocab](../../docs/vocab.md). **March C-** writes and reads every word up and down in six passes and finds stuck cells, transitions and coupling. **Transparent** means the test saves a chunk, tests it and puts it back, so it can run while the program lives. Checked 2026-12-08 with TI Arm Clang 5.1.1.LTS and MSPM0 SDK 2.11.00.07.

## Use

```text
bash run_host_tests.sh                 host proof, three runs
BOARD=mspm0g5187 bash build_mspm0.sh   image through the stm32hal_on_mspm0 layer
```

## What is here

- `src/`: `stl.h`, the tests, `stl_march.inc` (one March C- body, used on real memory and on the faulty model), `stl_st_names.[ch]`.
- `port/stl_port_mspm0.c`: the chip part. The clock reference is the frequency clock counter counting MCLK over 32 periods of the 32 kHz LFCLK. The watchdog goes through ST's `HAL_IWDG_Init` and `HAL_IWDG_Refresh` (the layer maps them to WWDT0). The reset cause is read once with `DL_SYSCTL_getResetCause`, because reading clears it.
- `board/main.c`: prints `S<n> <row> PASS|FAIL <detail>` at 115200 8N1.

## Limits

- The clock reference is the internal 32 kHz oscillator unless a crystal is fitted, so the tolerance is 10 percent. A tighter check needs a better reference.
- The full March must run before the C runtime, on RAM that holds nothing live. `main.c` runs it on a spare array only; a production start-up hook (`_system_pre_init` on this toolchain) is not written.
- The reference CRC is learned on the first run into a flash word; a production flow patches it after linking.
- PSP and CONTROL are not tested. The watchdog test relies on RAM keeping its marker across a watchdog reset; that is unmeasured.
