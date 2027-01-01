# Does CANopenNode run on the LAUNCHXL-F2800137, with its 16-bit char?

Yes, in internal loopback. CANopenNode (Apache-2.0, the pinned copy in `third-party/canopennode`) runs on the LAUNCHXL-F2800137's classic CAN controller (DCAN) with the controller talking to itself: no transceiver, no wire, no CAN pin muxed. One 39.8 kB image holds a CANopen device (heartbeat producer, one TPDO, one RPDO, SDO server, emergency) and, on the same stack, an SDO client and NMT master. It runs 23 checks at power-up, prints one line per check on the probe's serial port, and passed 23 of 23 in each of 3 resets. It needs 12 stack files patched (47 hunks, `patches/c28x.patch`), because the stack assumes an 8-bit `char`. It was never on a real bus.

Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md), this folder's [FAQ](FAQ.md). **CANopen** is a higher-layer protocol on CAN. **SDO** reads and writes entries of a device's object dictionary (the table of its settings and values). **PDO** is a process-data frame (**TPDO** sent by the device, **RPDO** received). **NMT** is the network state control (start, stop). **Octet** is an 8-bit value; on this chip a C `char` is 16 bits, so an octet sits in one 16-bit word. 1 kB = 1,024 bytes; sizes in bytes count 2 per C28x word. Checked 2026-12-13 with C2000 compiler cl2000 25.11.1.LTS, C2000Ware 26.02.00.00 LTS, CCStudio 21.0.1 (scripting runner, probe firmware as installed), pyserial 3.5.

## The board

| Part | Fact |
|---|---|
| Chip | TMS320F2800137, C28x CPU at 120 MHz (set in `board/hw.c`) with an FPU; 256 kB flash, 36 kB RAM (`c2000-launchpad/README.md`) |
| Debugger | Onboard XDS110 probe, 2-pin cJTAG (`c2000-launchpad/README.md`) |
| CAN | DCAN, classic CAN, internal loopback and silent mode; no pin muxed (`board/hw.c`) |
| Console | SCI-A on GPIO28 (RX) and GPIO29 (TX), 115200 8N1, through the probe's first serial port (`board/hw.c`) |
| LED | GPIO20 (`c2000-launchpad/README.md`); this image does not use it |

## Ten-minute path

1. Back up the flash twice and compare the two files (`c2000-launchpad/tools/c2kbackup.js` under `tools/frl/lock.py`; commands in `logs/flash-and-backup.txt`). Bench, terminal.
2. Build: `cd ports/canopennode-c2000 && bash build.sh`. You should see `compiler warnings: 3` and a `size.txt` line.
3. Make the flash image, write it and capture one run: `bash mkraw.sh out`, then `PROBE=<probe serial> bash flash_run.sh logs/my-run1.txt`. You should see `verifyBinaryProgram: ok` and, in the log, `CANOPEN CHECK: PASS  (23 checks passed, 0 failed)`.
4. To restore the board, write the backup back with `c2000-launchpad/tools/c2kflashback.js` and compare the read-back (`logs/restore.txt`).

`flash_run.sh` takes the probe's serial number from `PROBE`.

## One-command build

`bash build.sh` builds `out/canopen.out` from a patched copy of `third-party/canopennode`; `NOPATCH=1` builds the stack as upstream has it (the control). It never touches a board. Build time was not recorded.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Checks | 23 of 23, in each of 3 resets | image's own lines on SCI-A | measured | `logs/run1.txt` to `run3.txt` |
| Flash | 39.8 kB (20.4k words) | `-O2`; map: `.text` 16.4k words, `.const` 3,650, `.cinit` 288 | measured | `logs/size.txt`, `logs/canopen.map` |
| RAM | 14.4 kB (7.4k words) | `.bss` 4,340 + `.data` 908 + 2,048 words (4 kB) of stack the linker reserves = 7,296 words; the other 88 words are not itemized; stack use not measured | measured | `logs/size.txt`, `logs/canopen.map` |
| Heartbeat period | 250.0 ms (2500 tenths of a millisecond, all 3 runs) | mean of 8 intervals on the chip's CPU timer; not checked against an outside clock | measured | `logs/run1.txt` to `run3.txt` |
| SDO expedited read | 614 us mean (min 612, max 743) | 1,000 transfers per run, client and server in one loop, board microsecond counter | measured | `logs/run1.txt` to `run3.txt` |
| SDO expedited write | 615 us mean | same | measured | same |
| Segmented 200 octet transfer | 17.8 ms read, 17.1 ms write | one transfer; same in all 3 runs | measured | `logs/run1.txt` to `run3.txt` |
| TPDO at 50 ms for 2 s | 40 frames, values 1 to 40, mean period 50,000 us | CPU timer stamps | measured | `logs/run1.txt` to `run3.txt` |
| Stack patch | 12 files, 47 hunks | counted in the patch | computed | `patches/c28x.patch` |

