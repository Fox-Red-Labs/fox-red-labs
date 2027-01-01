# CherryUSB on the LP-MSPM0G5187: CDC serial port plus HID

You get CherryUSB (Apache-2.0, commit `41894d3`) running on the LP-MSPM0G5187's USB block as a composite device, a CDC serial port plus a vendor-defined HID interface, with one new 111-line glue file and no change to any upstream file. **Status: runs.**

| Proof (3 runs, full speed, macOS 26.5) | Result |
|---|---|
| Mac lists the device after a flash or a reset-line pulse | 0.41 to 0.61 s |
| 5 blocks of 64 kB echoed through the serial port, CRC-32 equal | 15 of 15 blocks, 558 kB/s each way |
| HID reports valid and in order | 600 of 600 |
| Flash and RAM at -Os (1 kB = 1,024 bytes) | 10.4 kB and 4.8 kB |

Terms: [docs/vocab.md](../../docs/vocab.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md). **MUSB** is the Mentor Graphics USB core several vendors license. **CDC** is the USB serial-port class, **HID** the human-interface class, **CRC-32** a 32-bit checksum.

## What the glue does

`port/musb/usb_glue_mspm0.c` gives CherryUSB's unmodified `usb_dc_musb.c` the register base (`USBFS0_BASE + 0x2000`), one interrupt handler on the wrapper's pending-interrupt index (`IIDX`), the clock, power and device-mode steps, and a FIFO table (endpoint packet buffers: 64 bytes for endpoint 0, separate 64-byte TX and RX buffers for endpoints 1 to 7). The table is in [RESULTS.md](RESULTS.md) with the device layout.

On 2026-12-14 a search of the vendored CherryUSB for "mspm0" matched no file (upstream-search). Its `port/musb/README.md` lists Eastsoft, TI, Bekencorp, AllwinnerTech and SIFLI chips; the copy kept here has one glue file, TI's `usb_glue_ti.c` (MSP432E4 and TM4C), beside `usb_dc_musb.c` and `usb_musb_reg.h`, so the MSPM0 glue is new. The register map is the one the TinyUSB port confirmed for this chip (20 offsets, register-compare). `usb_glue_ti.c` gives each endpoint one shared FIFO; this glue uses separate TX and RX FIFOs, and the shared layout was not tested.

## Proof

`host/cherry_check.py` finds the device by vendor and product id, opens only the serial port that carries its serial string, and:

1. times how long the device and its port take to appear (polled every 10 ms) after the flash or reset command returns;
2. sends 5 blocks of 64 kB of seeded random bytes through the serial port while a thread reads the echo, and compares length and CRC-32 of each block;
3. reads 200 HID reports through libhidapi, each checked for length, magic bytes, both check fields and a sequence number one above the last.

