# nanoMODBUS on the LAUNCHXL-F2800137: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the run it comes from. Checked 2026-12-13.

### The build stops with `error: identifier "uint8_t" is undefined` in `nanomodbus.h`.

cl2000's `<stdint.h>` has no 8-bit types. Pre-include a header with `typedef unsigned char uint8_t;` (16 bits wide, holding 0 to 255) before `nanomodbus.h`: `--preinclude=board/nmbs_c28x.h`. Keep that header out of files that include driverlib, whose `hw_types.h` defines its own `uint8_t`. With it, the stock library compiles with no warning (`logs/compile-no-uint8-errors.txt`, `logs/build-warnings.txt`).

### Requests with a register value above 255 time out (`-3`), or the server reports a CRC error. Small values work.

`put_2` and `set_2` store the low byte as `(uint8_t) data`, and on this chip that cast does not cut to 8 bits. The frame buffer then holds a word above 0xFF, the CRC is computed over it and the receiver sees a different CRC. Mask with `& 0xFFU` (hunk in `patches/c28x.patch`). In the control, 48 of 93 checks fail and every one of them carries a value above 255 or a file record (`logs/control-stock.txt`). Also mask every octet before it leaves the chip (`bus_write` in `board/main.c`).

### Function 20 or 21 (file record) returns wrong words or fails with the stock library.

The library treats the frame buffer as a `uint16_t` array and swaps bytes in place. With one octet per 16-bit word that aliasing is wrong in size and order. The patch converts octet by octet with two helpers, `regs_from_octets` and `regs_to_octets`, and a scratch array for the callback (`patches/c28x.patch`). Both checks fail in the control and pass patched (`logs/control-stock.txt`, `logs/run1.txt`, checks "21 client write file record" and "20 client read the file record back equal").

### The image prints lines up to function 23 and then stops. Nothing more arrives, and a halt shows the chip in boot ROM.

Variable-length arrays in `nanomodbus.c` (function 23 and function 20 in the server) stop the program on cl2000 25.11.1.LTS. The patched library does the same, so the 16-bit char patch is not the cause. Not tried: other compiler versions, a smaller test of one array. Build with `--define=__STDC_NO_VLA__`, which the library already supports (fixed-size arrays; `build.sh` does it, `VLAFLAG=` turns it off). This also saves 1039 flash words (2.0 kB): flash_words=12866 with the arrays against 11827 without, from two builds (`logs/size-vla-compare.txt`; the hang itself: `logs/dev-patched-vla-hang.txt`, `logs/dev-patched-vla-hang-trace.txt`, `logs/halt-vla.txt`, `logs/dev-patched-no-vla.txt`).

### A frame for another unit makes `nmbs_server_poll` return `-3` (timeout) instead of 0.

The library reads a frame for another unit as if it were a reply to a request of its own, so the poll ends in a timeout error. No reply is sent, which is what Modbus asks. Do not treat that error as a fault; check for a reply (`logs/run1.txt`, line "server poll returned -3").

### The CRC check lines read "got C5CD expected CDC5" and still pass.

`nmbs_crc_calc` returns the CRC with its two octets swapped, so that `put_2` writes the low octet first. The check compares against the swapped value (`board/main.c`). The expected CRC values come from `host/gen_vectors.py`, which has its own bitwise CRC.

### No lines arrive on the serial port.

Open the probe's serial port before the reset; the first line comes about 0.3 s after the reset script returns. Use `flash_run.sh` or `host/capture.py`, which hold the port open (`logs/run1.txt`). Do not run `stty -f` and `cat` on the port.

## Mistakes to avoid

- A cast to `uint8_t` is not a mask. Write `& 0xFFU` wherever a value can be above 255.
- A `uint16_t *` over an octet buffer is wrong on this chip.

### `Error: Unable to open file: out/bak/main-flash.bin` from the restore command.

The CCStudio scripting runner does not resolve file names against the folder the command was typed in. Give `host/flash.js` absolute paths, for example `"$PWD/out/bak/main-flash.bin"`; the same command then ends `verifyBinaryProgram: ok` (`logs/reader-steps-check.txt`).