Loopback ignores the pins, so these say nothing about a real bus. Rows are in `RESULTS-ROWS.csv`. `EXPECTATION.txt`, written before the first build, expected 30 to 50 kB and 20 to 26 checks (held), a 0.7 to 1.3 ms SDO round trip and 20 to 35 ms for the segmented read (both came in lower), and RAM of 8 to 12 kB "with stack" (static part held; with the 4 kB stack it is 14.4 kB). Its addendum lists each one.

## If you see this

- `FAIL CO_CANopenInit -12 info=1014` at start-up: the stack is unpatched; build without `NOPATCH=1` (`logs/control-unpatched.txt`).
- `error #20: identifier "uint8_t" is undefined`: cl2000 has no 8-bit types; see problem 1 below and `FAQ.md`.
- No lines on the serial port after a write: the chip keeps the old image until it is reset, and the port must be open before the reset; use `flash_run.sh`.
- `IDLE ... nmt=127` after the result: correct. The emergency check leaves an error in the dictionary and the node goes to pre-operational.

More in `FAQ.md`.

## Which CAN block

The F2800137 has DCAN, the classic CAN block (`CANA_BASE` 0x48000; driverlib `can.h`, `can.c`, six CAN examples in C2000Ware). This port uses it, because it is the only CAN block the chip's driverlib supports and its loopback is clean: `CAN_enableTestMode(CAN_TEST_LBACK | CAN_TEST_SILENT)` feeds the node's own frames back and keeps the TX pin recessive, and a frame in loopback needs no acknowledge from anyone.

The other candidate was MCAN (the CAN FD block). `hw_memmap.h` in the F280013x driverlib lists MCAN addresses (`MCANA_BASE` 0x5C600), but the folder has no MCAN driver and no MCAN register header, and a ported F280015x MCAN example in this repo stopped at a missing header (`c2000-launchpad/AGENTS.md`). The MCAN registers were not read: a read of absent peripheral space can fault. So MCAN is not ruled out by hardware, only by missing software support, and CANopenNode v4 sends classic frames only anyway.

## What is here

- `board/CO_driver_target.h`, `board/CO_driver.c`: the CANopenNode driver for DCAN, from upstream's `example/CO_driver_blank.c`. Standard frames only; matching against the stack's receive buffers is in software (mailboxes 1 to 23 are a receive block that accepts every identifier, mailbox 24 closes it, `board/hw.c` line 6). One transmit mailbox with a 16 frame ring in front of it (`TXQ`, `board/CO_driver.c` line 78), so frames leave in the order written. No interrupts: `CO_CANpoll()` runs from the main loop, so the stack's lock macros are empty.
- `board/hw.c`, `board/hw.h`: clock (120 MHz from the crystal PLL, `USE_PLL_SRC_XTAL` in `build.sh`), SCI-A console on GPIO28 and GPIO29, CPU timer 1 as the clock, and every DCAN register access. Only plain unsigned types cross this header (see problem 1 below).
- `board/gen_od.py`, `board/OD.c`, `board/OD.h`: the object dictionary, built from the dictionary CANopenEditor generated for upstream's `example/DS301_profile.xpd` (the same method as `ports/canopennode`), with node 10, heartbeat 250 ms, TPDO1 (0x18A) mapping 0x2000, RPDO1 listening on 0x18A and mapping 0x2004, and test objects 0x2001 (u8), 0x2002 (u16), 0x2003 (u32), 0x2010 (200 octets).
- `board/main.c`: node 10, the 23 checks, the output lines.
- `board/f2800137_canopen.cmd`: link file (code and constants in flash, data and stack in RAMLS0+LS1).
- `patches/c28x.patch`: the changes to the stack. `build.sh` copies the stack to `out/stack` and applies it, so `third-party/canopennode` is untouched.

## How the write and the capture work

