# Does nanoMODBUS run on the LAUNCHXL-F2800137, with its 16-bit char?

Yes, with no wires. nanoMODBUS (MIT, the pinned copy in `third-party/nanomodbus`) runs as a Modbus RTU server and client in one 23.1 kB image on the LAUNCHXL-F2800137 and passed 93 of 93 self-checks in each of 3 resets. Of the 93 checks, 43 run over SCI-B in its internal loopback mode (real UART octets at about 115200 baud), 42 run the same tests over an in-memory pipe, and 8 need neither (CPU only). The stock source fails 48 of the 93; a 12-hunk patch to one file (`patches/c28x.patch`) and one compiler define fix all of them. A read of 10 registers takes 3.018 ms over SCI-B and 165 us over the pipe. It was never on a real RS-485 bus (the two-wire differential link Modbus RTU often uses).

```text
ok   [sci] 03 read 4 holding registers from 0
ok   [sci] 21 client write file record (file 4, record 7, 6 words)
ok   [sci] 15 write 1968 coils (maximum), every bit lands in the table: got 0 expected 0
TIME sci transactions=1000 read 10 holding registers: min_us=3012.8 mean_us=3017.7 max_us=3018.4
ok   [pipe] 03 read the 123 registers back equal
MODBUS CHECK: PASS (93 checks passed, 0 failed)
```

Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md), this folder's [FAQ](FAQ.md). **Modbus RTU** is a request and reply protocol for sensors and drives, framed with a CRC-16. A **coil** is a read-write bit, a **discrete input** a read-only bit, a **holding register** a read-write 16-bit word, an **input register** a read-only one. **Octet** is an 8-bit value; on this chip a C `char` is 16 bits, so an octet sits in one 16-bit word. **SCI** is the chip's UART. **Probe serial** is the XDS110 probe's serial number, which `frl detect` lists. 1 kB = 1,024 bytes; sizes in bytes count 2 per C28x word. Checked 2026-12-13 with C2000 compiler cl2000 25.11.1.LTS (`--abi=eabi`, `-ml`), C2000Ware 26.02.00.00, CCStudio 21.0.1, pyserial 3.5 (`logs/tool-versions.txt`).

