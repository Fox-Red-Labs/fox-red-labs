# MCUboot on the LP-MSPM33C321A: build notes and files

Detail for [README.md](README.md).

## What was built

The SDK ships MCUboot as a library (`source/third_party/mcuboot`: TI's fork of bootutil with swap-using-move, ECDSA P-256 checks, `imgtool` and a crypto glue layer) and as the `boot_manager` example pair. This port uses the library with its own files: `board/flash_map_backend.c` (2 kB sector erase and 64-bit programs with hardware ECC, both run from RAM), `board/bl_main.c` (start-up, `boot_go`, UART status line, jump), `board/mcuboot.syscfg` (160 MHz clock, UART UC12, LEDs, SHAW, DMA channel 0, PKA, the chip's public-key accelerator that runs the ECDSA maths), `board/mcuboot_config/` and `app/app.c` (a test application that prints its version once a second). The SDK example was read, not run: its SysConfig file switches on the NONMAIN module, so it starts through the boot configuration, which this port does not write.

`build.sh` edits copies of two SDK files under `out/` and leaves the SDK untouched:

1. `image_validate.c`: two lines clear `dmaDone` and `digestReady` before each hash on the SHAW path. The SDK clears them only in the key-hash loop, so the second image hashed in one boot would read a finished flag from the first.
2. `msp_crypto.c`: key, hash and signature are copied to 4-byte-aligned buffers before the ECDSA call (`ALIGN_COPY=0` skips it). Every run below used the build with the copy.

`imgtool` is unchanged. It needs `click`, `cryptography`, `cbor`, `intelhex` and `pyyaml`.

## Files

| File | What it is |
|---|---|
| `build.sh` | builds the bootloaders, the test application, the keys and the signed images |
| `board/` | flash driver, bootloader main, MCUboot options, SysConfig file, the flash map (`layout.h`) |
| `app/app.c` | test application |
| `host/mcuboot_test.py`, `host/run_all.sh`, `host/summary.py` | the proof and its summary |
| `host/flash.sh`, `host/ccs.sh`, `host/ccs.js`, `host/target.ccxml.template` | write images (DSLite; CCStudio scripting with wait-for-debug) |
| `host/keys.sh`, `host/sign.sh` | test keys and the four signed images |
| `logs/` | the run logs, `size.txt`, `summary.txt`, `restore.txt` |
| `EXPECTATION.txt` | what was expected before the first measurement |
| `BOARD-DOC-LINES.md` | proposed lines for the TrustZone port README and the board files |

