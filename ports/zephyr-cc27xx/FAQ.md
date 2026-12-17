# Zephyr from the TI fork on the LP-EM-CC2755P10: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the log it comes from. 1 kB = 1,024 bytes. Checked 2026-12-13.

### The link stops with `lto1: fatal error: bytecode stream in file '<zephyr workspace>/modules/hal/ti/simplelink_lpf3/source/third_party/ecc/lib/gcc/m33f/ecc.a' generated with LTO version 12.0 instead of the expected 14.0`.

The compiler was GCC 14.3.0 (binutils 2.43.1) and the prebuilt `ecc.a` in the fork's hal module carries LTO bytecode version 12.0. Suspected cause: the library was built with GCC 12. Build with Zephyr SDK 0.16.8 (GCC 12.2.0), which links (`logs/build-extracts.txt`, sections `build-hello-gcc14-fail.log` and `build-hello-ok.log`). Whether the other prebuilt libraries have the same limit was not tried.

### The build stops after a good link with `/bin/sh: crc_tool: command not found`.

The post-link step of the fork's CC27xx build calls `crc_tool`, which is not part of the fork. Install it: `pip install --only-binary=:all: lief` then `pip install --no-deps ti-simplelink-crc-tool` (the versions installed were not saved), and put the environment's `bin` on the PATH (`logs/build-extracts.txt`, section `build-hello-crc-tool-missing.log`).

### The build stops with `/bin/sh: /arm-zephyr-eabi/bin/arm-zephyr-eabi-objcopy: No such file or directory`.

Suspected cause: the path starts at `/arm-zephyr-eabi`, so the variable that should hold the SDK folder was empty. Use `ZEPHYR_TOOLCHAIN_VARIANT=zephyr` with a Zephyr SDK folder (`logs/build-extracts.txt`, section `build-hello-objcopy-missing.log`).

### CMake stops with `Could not find a package configuration file provided by "Zephyr-sdk"`.

`ZEPHYR_SDK_INSTALL_DIR` pointed at a folder that held only a toolchain (`-DZEPHYR_SDK_INSTALL_DIR=<build root>/tc12`). The folder needs the SDK's own files: unpack the SDK's minimal archive and put the toolchain archive's `arm-zephyr-eabi` folder inside it (`logs/build-extracts.txt`, section `build-hello-sdk-not-found.log`; the working run prints `Found toolchain: zephyr 0.16.8`).

### The build runs for about 24 minutes. Is it stuck?

No sign of it: the good builds took 24 min 13.6 s and 24 min 13.5 s of wall time for 23.2 s and 36.7 s of user CPU time (`logs/build-extracts.txt`). The cause was not found. Do not start a second copy of the same build.

### `segment_check.py` prints `RESULT: configuration DIFFERS from the board's`. Is the image safe to flash?

Not with its own CCFG and SCFG. Both samples differ in 133 CCFG bytes and 84 SCFG bytes (`logs/segment-hello.txt`, `logs/segment-peripheral.txt`). The fork's board build makes a configuration that is not the board's. Make the flash file with `host/make_hex.py`, which writes main flash from the image and the board's own CCFG and SCFG from the backup. A DSLite load erases CCFG and SCFG before it writes them, so take the backup first (README, step 5). What the image's values would do on the chip was not tried.

### The Bluetooth sample prints `<err> bt_hci_core: send_cmd: Unable to send 0x2025 to driver (err -2)` and `<err> bt_ctlr_hci_driver: Failed to send buffer to device`.

Three error lines appear at every start (the third is `No command sent for cmd complete 0x2025`), then `Bluetooth initialized` and `Advertising successfully started` follow and the Mac sees the advertisements (`logs/periph-serial-1.txt`, `logs/ble-run1.txt`). 0x2025 is LE Read Local P-256 Public Key in the fork's `hci_types.h` (`logs/fork-facts.txt`, `BT_HCI_OP_LE_P256_PUBLIC_KEY`). Suspected: the controller does not implement that command; not confirmed.

### The Mac sees the name "Zephyr Peripheral Sample Long" and not "Zephyr Peripheral Sample Long Name".

The configured name has 34 characters and the Mac showed 29 (`EXPECTATION.txt`, `logs/ble-run1.txt`). Suspected: the name sits in the scan response, which holds at most 31 bytes with its two header bytes; the data type of the received name was not captured.

### The first reset prints stray characters (`d t`) before the banner.

Seen once in 3 resets, before the banner and not in the other two (`logs/hello-run1.txt`). Suspected: the reset disturbs the UART line while the port is open; not tested further.

### After the restore, main flash differs from the backup in 108 bytes.

All 108 lie in sector 0xE7000 to 0xE7FFF, from 0xE71D4 to 0xE723F, (`logs/restore.txt`). Suspected cause: the restored program wrote its own settings after it started; `logs/restore.txt` says so, but nothing logged the writer, so it was not identified. CCFG and SCFG read back equal.

### Is `simplelink-zephyr` still the repository to use?

The fork's own README says it is deprecated: the repository was merged into https://github.com/TexasInstruments/zephyr and updated to Zephyr v4.4.0, and customers should migrate (`logs/fork-facts.txt`, README section `Deprecation Notice`). Everything on this page was built from `simplelink-zephyr` at `v3.7.0-ti-1.00.01_ga`; the merged repository was not tried.

### A flash or restore load fails part way. Is the board lost?

Recovery was not tested. The load erases CCFG and SCFG before it writes them, so a load that stops in between would leave the board without them (`logs/backup.txt`). Repeat the load with the same `.hex` until DSLite prints `Success`; `restore.sh` writes the backup back and compares it. The logged loads each passed on the first try (`logs/flash-hello-try1.log`, `logs/flash-peripheral-try1.log`); a failed load was not logged.
