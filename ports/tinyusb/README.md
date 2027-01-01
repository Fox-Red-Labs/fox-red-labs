# Can the LP-MSPM0G5187 run TinyUSB as a USB serial port?

Yes. TinyUSB master (commit `40f7a5c`) runs on the LP-MSPM0G5187's USB block with a 40-changed-line patch and an 83-line board file. A Mac lists it as a "TinyUSB Device" serial port, and a 256 kB echo returns every byte with a matching SHA-256 in 3 of 3 runs. **Status: runs**, for the CDC serial class and for an image that adds the MSC class (the MSC interface was not exercised from the host). Build with `-fno-strict-aliasing`; without it the image does not enumerate.

> Disclosure: Fox Red Labs is a lab run by a TI employee on personal time. Contributors' projects are their own. Not affiliated with, sponsored by, or endorsed by Texas Instruments or any other manufacturer.

Terms: [docs/vocab.md](../../docs/vocab.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md), [this port's FAQ](FAQ.md). 1 kB = 1,024 bytes. **MUSB** is the Mentor Graphics USB core that several vendors license. **CDC** is the USB serial-port class and **MSC** the USB flash-drive class. **Wrapper** is the TI-made block of interrupt, power and mode registers that sits around the MUSB core on this chip. **FLL** (frequency-locked loop) steers the USB clock from the host's start-of-frame packet, which arrives every 1 ms. **FIFO** is a USB endpoint's data buffer.

Contents: [Chip and upstream](#what-is-true-about-the-chip-and-upstream), [The patch](#the-patch), [Enumeration](#enumeration), [Host check](#host-check), [Start-up](#start-up), [Size](#size), [Build and run](#build-and-run), [If you see this](#if-you-see-this), [Limits](#limits), [Next step](#next-step).

## What is true about the chip and upstream

| Question | Answer | Evidence |
|---|---|---|
| Does upstream TinyUSB master have a driver for this chip? | No. The copy of master in `third-party/tinyusb` (`src/`, the board-interface headers and the `cdc_msc` example) has 0 hits for "mspm0", no `OPT_MCU_` entry and no `musb_ti.h` branch for it. The `musb` driver does exist for TI's MSP432E4 and TM4C. Other parts of the master repository are not in the copy and were not searched | `third-party/tinyusb/SOURCE.md` |
| Does TI ship one? | Yes. MSPM0 SDK 2.11.00.07 carries a TinyUSB 0.18 copy (`source/third_party/tinyusb`) with `OPT_MCU_MSPM0G518X`, a `hw/bsp/mspm0` board folder and 18 examples for this board (`examples/nortos/LP_MSPM0G5187/tinyusb/`). Its `dcd_musb.c` differs from the master copy by 1,193 diff lines | the SDK folders |
| Which USB IP is it? | Mentor MUSB. TI's `USB_REGISTERS_Regs` (`hw_usb.h`) sits at USBFS0 + 0x2000, and 20 register offsets equal TinyUSB's `musb_regs_t` (FADDR, POWER, interrupt status and enable, FRAME, EPINDEX, the FIFO window at 0x20, DEVCTL, FIFO size and address, EPINFO, RAMINFO). The compiler checks all 20 on every build | `logs/register-compare.txt`, `board/regcheck.c` |
| What is not MUSB? | The wrapper in the first 0x2000 bytes: an interrupt block (IIDX, IMASK, RIS, MIS, ICLR) and a power and mode block (PWREN, USBMODE). The patch's interrupt hooks act on it | `logs/register-compare.txt` |

## The patch

The patch (`patches/musb-mspm0g518x.patch`) adds a new `OPT_MCU_MSPM0G518X` id, the MUSB family check in `tusb_mcu.h`, an MSPM0 branch in `musb_ti.h` with wrapper-based enable, disable, clear and handler-entry hooks, and a fixed 80 MHz delay for remote wake-up in `dcd_musb.c`. `board/board.c` does the USB power, PHY and interrupt steps in TI's order. `board/tusb_cdc.syscfg` sets the 80 MHz clock, the USB FLL on start-of-frame, SysTick and the green LED. The build copies `third-party/tinyusb`, applies the patch to the copy and compiles.

Two build and code details matter:

- **Build with `-fno-strict-aliasing`** (set in `build.sh`). Master's event queue copies events through differently typed pointers. TI Arm Clang at -Os and -O2 then drops the event-processing function and all descriptor code from the image, and the stack dequeues events without answering. At -O0 and -O1 the code stays. Evidence: `logs/root-cause-no-enumeration.txt`, steps 1 to 4. The same log records that the first image did not enumerate while TI's example image showed an assigned USB address (FADDR 0x12); with the flag the first flash enumerated in 0.7 s.
- **Use `board/echo_main.c`, not upstream's `cdc_msc` main.** Upstream's main writes what it read without checking transmit FIFO room. In two runs it returned 254.7 kB and 255.9 kB of the 256 kB sent (`logs/echo-upstream-main-lossy.txt`). `echo_main.c` reads only what fits. `UPSTREAM_MAIN=1` builds the original main.

## Enumeration

`python3 host/cdc_check.py --flash` writes the image through DSLite, then polls the USB registry (`ioreg`, 25 ms sleep between polls) for vendor id 0xCAFE and product "TinyUSB Device". It reports the time from when the flash command returned to when the device and its serial port appeared:

| Flash | Image | Time after the flash command returned | Log |
|---|---|---|---|
| 1 | CDC only, 64-byte FIFOs | 0.263 s | `logs/cdc-check-fifo64.txt` |
| 2 | CDC only, 512-byte FIFOs | 0.334 s | `logs/cdc-check-fifo512.txt` |
| 3 | CDC + MSC | 0.463 s | `logs/cdc-msc-check.txt` |
| 4 | CDC, upstream main | 0.720 s | `logs/echo-upstream-main-lossy.txt` |
| 5 to 7 | image not recorded | 0.752, 1.011, 0.252 s | `logs/enumeration-time.txt` |

The range is 0.25 to 1.01 s. The time includes whatever reset the flash tool does and the `ioreg` call time; the two are not separated, so read it as an upper bound on USB enumeration. The USB serial string comes from the chip's 32-bit trace id (`board/board.c`, `board_get_unique_id`), so each chip shows its own string, and the host script derives the serial port name from it.

## Host check

`host/cdc_check.py` finds the board by vendor id 0xCAFE and product "TinyUSB Device", reads its USB serial string, opens only the matching port, sends 256 kB of seeded random bytes while a thread collects the echo, and compares length and SHA-256. It runs three times. Results:

| Image | Runs | Result | Each way |
|---|---|---|---|
| CDC only, 64-byte FIFOs | 3 | 3 of 3 match | 558.5, 559.6, 559.8 kB/s |
| CDC only, 512-byte FIFOs | 3 | 3 of 3 match | 549.9, 537.0, 554.8 kB/s |
| CDC + MSC | 3 | 3 of 3 match | 559.1, 541.9, 269.6 kB/s |

The echo carries every byte both ways, so the 64-byte-FIFO median run (559.6 kB/s each way) puts 1,119 kB/s on the wire. In the CDC + MSC log the third run took 0.95 s; its cause is not found ([FAQ](FAQ.md#the-third-cdc--msc-run-echoed-at-2696-kbs-instead-of-about-550-why)).

Full-speed USB allows at most 19 bulk packets of 64 bytes per 1 ms frame: 1,216,000 B/s, or 1,187.5 kB/s. The 1,119 kB/s total is 94 percent of that (computed from the USB limit, not measured). The FIFO size made no visible difference between 64 and 512 bytes (559.6 against 549.9 kB/s median, within the run-to-run scatter). `--selftest` runs the same code against a pseudo-terminal echo, with no board, and passes (`logs/script-selftest.txt`).

## Start-up

`logs/ready-time.txt`: three flash-and-start runs, counted from SysTick start at 80 MHz and read from the `gFrlCycles` array.

| Point | Cycles | Time |
|---|---|---|
| end of `board_init` | 880, 892, 904 | 0.011 ms |
| end of `tusb_init` | 3469, 3481, 3493 | 0.043 to 0.044 ms |

The clock set-up that runs before SysTick starts is not in these numbers.

## Size

`logs/size.txt`, from `tiarmsize` (TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, 2026-12-07). RAM includes the stack: 1 kB in this port's linker file, 512 B in TI's example.

| Image | Flash | RAM |
|---|---|---|
| This port, CDC only, -Os | 12.5 kB | 1.8 kB |
| This port, CDC + MSC, -Os | 16.6 kB | 10.4 kB, 8 kB of it the example's RAM disk |
| This port, CDC only, -O0 | 28.3 kB | 1.9 kB |
| TI SDK `device_cdc_acm_uart` (two CDC ports and a UART bridge), as shipped, -O0 | 24.6 kB | 1.5 kB |
| TI SDK `device_cdc_acm_uart`, rebuilt at -Os | 11.3 kB | 1.5 kB |

The TI example has two serial ports and a UART bridge, so none of its rows is a like-for-like size. The two -Os rows are the closest pair.

## Build and run

You need the MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0 (the default path in `build.sh`; set `SYSCFG_TOOL` for another install) and UniFlash 9.6.0 (the path in `host/cdc_check.py`). Python version and probe firmware version: not recorded. Host: macOS 15.7, a USB cable from the board's USB2 port to the Mac, and the debug probe's cable.

1. Build, at the terminal.

```bash
ports/tinyusb/build.sh
```

You should see the `tiarmsize` table and a last line `built <out>/tusb.out`. The files are `ports/tinyusb/out/cdc-msc/tusb.out`, `tusb.map`, `build.log` and `size.txt`.

2. For the CDC-only image, build with `CDC_ONLY=1`; it writes `ports/tinyusb/out/cdc/tusb.out`.

```bash
CDC_ONLY=1 ports/tinyusb/build.sh
```

3. Flash and check, at the terminal.

```bash
python3 ports/tinyusb/host/cdc_check.py --flash ports/tinyusb/out/cdc/tusb.out --probe <probe serial>
```

You should see an `enumeration: device with serial <USB serial> and port <port> appeared 0.263 s after the flash command returned` line (the time varies, 0.25 to 1.01 s in the logs), then three `run N: sent 262144 B, got 262144 B, sha256 match` lines and `RESULT: PASS` (`logs/cdc-check-fifo64.txt`). With no board, `python3 ports/tinyusb/host/cdc_check.py --selftest` ends with `selftest (pseudo-terminal echo, not the board): PASS`.

Options: `OPT=-O0` changes the optimisation, `UPSTREAM_MAIN=1` builds upstream's own main.c, `CDC_FIFO=512` sets the CDC FIFO sizes. The `.ccxml` file the script uses is `mspm0g5187/MSPM0G5187_<probe serial>.ccxml`; `mspm0g5187/AGENTS.md` describes flashing this board.

## If you see this

- No serial port and `NO DEVICE: no USB device with vendor id 0xCAFE and product "TinyUSB Device" appeared within 3 s`: see the [FAQ](FAQ.md#no-device-no-usb-device-with-vendor-id-0xcafe-and-product-tinyusb-device-appeared-within-3-s).
- The image flashes and the USB registers show bus activity, but the host never gets a descriptor: build with `-fno-strict-aliasing` ([FAQ](FAQ.md#the-image-flashes-but-the-mac-never-lists-a-usb-device-and-the-usb-handler-runs-why)).
- The echo returns fewer bytes than were sent: use `board/echo_main.c` ([FAQ](FAQ.md#upstreams-cdc_msc-example-echoes-fewer-bytes-than-sent-why)).

## What is here

`build.sh`; `board/` (`board.c`, `echo_main.c`, `tusb_cdc.syscfg`, `regcheck.c`); `patches/musb-mspm0g518x.patch`; `host/cdc_check.py`; `logs/`; `AGENTS.md`; `FAQ.md`; `EXPECTATION.txt`; `RESULTS-ROWS.csv`; `PORT-ENTRY.json`. Upstream source: `third-party/tinyusb/` (commit `40f7a5c`, MIT).

## Changes to upstream

Only the patch: four files (`tusb_option.h`, `common/tusb_mcu.h`, `portable/mentor/musb/musb_ti.h`, `portable/mentor/musb/dcd_musb.c`), applied to a build copy. The upstream descriptors, config and RAM disk are unmodified; `CDC_ONLY=1` edits the build copy's config and descriptors to drop MSC.

## Where these facts come from

Measured 2026-12-07 on one LP-MSPM0G5187 Rev. A, macOS 15.7, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS. Logs: `logs/`, each named above. Expectation written first: `EXPECTATION.txt`. Result rows: `RESULTS-ROWS.csv`. Board notes: `mspm0g5187/AGENTS.md`, `mspm0g5187/FAQ.md`. This port: `AGENTS.md`, `FAQ.md`.

## Limits

One board, one Mac, one cable. Not tried: Windows and Linux hosts, mounting the MSC volume and writing files to the RAM disk, host mode, high-speed (the chip is full-speed), suspend and remote wake-up, bus-powered current limits, other classes. The serial string is the chip's 32-bit trace id, which may not be unique across parts.

## Next step

Plug the CDC + MSC image into a Mac and a Windows or Linux host, check that the volume mounts, and write and read back a file on the RAM disk. Then send the patch to hathach/tinyusb (not sent).