Contents: [The board](#the-board), [Ten-minute path](#ten-minute-path), [One-command build](#one-command-build), [What the image checks](#what-the-image-checks-and-which-transport-each-check-used), [What was measured](#what-was-measured), [What the port changes](#what-the-port-changes-and-the-problems-it-hit), [If you see this](#if-you-see-this), [Limits](#limits), [Where these facts come from](#where-these-facts-come-from).

## The board

| Part | Fact |
|---|---|
| Chip | TMS320F2800137, C28x CPU at 120 MHz with an FPU; 256 kB flash, 36 kB RAM (`c2000-launchpad/README.md`) |
| Debugger | Onboard XDS110 probe, 2-pin cJTAG (`c2000-launchpad/README.md`) |
| Console | SCI-A on GPIO28 (RX) and GPIO29 (TX), 115200 8N1, through the probe's first serial port (`board/hw.c`) |
| Modbus link | SCI-B with `LOOPBKENA` set (the transmitter feeds its own receiver); no pin muxed, so nothing leaves the chip. Requested 115200 baud; the divisor gives 117,187 (30 MHz low-speed clock divided by 8 x 32) (`logs/run1.txt`, `READY` line) |
| Types | `CHAR_BIT` 16; `sizeof(uint16_t)` 1 and `sizeof(int)` 1 char; `nmbs_t` is 314 words (`logs/run1.txt`, `READY` line) |

## Ten-minute path

1. Back up the flash: `python3 tools/frl/frl.py backup --board f2800137 --probe <probe serial>` (the serial number that `frl detect` lists) (`logs/flash-and-backup.txt`). Run it in a terminal with the board connected. Copy the `main-flash.bin` it writes to `out/bak/`.
2. Build: `cd ports/nanomodbus-c2000 && bash build.sh`. You should see `compiler warnings: 0` and a `flash_used_words=11827` line.
3. Check the image, write it, reset and capture: `PROBE=<probe serial> bash flash_run.sh logs/my-run1.txt`. You should see `SAFE: no check fired`, `verifyBinaryProgram: ok`, `readback equal to image` and, in the log, `MODBUS CHECK: PASS (93 checks passed, 0 failed)`.
4. For the control (stock library) run `PROBE=<probe serial> NOPATCH=1 bash flash_run.sh logs/my-control-stock.txt`; you should see `FAIL (45 checks passed, 48 failed)`.
5. To restore the board, write the backup back and compare the read-back: `FRL_PROBE=<probe serial> <CCStudio folder>/ccs/scripting/run.sh host/flash.js "$PWD/out/bak/main-flash.bin" "$PWD/out/bak/restore-readback.bin" && cmp out/bak/main-flash.bin out/bak/restore-readback.bin`, run from this folder. The two file paths must be absolute: with relative paths the runner stops with `Error: Unable to open file: out/bak/main-flash.bin` (`logs/reader-steps-check.txt`). You should see `verifyBinaryProgram: ok` and no output from `cmp` (`logs/restore.txt` shows a restore with `verifyBinaryProgram: ok` and equal sha256).

## One-command build

`bash build.sh` builds `out/modbus.out` from a patched copy of `third-party/nanomodbus`; `NOPATCH=1` builds the library as upstream has it (the control, `OUT=<folder>` keeps it apart). It never touches a board. Build time was not recorded. Flags that matter: `--preinclude=board/nmbs_c28x.h` (the `uint8_t` typedef), `--define=__STDC_NO_VLA__` (see below), `--define=NMBS_SERVER_READ_DEVICE_IDENTIFICATION_DISABLED` (function 43 is not built or checked).

## What the image checks, and which transport each check used

The server is unit 0x11 with 2,000 coils, 2,000 discrete inputs, 256 holding registers, 256 input registers and a 128-word file. The client sits in the same image. The two roles take turns on one ring: the client's read call runs the server first, and the server's reply lands in the ring for the client. So one SCI carries both directions. Every check line starts with its transport.

| Group | Checks | Transport |
|---|---|---|
| 16-bit char, library CRC against 5 frames computed on the Mac (`host/gen_vectors.py`), client and server created | 8 | none (CPU only) |
| 14 known-answer frames sent as raw octets, the reply octets compared one by one: functions 01, 02, 03, 04, 05, 06, 15, 16, exceptions 1, 2, 3 | 14 + 14 | SCI-B loopback, then pipe |
| One check that the tables hold what the write frames (05, 06, 15, 16) carried | 1 + 1 | SCI-B loopback, then pipe |
| Client calls for 01, 02, 03, 04, 05, 06, 15, 16, 23, 20, 21, with every value compared (13 checks, because some calls also read back) | 13 + 13 | SCI-B loopback, then pipe |
| Exception 2 reaching the client, a quantity the client refuses, a bad CRC (no reply), a frame for another unit (no reply), a broadcast (applied, no reply) | 5 + 5 | SCI-B loopback, then pipe |
| Maximum counts: 2,000 coils, 2,000 discrete inputs, 125 holding and 125 input registers read; 1,968 coils and 123 registers written and read back | 7 + 7 | SCI-B loopback, then pipe |
| 1,000 reads of 10 holding registers, every reply compared; the shortest must not be below the wire time (SCI-B); the longest must be below 1 ms (pipe) | 2 + 2 | SCI-B loopback, then pipe |
| Transmitted equals received octets, no receiver error | 1 | SCI-B loopback |

Total 8 + 43 + 42 = 93 (counts per transport from the `[chip]`, `[sci]` and `[pipe]` lines of `logs/run1.txt` to `logs/run3.txt`: 8, 43, 42 in each run). Timing is read from CPU timer 1 at 120 MHz around each call.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Self-check result | 93 of 93 pass, in each of 3 resets | patched library, 43 checks on SCI-B loopback and 42 on the pipe | measured | `logs/run1.txt` to `logs/run3.txt` |
| Self-check result, stock library | 45 pass, 48 fail | same image, library without the patch, 1 reset | measured | `logs/control-stock.txt` |
| Flash | 23.1 kB (flash_words=11827); the library alone 7.0 kB (words=3585) | `-O2`, client and server, every function except 43 | measured | `logs/size.txt`, `logs/sections.txt` |
| RAM | 13.5 kB: 9.4 kB data (words=4792), 4.0 kB stack the linker reserves, 0.2 kB driver code run from RAM; stack use not measured | patched image | measured | `logs/size.txt`, `logs/sections.txt` |
| Round trip, 10 holding registers over SCI-B | min 3,012.8 us, mean 3,017.7 us, max 3,018.4 us | 33 octets (request 8, reply 25), 1,000 transactions, same in 3 runs; timer 120 MHz | measured | `logs/run1.txt` to `logs/run3.txt` |
| Wire time of those 33 octets | 2,816 us | 330 bits at the real 117,187 baud; the transaction costs about 0.20 ms more than the wire | computed | `logs/run1.txt` (baud), `EXPECTATION.txt` |
| Round trip over the pipe | 165.3 us, min, mean and max equal | same transaction, no UART; CPU cost of both library roles and four CRC passes | measured | `logs/run1.txt` to `logs/run3.txt` |
| SCI-B octets | 35,416 sent, 35,416 received, 0 receiver errors | whole SCI part of a run | measured | `logs/run1.txt` |
| Control: variable-length arrays on | the image stops answering in function 23, the chip is in boot ROM when halted | patched library, compiler default | measured | `logs/dev-patched-vla-hang.txt`, `logs/halt-vla.txt` |

## What the port changes, and the problems it hit

The port is a board layer (`board/hw.c`: SCI-A console, SCI-B loopback, timer), a bus layer and 93 checks in `board/main.c`, a generator for known-answer frames, and `patches/c28x.patch`. The library compiles with cl2000 with no warning. The maximum counts gave no problem: 16-bit `int` arithmetic on counts (`quantity * 2`, `(quantity + 7) / 8`) fits, and `sizeof` counts agree with octet counts because one octet is one word.

1. **No `uint8_t`.** cl2000 has none: the compiler stops after 100 errors (`logs/compile-no-uint8.txt`), the first being `error: identifier "uint8_t" is undefined` (`logs/compile-no-uint8-errors.txt`). A pre-included `typedef unsigned char uint8_t;` fixes it (16 bits wide, holds 0 to 255).
2. **A cast is not a mask.** `put_2` stores the low byte with `(uint8_t) data`, which keeps 16 bits here. A value above 255 puts a word above 0xFF in the frame buffer, the CRC is computed over it, and the receiver sees a CRC error. The CRC routine itself is right. The control fails every check that carries such a value. The patch masks with `& 0xFFU`.
3. **File records alias the buffer.** Functions 20 and 21 treat the octet buffer as `uint16_t` and swap in place. The patch converts octet by octet.
4. **Variable-length arrays stop the image.** With the compiler default the image stops in function 23 (patched library too); fixed-size arrays (`__STDC_NO_VLA__`, a switch the library already has) work and save 1039 words (2.0 kB; flash_words=12866 with the arrays, 11827 without; two builds, `logs/size-vla-compare.txt`). Cause not isolated; other compiler versions not tried.
5. **A frame for another unit ends the server poll with a timeout error.** The library reads it as a reply of its own. No reply is sent, which is what Modbus asks.

## If you see this

- `error: identifier "uint8_t" is undefined`: pre-include `board/nmbs_c28x.h` (`logs/compile-no-uint8-errors.txt`).
- Requests with a register value above 255 time out: apply `patches/c28x.patch` (`logs/control-stock.txt`).
- No lines after the function 23 check, and a halted chip sits in ROM: define `__STDC_NO_VLA__` (`logs/halt-vla.txt`).
- No lines on the serial port: the port must be open before the reset; use `flash_run.sh`.

More in `FAQ.md`.

## Limits

Loopback only: no RS-485 transceiver, no direction pin, no second device, and no bus timing against a real master (the 3.5-character silent gap between frames, a real master's turnaround). Both roles run in one polled loop with no interrupts and no timeouts (the library's read and byte timeouts are set to 0 and the glue returns at once). SCI-B loopback does not check that the baud rate is right: transmitter and receiver share one divisor, so a wrong divisor would still pass. Function 43 (device identification) is switched off and not checked; the broadcast check covers function 06 only. Only `-O2`, `--abi=eabi` and one compiler version. Stack use was not measured. Which patch hunk fixes which check was not isolated one by one. After the logged runs, `flash_run.sh`, `host/capture.py` and `host/flash.js` changed; they then ran once on the board: programmed, `verifyBinaryProgram: ok`, `readback equal to image`, `MODBUS CHECK: PASS (93 checks passed, 0 failed)`, then the restore command of step 5 with a read-back equal to the backup (`logs/reader-steps-check.txt`).

## Where these facts come from

Machine: a Mac, CCStudio 21.0.1 scripting runner, one LAUNCHXL-F2800137 on one XDS110 probe, 2026-12-13. Expectation written before the first build, with a dated addendum: `EXPECTATION.txt`. Data: `RESULTS-ROWS.csv`, `logs/`. Backup and restore: `logs/flash-and-backup.txt`, `logs/restore.txt`. See also `AGENTS.md`, `FAQ.md`, `../nanomodbus/README.md` (the Arm server port), `../canopennode-c2000/README.md` and `../unity-c2000/README.md` (the other two ports on this board).
