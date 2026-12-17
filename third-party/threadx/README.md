# Eclipse ThreadX 6.5.2 (upstream, unchanged)

The ThreadX real-time kernel from https://github.com/eclipse-threadx/threadx, MIT licence (`LICENSE.txt`).

| Field | Value |
|---|---|
| Source | `git clone --depth 1 --branch v6.5.2.202603b_rel https://github.com/eclipse-threadx/threadx` |
| Tag, commit | `v6.5.2.202603b_rel`, `b2868c3d2849aab95d04cedcf8885d3f81798c86` (version 6.5.2, build 202603, hotfix b, from `common/inc/tx_api.h`) |
| Fetched | 2026-12-05 |
| Copied | `common/` (kernel source), `ports/cortex_r5/ac6/` (the Cortex-R5 port for Arm Compiler 6, with its example build and `sample_threadx.c`), `ports/cortex_m0/gnu/` (`src`, `inc`, `readme_threadx.txt`; added 2026-12-14 for `ports/threadx-mspm0/`), `LICENSE.txt` |
| Not copied | the other ports, `common_smp`, tests, docs, samples, utilities |

## Changes to upstream

None. `ports/threadx-am243/` builds these files as shipped and adds its own board layer beside them.
