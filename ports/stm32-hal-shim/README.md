# Libraries written for the STM32 HAL, on an MSPM0 through the shim

Short answer: `ssd1306/` builds afiskon/stm32-ssd1306 (MIT) for the LP-MSPM0G3507 with 0 of its 1,907 lines changed and runs its call path on the board; the OLED itself has not been wired, so no pixels were seen. How it was done and the call table: [docs/porting/stm32-hal.md](../../docs/porting/stm32-hal.md); the shim: [portability/shim/stm32hal_on_mspm0](../../portability/shim/stm32hal_on_mspm0/README.md).

Terms: [vocab](../../docs/vocab.md). Checked 2026-11-12, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS.

| Folder | Library | What ran |
|---|---|---|
| `ssd1306/` | `third-party/stm32-ssd1306` (commit `25bd2e9`) | builds, 15.7 kB flash; call path ran with nothing attached: probe at 0x3C NACK, init and a full-screen update in 116 ms, 50 frames (`ssd1306/logs/ssd1306-nodisplay.log`) |

Build: `ssd1306/build.sh`. The two lines changed in the library's config file, the new `main.c` and the shim gaps it exposed are counted in the porting page's worked example.