The write is the main flash only (0x80000 to 0xBFFFF, normal erase and program through the debugger's flash tool, then `verifyBinaryProgram`); nothing touches OTP or the boot configuration. `host/capture.py` holds the serial port open (pyserial needed), resets through the probe, and records every line until the result and two `IDLE` lines have arrived. After the result line the image keeps running the stack and prints `IDLE` every 2 s.

## What the port changes, and the problems it hit

The port is a DCAN driver and hardware layer, the dictionary generator reused, a self-checking `main.c`, and a patch to the stack for the 16-bit `char`. No CANopenNode driver for a C2000 part was found in the repository or C2000Ware. The build links with 3 compiler warnings (one set-but-unused variable, two unreachable `break`s that are in upstream, `logs/build-warnings.txt`). Problems 1 to 5 come from the 16-bit `char`. Problems 6 and 8 come from the 16-bit `int`. Item 7 was expected and did not happen in this build. Problem 9 is the driver's single transmit mailbox. Each carries a cause tag.

1. **No 8-bit type.** `<stdint.h>` of cl2000 has no `uint8_t` or `int8_t`. The port defines `unsigned char` (16 bits, holding 0 to 255) in `CO_driver_target.h`. driverlib's `hw_types.h` defines its own `uint8_t`, so the two cannot meet in one file: hardware access sits in `hw.c`, which never includes the stack, and the two sides pass `unsigned int`.
2. **`CO_getUint16/32`, `CO_setUint16/32` copy words, not octets.** They use `memmove(..., sizeof(value))`, which copies 1 or 2 words for a 16 or 32 bit value, where the frame holds 2 or 4 octets in 2 or 4 words. Every size field, abort code and emergency code is wrong. Rewritten octet by octet in `CO_driver.h`, and the `memcpy` calls of 32-bit sizes and codes in the SDO and emergency code now call them.
3. **`sizeof(uint16_t)` and `sizeof(uint32_t)` used as an octet count** in the length checks of the heartbeat, SYNC, TIME, emergency, consumer and storage objects (1 and 2 on this chip, not 2 and 4). Replaced by 2 and 4. The control build without the patch stops at start-up with `CO_CANopenInit -12 info=1014` (`logs/control-unpatched.txt`).
4. **Dictionary values are native, frames are octets.** A `uint32_t` in the dictionary is two words; the SDO server, PDOs and getters move octets, one per word. `OD_readOriginal`, `OD_writeOriginal`, `OD_get_value` and `OD_set_value` now pack and unpack the multi-octet entries (the ones flagged `ODA_MB`), and the typed getters pass lengths in octets instead of `sizeof`. Single octet and string entries are unchanged.
5. **A bare `(uint8_t)` cast does not cut to 8 bits.** `PDOconfigMap` took the mapping word 0x20040020 and made sub-index `(uint8_t)(map >> 8)` = 0x0400 instead of 0, so the RPDO mapping was refused, the stack raised an emergency (0x8200, bit 0x1A, `logs/dev-before-sub-index-mask.txt`) and the node fell to pre-operational. Fixed with `& 0xFFU` at the two sites. The same cast on the way to the wire is harmless because the driver masks every octet to 8 bits when it hands a frame to the controller. The same trap broke the 200 octet check in the test code (`logs/dev-test-cast-200-octet.txt`).
6. **`uint16_t * 1000U` overflows.** The PDO event timers compute `eventTime * 1000U` in a 16-bit `unsigned int`. Cast to `uint32_t` at two sites in `CO_PDO.c`. No check triggers it (the event time is 0 here).
7. **`float64_t` is 64 bits in this build.** cl2000's `double` is 64 bits under `--abi=eabi`, which `build.sh` uses, and 32 bits only under the older COFF ABI (compile probe, `ports/unity-c2000/logs/compile-probes.txt`). `EXPECTATION.txt` expected 32 bits. No 64-bit float is in the dictionary, so no run uses one. It applies to COFF ABI builds only.
8. **A printf that takes 16-bit `int` arguments** shifts every later argument when a 32-bit value goes through `%d`. `main.c` has its own small printf whose `%u` and `%d` read `unsigned long` and `long`, and casts every argument.
9. **One transmit mailbox.** A heartbeat queued behind an NMT frame asked for the same buffer as the periodic heartbeat. CANopenNode flagged a transmit buffer overflow (emergency 0x8110), which set the communication bit of the error register and sent the node to pre-operational, where the TPDO stops (`logs/dev-before-tx-ring.txt`, the `SEND` lines). Fix: a 16 frame ring in front of the mailbox (`TXQ`, `board/CO_driver.c` line 78).

Verdict: works in loopback. A real bus, bus-off recovery, error counters, interrupts and CAN timing at the pins are untested.

## What a real two-node bus needs

Leave out `CAN_enableTestMode`, mux the DCAN TX and RX pins, and add a second node and 120 ohm termination at both ends. Not tried; the pin numbers were not checked against the schematic.

## Limits

Internal loopback only. Polled; no interrupts (`CO_CANpoll()` runs from the main loop in `board/main.c`). Classic frames, 11 bit identifiers. Bitwise PDO mapping, block SDO, LSS and the ASCII gateway are off and were not run; the patch does not cover them. The stack's own tests were not run on the C28x.

## Where these facts come from

Machine: a Mac, CCStudio 21.0.1 scripting runner, one LAUNCHXL-F2800137 on one XDS110 probe, 2026-12-13. Data: `RESULTS-ROWS.csv`, `logs/`. See also `AGENTS.md`, `FAQ.md`, `../canopennode/README.md` (the Arm port).
