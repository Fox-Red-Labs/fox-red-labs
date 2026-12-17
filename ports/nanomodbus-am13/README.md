# nanoMODBUS (Modbus RTU client and server) on the LP-AM13E230

Works. nanoMODBUS v1.23.0 (MIT, two C files, `third-party/nanomodbus`) runs as a Modbus RTU client and server on the LP-AM13E230 development kit's AM13E23019 with no library file edited, over a UART in internal loopback and over an in-memory pipe. Every figure is in the table; runs 1 to 3 are one flash while `run-reader.txt` is a second flash of a rebuilt image from the same sources. No wire, second device or RS-485 transceiver was used.

| What | Number | Conditions | Source |
|---|---|---|---|
| Checks passed | 106 of 106, 0 failed | 3 resets, and a run after a rebuild and second flash | `logs/run1.txt` to `run3.txt`, `run-reader.txt` |
| Round trip, function 03, 10 registers, UART | min 2,898.8 us, mean 2,899.0 us, max 2,899.4 us | 1,000 transactions, SysTick at 200 MHz; request 8 octets, reply 25 octets, 330 bits; identical in 3 runs | `logs/run1.txt` to `run3.txt` |
| Wire time for those 33 octets | 2,864.4 us | 330 bits at 115,207 baud (divisor 54 and 16/64 at 100 MHz) | `logs/clock.txt` |
| Round trip, same read, pipe | 41.5 us (min, mean and max equal) | 1,000 transactions, no UART | `logs/run1.txt` to `run3.txt` |
| Octets through the UART | 35,536 sent, 35,536 received, 0 errors | per run | `logs/run1.txt` |
| Timeout, absent unit | 50,706 us over the UART, 50,015 us over the pipe | client read timeout 50 ms; the UART figure includes the 80-bit request (694 us) | `logs/run1.txt` |
| Flash | 29,744 bytes (29.0 kB), 5.7 percent of the 512 kB | `-Os`, 200 MHz; `nanomodbus.o` 9,286 bytes (9.1 kB) of it, `main.o` 12,775 bytes (12.5 kB, code 8,758 and read-only data 4,017), DriverLib 740 bytes, libc and libsysbm 4,787 bytes (4.7 kB) | `logs/size.txt`, `logs/sections.txt` |
| RAM | 15,490 bytes (15.1 kB) in RAM_S | `.bss` 6,821 bytes (6.7 kB), `.data` 477 bytes, stack 4,096 bytes (4.0 kB), heap 4,096 bytes (4.0 kB, the SDK linker file's); 64 bytes in RAM_C | `logs/size.txt`, `logs/sections.txt` |
| Compiler warnings | 10, all in SDK headers; none in `nanomodbus.c` or `board/main.c` | `-Wall -Wextra` | `logs/size.txt` |
| Restore | main flash and NONMAIN sha256 equal to the backup | written back with `restore_dslite.sh` (DSLite), then read back with DSLite | `logs/restore.txt`, `logs/reader-steps-check.txt` |
| UART round trip above the wire time | minimum 34.4 us (1.2 percent), mean 34.6 us; what it is made of was not traced | the 2,899.0 us round trip less the 2,864.4 us wire time | `logs/run1.txt`, `logs/clock.txt` |
| Clock check | the Mac's clock gave 2.88 s over the 1,000 UART transactions against 2.899 s by SysTick | SysTick on the 200 MHz CPU clock | `logs/clock.txt` |


```text
ok   [uart] 01 read 2000 coils (maximum), every bit equals the table
ok   [uart] 16 and 03 a 32-bit value 0x12345678 in registers 400 and 401 (above 65,535): got 12345678 expected 12345678
ok   [uart] request for absent unit 0x22: the client reports NMBS_ERROR_TIMEOUT after its 50 ms read timeout: got FD expected FD
```

Contents: [The board](#the-board), [What the checks cover](#what-the-checks-cover), [Reader steps](#reader-steps), [Expectation against result](#expectation-against-result), [Not tried](#not-tried), [If you see this](#if-you-see-this), [Next step](#next-step).

Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md), [AGENTS.md](AGENTS.md). **Modbus RTU** is a request and reply protocol for sensors and drives, framed with a CRC (a 16-bit check value). A **coil** is a read-write bit, a **discrete input** a read-only bit, an **input register** a read-only 16-bit word, a **holding register** a read-write 16-bit word. The **unit id** (here 0x11) is the server's address. A **UART** is the serial port block; **internal loopback** is its test mode that feeds the transmitter into its own receiver inside the chip, so no pin is used. **SysTick** is the Arm core's 24-bit down counter. **SysConfig** is the tool that writes the pin and clock set-up code. **DSLite** is the command-line flasher in UniFlash. **NONMAIN** is the chip's boot configuration area. The **SDK** is TI's package of code and libraries for the chip. **CCStudio** is TI's development program, which also ships the compiler. **myTI** is TI's free web account. `frl` is the repository's setup tool; from this folder it is `python3 ../../tools/frl/frl.py`. 1 kB = 1,024 bytes. Checked 2026-12-13 on macOS 26.5.1 with TI Arm Clang 5.1.1.LTS, AM13E2x SDK 26.01.00.03, SysConfig 1.28.0, UniFlash 9.6.0 (DSLite 21.0.0.4106), Python 3.13.14 and pyserial 3.5 (`logs/versions.txt`; the versions are what is installed now, not a record taken at run time). Related: [ports/nanomodbus](../nanomodbus/README.md) (server on the LP-MSPM0G3507) and [ports/nanomodbus-c2000](../nanomodbus-c2000/README.md) (the 93-check design this port reuses).

## The board

| Part | Fact | Read from |
|---|---|---|
| Chip | AM13E23019, Arm Cortex-M33 with FPU, 8-bit `char`, 32-bit `int`, 200 MHz from the 25 MHz crystal through the system PLL, 512 kB flash, 128 kB RAM | `logs/clock.txt`, `logs/sections.txt`, the READY line in `logs/run1.txt` |
| Console | UC4 on PA0 (TX) and PA1 (RX) through the probe, 115200 baud, the probe's port ending in 1 | `board/modbus.syscfg`, `logs/run1.txt` |
| Modbus line | UC1 with loopback on: `DL_UART_enableLoopbackMode` sets the `LBE` bit (`UNICOMMUART_CTL0_LBE_ENABLE`) in the UART control register; the SDK 26.01.00.03 header `dl_unicommuart.h` holds it and its example `uart_internal_loopback` uses it (extract in `logs/sdk-and-dslite-extracts.txt`). SysConfig writes the call into the generated code (line 195 of `ti_sdk_dl_config.c`). | `logs/sdk-and-dslite-extracts.txt`, `logs/clock.txt`, `logs/run1.txt` (`loopback=1`, check `UC1 loopback bit (LBE) is set`) |
| Pins for UC1 | PA10 (TX) and PA15 (RX) are assigned in `board/modbus.syscfg`. The chip routes the transmitter to the receiver inside, so nothing is wired. What they reach on the board is listed in Not tried. | `board/modbus.syscfg`, `logs/clock.txt` |
| Clock | SysTick runs from the 200 MHz CPU clock and counts 24 bits (83.9 ms before it wraps, longer than any interval timed here) | `logs/clock.txt` |

## What the checks cover

The image runs its checks at every start and prints one line per check (`ok` or `FAIL`, the transport in brackets). The server (unit 0x11) and the client are in the same image and take turns: the client's read call runs the server first. Known-answer frames come from `host/gen_vectors.py`, a Python CRC written from the Modbus line specification, so the library is checked against numbers it did not compute.

- Function codes 1, 2, 3, 4, 5, 6, 15 and 16 as raw frames and through the client; 20, 21 and 23 through the client only.
- Values: 0x0100, 0xFFFF and 0x8000 in registers; 0x12345678 (above 65,535) in two registers; addresses 300, 400 and 1500 (above 255); register 5 = 0xBEEF.
- Maximum frames: 2,000 coils and 2,000 discrete inputs read, 125 registers read, 1,968 coils and 123 registers written.
- Exceptions 1, 2 and 3 from the server, and exception 2 reaching the client.
- A bad CRC (the server reports `NMBS_ERROR_CRC` and sends nothing), a frame for another unit, and a broadcast write.
- A timeout: a request for absent unit 0x22 ends in `NMBS_ERROR_TIMEOUT` after the 50 ms read timeout (figures in the table).
- 1,000 timed transactions per transport, each reply compared with the table.

The 106 checks split as 9 once-only (8-bit `char`, the loopback bit, 5 CRC known answers, client and server created), 49 on the UART and 48 on the pipe.

## Reader steps

Run these from `ports/nanomodbus-am13` at the repository root. `<probe serial>` is your probe's serial number; `python3 ../../tools/frl/frl.py detect` prints it. Install these free TI tools in `/Applications/ti` (routes and sizes: [docs/install-routes.md](../../docs/install-routes.md)): the AM13E2x SDK 26.01.00.03 from [ti.com/tool/LP-AM13E230](https://www.ti.com/tool/LP-AM13E230) (needs a myTI login), SysConfig 1.28.0 from [ti.com/tool/SYSCONFIG](https://www.ti.com/tool/SYSCONFIG), UniFlash 9.6.0 (it holds DSLite) from [ti.com/tool/UNIFLASH](https://www.ti.com/tool/UNIFLASH), and TI Arm Clang 5.1.1.LTS from [ti.com/tool/ARM-CGT](https://www.ti.com/tool/ARM-CGT) or, as the default compiler folder expects, inside CCStudio 21.0.1 (`ccs2101`), which includes the compiler. `python3 ../../tools/frl/frl.py doctor --board am13e230` lists what is still missing. The scripts look for the folders `am13e230x_sdk_26_01_00_03`, `sysconfig_1.28.0`, `uniflash_9.6.0` and the compiler in `ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS` there (set `AM13_SDK`, `TICLANG`, `SYSCFG_PATH` and, for the two DSLite scripts, `DSLITE` to the DSLite binary for other places). `frl` below means `python3 ../../tools/frl/frl.py` from this folder. `run.sh` opens the macOS port name `/dev/cu.usbmodem<probe serial>1`. The steps were run exactly as written on 2026-12-13 (`logs/reader-steps-check.txt`).

1. Build (about 3 s). You should see `am13e230 nanomodbus opt=-Os flash_used=29744 ram_s_used=15490 ram_c_used=64 stack_bytes=4096`.

   ```bash
   bash build.sh
   ```

2. Check the image before any write. You should see `SAFE: no check fired`.

   ```bash
   python3 ../../tools/preflight_image.py am13e230 out/modbus.out --map out/modbus.map
   ```

3. Back up the board. It reads main flash and NONMAIN twice and prints a `Backup:` line naming a folder; keep that folder, it is `<backup folder>` in step 6. You should see sha256 `96eb9f409d4e28c8` for main flash and `7cb48c5e468ca716` for NONMAIN on a board in the state this one was in.

   ```bash
   frl backup --board am13e230 --probe <probe serial>
   ```

4. Write the image (`flash.sh` makes the connection file from `board/ccxml.template` and writes the image with DSLite; it writes the main flash image only and never NONMAIN). You should see `Program verification successful`, then `Failed: Target is not halted` (harmless, see the FAQ).

   ```bash
   bash flash.sh out/modbus.out <probe serial>
   ```

5. Run the checks. `run.sh` holds the console port open and sends the byte `R`, which makes the image reset the chip itself; it then logs the whole next boot (the last `IDLE` line is stamped about 6 s after the `REBOOT` line in `logs/run1.txt`). You should see `MODBUS CHECK: PASS (106 checks passed, 0 failed)` and two `IDLE` lines at the end. Repeat the last command for more runs.

   ```bash
   python3 -m venv out/venv && out/venv/bin/pip install pyserial
   bash run.sh <probe serial> out/venv/bin/python3 out/run.txt
   ```

6. Put the board back with `restore_dslite.sh`. It writes the backup's main flash back with DSLite, reads main flash and NONMAIN back with DSLite and compares their sha256 with the backup; NONMAIN is never written. You should see `Program verification successful for ...`, `Success`, then `main flash: backup <sha256> read-back <sha256> MATCH` and `NONMAIN:    backup <sha256> read-back <sha256> MATCH` (`logs/restore.txt`, `logs/reader-steps-check.txt`). If a command stops with an error, see If you see this.

   ```bash
   bash restore_dslite.sh "<backup folder>" <probe serial>
   ```

The image resets the chip on a console byte (why: the last row of If you see this). The two DSLite scripts pass `-f`, `-v` and `-e` (DSLite's verbose switch, `logs/sdk-and-dslite-extracts.txt`) and no erase option; what DSLite erases by default before writing was not checked.

## Expectation against result

`EXPECTATION.txt` was written before the first build and has an addendum with each comparison.

- Held (figures in the table): stock source compiles with no change and no library warning; every check passes with no control run (the library's cast of the octet buffer to `uint16_t*` for functions 20, 21 and 23 caused no fault); the check count was inside the expected 96 to 112; flash inside 26 to 38 kB; RAM inside 12 to 16 kB; the UART round trip inside 2,870 to 2,920 us and not below the wire time; the timeout inside 50 to 51 ms.
- Missed (figures in the table): the pipe round trip against the expected 5 to 30 us (not profiled); the library against the expected 12 to 17 kB; DriverLib against the expected 2 to 3 kB; test code and read-only data against the expected 4 to 8 kB (14 frames in `board/vectors.h`).
- Not expected: three problems, rows 1, 3 and 4 of If you see this.

## Not tried

- No RS-485 transceiver: the UART is in loopback, so there is no driver-enable pin and no half-duplex turnaround.
- No second device and no real master: nothing outside the chip sent or received a Modbus frame. The console carried only the check output.
- No Modbus TCP, no ASCII mode, no function 43 (device identification), no function 22 or 24.
- One baud rate (115,207), 8N1 only; no parity, no 2 stop bits, no higher rates.
- No 3.5-character silence between frames: the transport uses timeouts only, and the two roles take turns in one thread.
- No interrupt or DMA driven UART: the transport is polled.
- Whether PA10 and PA15 (the UC1 pins) reach anything on the board.
- One optimization level (`-Os`) and one compiler version.

## If you see this

| What you see | Do this |
|---|---|
| `FRL-E006 FAILED: OpenOCD could not attach to the board on probe <probe serial>` from `frl identify` or `frl backup` while this image runs | Put the original image back with `restore_dslite.sh` (step 6), then read the board again (FAQ) |
| `Program verification successful`, then `Failed: Target is not halted` | Harmless; the image was written (FAQ) |
| `# no REBOOT line in 60 s` from `run.sh` | Run `run.sh` again (FAQ; `logs/no-reboot-line.txt`) |
| `IDLE t=` keeps counting after `xds110reset` | The probe's reset line did not reset this chip in `logs/probe-reset-test.txt`; use `run.sh` (FAQ) |

## Next step

Connect an RS-485 transceiver to UC1, switch its direction pin in the write function, and run the client against a real device.
