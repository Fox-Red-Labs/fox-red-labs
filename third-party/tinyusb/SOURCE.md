# TinyUSB (upstream master, partial copy)

- Origin: https://github.com/hathach/tinyusb, branch `master`
- Commit: `40f7a5c5a8a4df8088fdf422e39dd475701feca7` (2026-12-07)
- Licence: MIT (`LICENSE`; individual files carry MIT notices, some with SPDX headers)
- Kept: `src/` (the stack), `hw/bsp/board_api.h` and `hw/bsp/ansi_escape.h` (the board interface the examples call), `examples/device/cdc_msc/src/` (the CDC + MSC example, unmodified). Everything else (other boards, host examples, docs, tests, submodule libraries) is left out.
- Unmodified. The change that makes the stack run on the MSPM0G5187 is `ports/tinyusb/patches/musb-mspm0g518x.patch`, applied to a build copy.
- Used by: `ports/tinyusb/`
