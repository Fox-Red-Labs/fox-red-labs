# Third-party code, one copy for every board

Upstream projects copied here unmodified and pinned, so every board folder and every port builds against the same files. Each folder has a `SOURCE.md` or `SOURCES.txt` with the origin, the tag or commit, the license and checksums. Never edit a file in these folders: a change is a patch file kept beside the code that applies it, or a copy under `ports/`. The layout rule: `docs/repo-layout.md`.

| Folder | Project | License | Used by |
|---|---|---|---|
| `arduino/` | ArduinoCore-API 1.5.2, Arduino_GFX 1.6.8, Adafruit_BusIO 1.17.4, Adafruit_FT6206 1.1.1 | LGPL-2.1, BSD, MIT, MIT | `portability/arduino/` |
| `lvgl/` | LVGL 9.6.0 (commit `80ca777`), unused parts removed, three size patches in `mspm0g3507/lvgl-g3507/size-patch.diff` | MIT | `mspm0g3507/lvgl-g3507/` |
| `coremark/` | EEMBC CoreMark core files; each board keeps its own `core_portme.*` | CoreMark license (`LICENSE.md`) | `cc2340r5/baremetal/`, `cc1354p10/baremetal/`, `mspm0l1306/zephyr/mcu-bench-l1306/` |
| `bitnetmcu/` | BitNetMCU, commit `0715bfc` | GPL-3.0 | `ports/bitnetmcu/` |
| `u8g2/` | u8g2 2.37.1 (commit `414efcd`), core files, the SSD1306 driver and two fonts | BSD-2-Clause | `c2000-launchpad/compile-checks/u8g2/` |
| `stm32-ssd1306/` | afiskon/stm32-ssd1306, commit `25bd2e9`, the `ssd1306/` folder unchanged | MIT | `ports/stm32-hal-shim/ssd1306/` |
| `zephyr-peripheral-hr/` | Zephyr `samples/bluetooth/peripheral_hr/src/main.c`, commit `f8da8ea`, unchanged; read as a spec, not built | Apache-2.0 | `ports/nordic-hr/` |
| `mlkem-native/`, `mldsa-native/` | ML-KEM (FIPS 203) and ML-DSA (FIPS 204) C code, PQ Code Package 2.0.0 | Apache-2.0, ISC or MIT (your choice) | `portability/pqc-join/`, `cc2755p10/`, `mspm33c321a/` |
| `holoscan-sensor-bridge/` | NVIDIA Holoscan Sensor Bridge emulation sources, commit `4b192ae` | Apache-2.0 | `tda4/hsb/` |
| `ti-cc140xp-host/` | TI's CC140xP transceiver host driver, copied from TI's `simplelink-zephyr` fork | BSD-3-Clause (TI wrappers Apache-2.0, see `LICENSE-simplelink-zephyr`) | `mspm0g5187/radio/` |
| `fatfs/`, `pff/` | FatFs R0.16 and Petit FatFs R0.03a (ChaN) | FatFs license (BSD-style, 1-clause equivalent) | `portability/boosterpacks/sharp128/` |
| `micropython/` | MicroPython v1.29.0 (commit `0fd6c573e`), core, extension modules and helper libraries only | MIT | `ports/micropython/` |
| `arduboy-games/` | Snake, TileWorld and Crate Confusion, unmodified, one folder and licence file each | MIT, Apache-2.0, MIT | `ports/arduboy/` |
| `peanut-gb/` | Peanut-GB 1.3.0, single header, unmodified (the bounds-check patch is applied to a build copy only) | MIT | `ports/peanut-gb/` |
| `llama2c/` | llama2.c commit `350e04f` (`run.c`, `runq.c`, `export.py`), the model files are fetched, not copied | MIT | `ports/llama2c/` |
| `wasm3/` | wasm3 v0.9.0 (commit `0cd38327`), the `source/` folder | MIT | `ports/wasm3/` |
| `rp2040-doom/` | rp2040-doom commit `29a453c`, fetched into a git-ignored folder; only the fetch script and patches are kept | GPL-2.0 (Chocolate Doom parts), BSD-3 and MIT parts | `ports/doom/m33-whx/`, `ports/doom/target-cc35x1-whx/` |
| `chips/` | floooh/chips Z80 core (`z80.h` only), commit `9e88298` | zlib | `ports/zx-spectrum/` |
| `minimp3/` | minimp3, commit `ea99364` (`minimp3.h` only) | CC0-1.0 | `ports/minimp3/` |
| `ulisp-arm/` | uLisp ARM 4.9a, commit `d6427ec` (`ulisp-arm.ino`, unmodified; the build copy gets one board block) | MIT | `ports/ulisp/` |
| `liblc3/` | liblc3 v1.1.3 (commit `96a3af0`), `src/` and `include/` | Apache-2.0 | `ports/lc3/` |
| `opus/` | libopus 1.5.2 (commit `ddbe483`), library sources and headers | BSD-3-Clause | `ports/opus/` |
| `plaits/` | Plaits DSP and stmlib (pichenettes/eurorack `f4cfa76`, stmlib `e3bd7c9`), the voice, engines and tables, no module firmware | MIT | `ports/plaits/` |
| `simplefoc/` | SimpleFOC (Arduino-FOC) 2.4.0, commit `b3d8f39`, `src/` without the other chips' board code | MIT | `ports/simplefoc/` |
| `berry/` | Berry 1.1.0 (commit `9f6fbc9`), whole clone without `.git` | MIT | `ports/berry/` |
| `canopennode/` | CANopenNode, version 4 | Apache-2.0 | `ports/canopennode-c2000/` |
| `cmbacktrace/` | CmBacktrace, commit `3be35d9` (nearest tag 1.5.0) | MIT | `ports/armink-libs/` |
| `cmsis-nn/` | CMSIS-NN (commit `18bb0fd`) and CMSIS_6 core headers (commit `5782d6f`), with the TFLM kernel wrappers | Apache-2.0 | `ports/microwakeword/m33/`, `ports/mlperf-tiny-tflm/` |
| `easylogger/` | EasyLogger, commit `05505ca` | MIT | `ports/easylogger/` |
| `emlearn/` | emlearn 0.23.2 (commit `310a14c`) | MIT | `ports/emlearn/` |
| `fastled/` | FastLED 3.10.9 (commit `dfbe015`) | MIT | `ports/fastled/` |
| `flashdb/` | FlashDB, commit `6c722f1`, with its FAL source in `port/fal/` | Apache-2.0 | `ports/armink-libs/` |
| `ft8_lib/` | ft8_lib, commit `9fec6ca` | MIT | `ports/ft8-lib/` |
| `grblhal-core/` | grblHAL core, tag `20250518` (commit `070f80c`) | GPL-3.0-or-later | `ports/grblhal/` |
| `isotp-c/` | isotp-c, commit `5593428` | MIT | `ports/isotp-c/` |
| `jerryscript/` | JerryScript, commit `b706935`; a fetch script only, the source is fetched into a git-ignored folder | Apache-2.0 | `ports/jerryscript/` |
| `jpegdec/` | JPEGDEC, commit `ff585f2`, decoder and four test images | Apache-2.0 | `ports/jpegdec/` |
| `kilo/` | kilo, commit `323d93b` | BSD-2-Clause | `ports/kilo/` |
| `letter-shell/` | letter-shell, commit `03432e8` | MIT | `ports/armink-libs/` |
| `libcanard/` | libcanard (OpenCyphal) | MIT | `ports/libcanard-c2000/` |
| `liquid-dsp/` | liquid-dsp v1.8.4 (commit `edae350`) | MIT | `ports/liquid-dsp/` |
| `littlefs/` | littlefs v2.11.3 (commit `6cb4e86`) | BSD-3-Clause | `ports/littlefs-c2000/` |
| `lua/` | Lua 5.4.9 | MIT | `ports/lua/` |
| `micro-wake-word-models/` | ESPHome micro-wake-word-models, commit `40ff33f`, three models | Apache-2.0 | `ports/microwakeword/` |
| `microfrontend/` | TensorFlow microfrontend library, commit `f54938e` | Apache-2.0 | `ports/microwakeword/` |
| `mlperf-tiny/` | MLPerf Tiny (MLCommons), commit `4addd0f`, one marked change | Apache-2.0 | `ports/mlperf-tiny-tflm/` |
| `mojozork/` | mojozork, commit `ff7e007` | zlib | `ports/zork/` |
| `mrubyc/` | mruby/c release 4.0.0 (commit `434bccd`) | BSD-3-Clause, Unicode License v3 for the tables | `ports/mrubyc/` |
| `nanomodbus/` | nanoMODBUS | MIT | `ports/nanomodbus/`, `ports/nanomodbus-am13/` |
| `nanopb/` | nanopb 0.4.9.3 (commit `93550bb`) | zlib | `ports/nanopb/` |
| `nuttx/` | Apache NuttX `nuttx-13.1.1` pin note only; the source is fetched | Apache-2.0 | `ports/nuttx-am243/` |
| `pico-examples/` | Raspberry Pi Pico SDK and pico-examples files | BSD-3-Clause | `ports/pico-sdk/`, `portability/pico-on-mspm0/` |
| `pikapython/` | PikaPython 1.14.0 (commit `99ea824`) | MIT | `ports/pikapython/` |
| `renesas/` | Renesas FSP example files | BSD-3-Clause | `ports/renesas-ra-fsp/` |
| `rt-thread/` | RT-Thread v5.3.0 (commit `99428a1`), sparse copy | Apache-2.0 | `ports/rt-thread-c2000/` |
| `runcpm/` | RunCPM, commit `12fc57a` | MIT | `ports/runcpm/` |
| `sbc-bench/` | sbc-bench 0.9.72 (commit `21eac6f`) | BSD-3-Clause | `beagley-ai/sbc-bench/` |
| `speex/` | Speex (Xiph.Org); no source note in the folder | BSD-3-Clause style, see `COPYING` | `ports/speex/` |
| `speexdsp/` | SpeexDSP 1.2.1 (Xiph.Org) | BSD-3-Clause style, see `COPYING` | `ports/speex/`, `portability/voice-fe/` |
| `sqlite/` | SQLite 3.54.1, amalgamation | public domain | `ports/sqlite/` |
| `stm32-foc/` | stm32-FOC (sirojudinMunir), commit `3070769`, math core and DRV8302 PWM driver | MIT | `ports/stm32-foc-c2000/` |
| `tflite-micro/` | TensorFlow Lite for Microcontrollers, commit `4bb5a53`, with flatbuffers and kissfft | Apache-2.0, kissfft BSD-3-Clause | `ports/microwakeword/` |
| `tflite-micro-examples/` | TFLite Micro hello_world, micro_speech and person_detection examples, commit `4bb5a53` | Apache-2.0 | `ports/tflm-examples/` |
| `threadx/` | Eclipse ThreadX 6.5.2 (tag `v6.5.2.202603b_rel`) | MIT | `ports/threadx-am243/` |
| `tinymaix/` | TinyMaix, commit `0532ece` | Apache-2.0 | `ports/tinymaix/` |
| `tinyusb/` | TinyUSB, commit `40f7a5c`, partial copy | MIT | `ports/tinyusb/`, `ports/usb-dfu-g5187/` |
| `unity/` | Unity test framework v2.7.0 | MIT | `ports/unity/` |
| `wamr/` | WAMR (WebAssembly Micro Runtime) WAMR-2.4.6 (commit `0fa4211`) | Apache-2.0 with the LLVM exception | `ports/wamr/` |
| `zork1/` | Zork I story file (Infocom, released by Microsoft) | MIT | `ports/zork/` |
| `zmk/` | ZMK Firmware v0.3.0 (commit `edf5c0814fd3`), licence and a pin note only; the source is fetched | MIT | `ports/zmk-cc2340r5/` |
| `tinygo/` | TinyGo v0.45.0 (commit `7674ae7b1550`), one change outside this folder (`ports/tinygo-mspm0/upstream-edits.patch`) | BSD-3-Clause | `ports/tinygo-mspm0/` |
| `mbedtls/` | Mbed TLS 3.6.8 (commit `82e69999f911`), `include/` and `library/`, no source file changed | Apache-2.0 or GPL-2.0-or-later | `ports/mbedtls-mspm0/` |
| `klipper/` | Klipper master, commit `9ef7a5b018ce`, licence and a pin note only; the source is cloned by script | GPL-3.0 | `ports/klipper-mspm0/` |
| `cherryusb/` | CherryUSB v1.7.0 (commit `41894d3`), device side, unedited | Apache-2.0 | `ports/cherryusb-mspm0/` |
| `mongoose/` | Mongoose 7.24 (commit `91b87a6bd856`), `mongoose.c`, `mongoose.h` and two tutorials, unedited | GPL-2.0-only or commercial | `ports/mongoose-am243/` |
| `openblt/` | OpenBLT (commit `cb5ec47`), target core, template, host source and docs | GPL-3.0 or commercial | `ports/openblt-mspm0/` |
| `chibios/` | ChibiOS 21.11.5 (commit `f4bbadf964fc`), the folders the build uses, not edited | GPL-3.0 | `ports/chibios-am13/` |
| `micro-ros-stm32cubemx-utils/` | micro_ros_stm32cubemx_utils, branch jazzy, commit `a5b2127`: the library recipe (`library_generation/`), LICENSE, NOTICE and `3rd-party-licenses.txt` | Apache-2.0 | `ports/microros-am13/` |
| `wolfssl/` | wolfSSL, tag `v5.9.4-stable` (commit `3c5eead44904`), https://github.com/wolfSSL/wolfssl, license texts and a fetch script; the source is fetched, not changed | GPL-3.0-or-later or commercial | `ports/wolfssl-mspm33/` |
| `zephyr-pr-116784/` | 22 files of Zephyr pull request 116784 at commit `846c959063bf` (CC13x4/CC26x4 SoC series and the LP-EM-CC1354P10-1 board), unchanged; three patches in `cc1354p10/zephyr/patches/` are applied to a build copy only | Apache-2.0 | `cc1354p10/zephyr/` |

`jerryscript/` and `nuttx/` hold only a pin note: their source is fetched at build time, and the licence is Apache-2.0 in the upstream repository. `wolfssl/` is fetched by its `fetch.sh` in the reader copy and keeps the license texts. Every other folder here has its licence file and a `SOURCE.md` or `SOURCE.txt` that names the upstream, the tag or commit and what was left out. A folder that holds several libraries (`arduino/`) keeps one licence file per library, and the ones that ship none upstream say so in `SOURCES.txt`. The legal list is the repository's `NOTICE`.
