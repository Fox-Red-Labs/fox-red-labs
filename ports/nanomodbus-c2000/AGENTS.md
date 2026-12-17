# What should an assistant know before porting nanoMODBUS to the LAUNCHXL-F2800137?

Short answer: build with `--preinclude=board/nmbs_c28x.h` (a `uint8_t` typedef), the patch in `patches/c28x.patch` and `--define=__STDC_NO_VLA__`; without the patch 48 of 93 checks fail. Every line below comes from a run of the port in this folder; the log is named in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with cl2000 25.11.1.LTS, C2000Ware 26.02.00.00, CCStudio 21.0.1 (`logs/tool-versions.txt`).

## Do this

- Build with `bash build.sh`; it patches a copy of `third-party/nanomodbus` and leaves the original alone (`logs/size.txt`, `logs/build-warnings.txt`). `NOPATCH=1` builds the control.
- Write the image with `host/flash.js` (the debugger calls of the script that wrote the logged runs), compare the read-back with `cmp`, and reset before reading serial (`logs/flash-and-backup.txt`, `logs/run1.txt`). `flash_run.sh` does all of it.
- Hold the serial port open before the reset with `host/capture.py` (`logs/run1.txt`).
- Use SCI-B in loopback for a wire-free UART: call `SCI_enableLoopback(SCIB_BASE)` and mux no pin; the transmitted and received octet counts were equal, 35,416, with 0 receiver errors (`logs/run1.txt`, `NUM sci_octets` line).
- One SCI carries both roles if they take turns: the client's read call runs the server first, the ring is shared (`board/main.c`, `bus_read`; `logs/run1.txt`, 43 checks on the SCI-B).
- Drain the SCI receiver while sending; frames up to 255 octets pass with the 16-deep FIFO that way (`board/hw.c`, `hw_sci_xfer`; `logs/run1.txt`, checks at the maximum counts).

## 16-bit char, what broke and the fix

- Pre-include `typedef unsigned char uint8_t;`; without it `nanomodbus.h` stops with 100 compile errors, the first `identifier "uint8_t" is undefined` (`logs/compile-no-uint8.txt`, `logs/compile-no-uint8-errors.txt`).
- `put_2` and `set_2` need `& 0xFFU` on the low byte; the stock library fails 48 of 93 checks, all those with a value above 255 (`logs/control-stock.txt`).
- Function 20 and 21 (file record) cast the octet buffer to `uint16_t*`; the patch converts by octet (`logs/control-stock.txt`, `logs/run1.txt`).
- Variable-length arrays stop the image in function 23; define `__STDC_NO_VLA__` (`logs/dev-patched-vla-hang.txt`, `logs/dev-patched-no-vla.txt`). Cause not isolated. Fixed-size arrays save 1039 words (2.0 kB; `logs/size-vla-compare.txt`).
- The CRC routine itself is right: its loop works on values already below 256; five frames computed on the Mac match (`logs/run1.txt`, `CRC known answer` lines).
- No problem at the maximum counts: 2,000 coils, 125 registers, 1,968 coils written, 123 registers written (`logs/run1.txt`).
- Pass every `printf` argument as `unsigned long` or `long` (`board/main.c`, `logs/run1.txt` prints all numbers right).
- Do not disable the server's default flush when you drop unknown function codes: it empties the ring (`logs/run1.txt`, check "07").

## Numbers an assistant may quote

- 93 of 93 checks, 3 resets: 43 over SCI-B loopback, 42 over the pipe, 8 CPU only (`logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt`). Transport named in every line: `[sci]` is SCI-B loopback, `[pipe]` is memory.
- Flash 11827 words (23.1 kB), RAM words=6928 (13.5 kB with a 4 kB stack reserve) (`logs/size.txt`).
- Read of 10 holding registers over SCI-B: min 3,012.8 us, mean 3,017.7 us, max 3,018.4 us; over the pipe 165.3 us (`logs/run1.txt`, `TIME` lines).
- The board was restored to the flash it held before, read back equal (`logs/restore.txt`).
- Not tested: a real RS-485 bus, a second device, bus timing (3.5 character gaps) against a real master.