`host/run3.sh` runs it three times: run 1 after a reflash (DSLite, UniFlash's command-line flasher), runs 2 and 3 after a pulse on the probe's reset line (`xds110reset`).

| Run | Start | Listed after | CDC blocks | CDC median | HID reports | Log |
|---|---|---|---|---|---|---|
| 1 | flash | 0.405 s | 5 of 5 | 559.1 kB/s | 200 of 200 | `logs/proof-rx64-run1.txt` |
| 2 | reset line | 0.608 s | 5 of 5 | 557.4 kB/s | 200 of 200 | `logs/proof-rx64-run2.txt` |
| 3 | reset line | 0.424 s | 5 of 5 | 558.2 kB/s | 200 of 200 | `logs/proof-rx64-run3.txt` |

The HID interval averaged 9.93 ms in each run (min 7.28, max 16.35 ms across the three; the host's timing, not the device). Serial blocks and a HID read at the same time also passed: 5 of 5 blocks (median 558.5 kB/s) and 80 of 80 reports (log). The link is 12 Mb/s (system-profiler). `python3 host/cherry_check.py --selftest` checks the script against a pseudo-terminal echo with no board (log).

The firmware counts cycles from SysTick start: `usbd_initialize` returns after 0.129 ms and the stack is configured 779, 769 and 524 ms after the chip's reset (ready-time, read by `host/read_ready.sh` through the probe with OpenOCD, without halting). That includes the Mac's own delays, so it bounds the stack's cost from above.

## Size and speed

Sizes from the byte counts `tiarmsize` printed (size): TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, -Os. RAM includes a 1 kB stack and the 2 kB ring.

| Image | Flash | RAM |
|---|---|---|
| CherryUSB CDC + HID, 64-byte transfers (default) | 10.4 kB | 4.8 kB |
| Same, 512-byte transfers | 10.4 kB | 5.7 kB |
| TinyUSB CDC only ([TinyUSB port](../tinyusb/README.md)) | 12.5 kB | 1.8 kB |
| TinyUSB CDC + MSC | 16.6 kB | 10.4 kB |

The flash figure is below the 14 to 20 kB expected in `EXPECTATION.txt`; the cause is not known (suspected: the trimmed stack and no optional class code; not checked).

The echo ran at 557 to 559 kB/s each way with 64-byte transfers and 553 kB/s with 512-byte transfers, above the 150 to 450 kB/s expected. A fit of time against block size gave 559.5 kB/s in two passes and 544.4 kB/s in a third; the third is not explained (suspected: a host-side stall; not checked; [RESULTS.md](RESULTS.md)). The TinyUSB port measured 559.6 kB/s (median of three runs) on the same board, on a different macOS version: TinyUSB on macOS 15.7 ([results](../tinyusb/RESULTS-ROWS.csv)), this port on macOS 26.5 (tool-versions). The full-speed limit is 1,187.5 kB/s for 64-byte packets, shared by both directions; the echo moves 558 kB/s each way, 1,116 kB/s together, which is 94 percent of that limit (computed). Whether the bus or the host's serial driver sets the limit was not separated.

## Build and run

You need the MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0 (set `SYSCFG_TOOL` for another path), UniFlash 9.6.0 (its path is set in `host/cherry_check.py` lines 23 and 24 and in `host/read_ready.sh`), hidapi 0.15.0, Python 3.13, and a USB cable from the board's USB2 port to the Mac plus the probe cable. Probe firmware version: not recorded.

1. Install hidapi for your Mac's architecture: `brew install hidapi`.
2. Read the probe serial from System Information, USB.
3. Build: `ports/cherryusb-mspm0/build.sh`. A `built` line follows a `tiarmsize` table.
4. Run: `ports/cherryusb-mspm0/host/run3.sh ports/cherryusb-mspm0/out/cherryusb.out <probe serial> my-rx64`. It writes `logs/my-rx64-run*.txt` (the saved runs are `logs/proof-rx64-run*.txt`). You see three `enumeration:` lines and three `RESULT: PASS` lines.
5. For 512-byte transfers: `RX_BUF=512 TX_CHUNK=512 OUT=<folder> ports/cherryusb-mspm0/build.sh`.
6. For the start-up counters (the script calls `ports/usb-dfu-g5187/host/ocd.sh`): `ports/cherryusb-mspm0/host/read_ready.sh <probe serial> ports/cherryusb-mspm0/out/cherryusb.map 3`.

If the chip does not enumerate, see the board [FAQ](../../mspm0g5187/FAQ.md) recovery section.

## What is here

`build.sh`; `port/musb/usb_glue_mspm0.c`; `board/`; `host/`; `logs/`; `RESULTS.md`; `EXPECTATION.txt`; `UPSTREAM-PR.md`. The build compiles `third-party/cherryusb` (commit `41894d3`, Apache-2.0, trimmed to the device stack, the CDC and HID classes and the MUSB port) unedited. The three source files of this port carry no license header.

## Limits

One board, one Mac, one cable, full speed and device mode only. The USB serial string is the 32-bit trace id, which may not be unique across parts. Not tried: Windows and Linux hosts, HID output reports, suspend, resume and remote wake-up, bus-powered current limits, double-buffered endpoints, the MUSB host driver, and classes other than CDC and HID.

## What this does not show

With 512-byte transfers, a host that sends a multiple of 64 but not of 512 bytes with no short packet may leave the tail unread (suspected: not tested); the default 64-byte transfers do not have that limit.

## FAQ

**The host script cannot load libhidapi.** On an Apple-silicon Mac an Intel copy under `/usr/local/lib` cannot load into the arm64 Python: `OSError: dlopen(/usr/local/lib/libhidapi.dylib, 0x0006): ... incompatible architecture (have 'x86_64', need 'arm64e' or 'arm64e.v1' or 'arm64' or 'arm64')` (full text). Run `brew install hidapi`; the script skips a library that fails to load.

**With 512-byte transfers, the tail of a send may stay unread.** A host that sends a multiple of 64 but not of 512 bytes with no short packet may leave the tail unread. No kept log shows it; it was not tested. The default 64-byte transfers do not have that limit. Suspected: Third-party behavior, in the stack's receive handling; not checked.

**One fit pass gave 544.4 kB/s.** Not explained; see Size and speed.

Next: copy `port/musb/usb_glue_mspm0.c` into CherryUSB's `port/musb` and add your own class, or compare with the [TinyUSB port](../tinyusb/README.md).
