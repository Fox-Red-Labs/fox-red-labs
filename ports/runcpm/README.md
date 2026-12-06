# RunCPM (CP/M 2.2) on the LP-AM243 (AM2434): boot time and Z80 speed on a Cortex-R5F

Yes. RunCPM, unchanged, boots to the `A0>` prompt in 2.2 s on one Cortex-R5F core of the LP-AM243 LaunchPad development kit, with the console on the USB serial port and the CP/M drives in a 640 kB RAM disk. Its Z80 passes all 67 groups of the ZEXDOC instruction exerciser in each of three runs, in 331.3 s by the chip's cycle counter: 46.7 billion emulated T-states if the published count applies, which is 141 MHz of Z80, or 35 times a 4 MHz Z80. The proof script's checks pass 92, 92 and 93 of 93; the one miss is a clock-agreement check (board against Mac, within 0.1 percent) at 0.128 and 0.105 percent. The image is 147.6 kB and uses 782.6 kB of RAM. **Status: Works.** Flash was not written.

**Upstream:** RunCPM (CP/M 2.2 emulator by Marcelo Dantas, MockbaTheBorg), commit `12fc57a`, MIT, no change to its source. **Proof logs:** `ports/runcpm/logs/proof-run1.txt`, `proof-run2.txt`, `proof-run3.txt`.

Terms: [vocab](../../docs/vocab.md), [LP-AM243 FAQ](../../am243x/FAQ.md). 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it) and `<probe serial>` is the probe's serial number. **T-state** is one Z80 clock cycle. **ZEXDOC** is Frank Cringle's Z80 instruction exerciser: it runs each instruction group over many register and flag values and compares a checksum. **CCP** and **BDOS** are CP/M's command processor and system-call layer. Checked 2026-12-05 on an Intel Mac, macOS 26.5, MCU+ SDK for AM243x 12.01.00.33, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0, CCStudio 21.0.1 (its DSLite loads the image), on one LP-AM243 with the boot switches as shipped.

## The board

| Part | Fact |
|---|---|
| Core | R5FSS0-0 Cortex-R5F at 800 MHz (`am243x/README.md`); the other cores are idle |
| Memory | 2 MB OCSRAM; core 0 gets 1,280 kB of it (0x70080000 to 0x701D0000), no DDR on this package |
| Console | UART0, the probe's second serial port (`<port>`), 115200 baud, 8N1 |
| Load | RAM only, with `am243x/tools/ram_run.js` (set `FRL_PROBE=<probe serial>` or `FRL_CCXML=<your .ccxml>`); the flash was not written and a power cycle brings back the flash firmware |

## What is here

| Part | File |
|---|---|
| RunCPM, commit `12fc57a`, MIT | `third-party/runcpm/` (what was copied and left out: its `README.md`) |
| Host layer: console on the UART, RAM disk, the board clock | `board/abstraction_am243.h`, `board/ramdisk.h`, `board/main.c` |
| Programs written for this port (Z80 source, built by `build.sh`) | `board/disk/UPTIME.ASM`, `PUTF.ASM`, `PATN.ASM`; assembler `host/z80asm.py` |
| Programs fetched, not kept in the repository | ZEXDOC.COM and ZEXALL.COM: `host/fetch_programs.sh` |
| Build, proof script, three-run wrapper | `build.sh`, `host/runcpm_host.py`, `host/run3.sh` |
| Logs | `logs/` |

## Ten-minute path

Needs: CCStudio 21.0.1, the MCU+ SDK for AM243x 12.01.00.33 under `~/ti` (or `FRL_AM243_SDK=<folder>`), TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0 and `pip install pyserial`; the install steps are in [`am243x/README.md`](../../am243x/README.md).

1. Build (about 20 s, plus the first fetch of the exerciser). Without the SDK, `build.sh` stops with `MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK`.

```bash
ports/runcpm/build.sh      # writes ports/runcpm/out-runcpm/runcpm.out, runcpm.map, size.txt
```

2. Run it with the console open, as in `am243x/README.md`. Set `FRL_PROBE=<probe serial>` first, or `FRL_CCXML=<your .ccxml>`.

```bash
export FRL_PROBE=<probe serial>
python3 am243x/tools/ram_capture.py ports/runcpm/out-runcpm/runcpm.out run.log --port <port> --until "A0>"
```

3. Talk to it in any terminal program at 115200 baud (for example `screen <port> 115200`), or let the script do it (it reads `FRL_PORT=<port>`, or pass `--port`): `python3 ports/runcpm/host/runcpm_host.py run ports/runcpm/out-runcpm/runcpm.out log.txt`. Type `DIR`, `TYPE HELLO.TXT`, `PUTF NOTE.TXT` (it reads lines from the keyboard until an empty one and writes them to NOTE.TXT), `ZEXDOC`. Type a character at a time or paste slowly: the UART has a 64-byte receive FIFO and nothing holds the sender back.

### How it is put together

RunCPM wants a host file system: a folder per drive (`A`), a folder per user area (`A/0`), one file per CP/M file. Its own `abstraction_*.h` files (Arduino with an SD card, Posix, Windows) supply that and the console. `board/abstraction_am243.h` is the one for this board, modelled on the Posix one with the same function names and return codes. Upstream's `main.c` includes `abstraction_posix.h`; the board file defines that header's include guard first, so upstream's file is skipped and upstream's `main.c` compiles as shipped (`-include`, `-Dmain=runcpm_main` to rename its `main`, `-DCCP_INTERNAL` to use the CCP written in C). No Digital Research binary is needed to boot.

The RAM disk (`board/ramdisk.h`) keeps files as plain byte arrays under their host path (`A/0/PUTF.COM`): 48 files, 4 kB chunks from a 640 kB pool, at most 384 kB a file, with the gap-reads-as-zeros behaviour of a host file system. The files the image carries are compiled in by `host/mkdisk.py`. A reset or power cycle empties the disk and refills it from the image; nothing is kept in flash.

Three I/O ports are the board's own: a CP/M program that reads port F0 gets the top byte of the board's millisecond clock and latches the rest for ports F1 to F3 (`UPTIME.COM` prints it). The console also reports its own times to the host (see "Measured").

## What the proof checks

`host/runcpm_host.py` loads the image, waits for the first `A0>`, types commands a character at a time (waiting for each echo) and checks 93 things:

| Group | Checks |
|---|---|
| Boot | prompt reached; banner, clock estimate and CPU model printed; the board reports the time it reached the prompt |
| Disk | `DIR` lists the 6 files the image put on the disk; `TYPE HELLO.TXT` returns its exact bytes |
| Write | `PUTF T.TXT` takes three typed lines from the console; `TYPE T.TXT` returns the same bytes; `PATN` writes 64 records of a byte pattern and reads them back; `DIR` lists both new files |
| Warm boot | a `^C` at the prompt warm-boots; `T.TXT` is unchanged; `PATN V` verifies all 8,192 pattern bytes (8.0 kB) again (every program's exit is also a warm boot) |
| Z80 | ZEXDOC ends with "Tests complete", prints 67 group lines, each ends in OK; none says ERROR |
| Clock | the board's cycle-counter time for the exerciser against the Mac's time for the same two lines |

The CP/M programs written for the port: `PUTF` is the console-input program (BDOS function 10, line read with echo, then record writes); `PATN` checks the file system byte for byte; `UPTIME` reads the clock. The same programs, ZEXDOC and the same typed input run on the Mac's own RunCPM build (Posix, `-DSTREAMIO`) before they went to the board: `logs/zexdoc-mac-reference.txt` is that ZEXDOC run, 67 groups OK.

## Results

Three runs, each a fresh RAM load (`logs/proof-run1.txt` to `3`). `logs/first-set/` and `logs/second-set/` hold two earlier sets of three runs from before the script's clock check was corrected (91 of 92 in each); the figures here are from the current set:

| Run | Checks passing | Exerciser, board clock | Mac clock, same two lines | Difference |
|---|---|---|---|---|
| 1 | 92 of 93 | 331.305 s | 330.881 s | +0.128% |
| 2 | 92 of 93 | 331.313 s | 330.965 s | +0.105% |
| 3 | 93 of 93 | 331.302 s | 330.988 s | +0.095% |

ZEXALL, which also tests the undocumented flag bits, was run once more the same way (`logs/zexall-run.txt`): 93 of 93 checks, all 67 groups OK, 331.271 s (35.27 times a 4 MHz Z80), clock difference +0.085 percent.

The one failing check in runs 1 and 2 is the clock check (within 0.1 percent). Everything else, 92 checks including all 67 ZEXDOC groups, passes in each run. The cause of the 0.1 percent was not traced; the row `clock_error_percent` records it.

## Measured

| What | Number | Row |
|---|---|---|
| Image (code, read-only data, initialised data) | 151,136 bytes (147.6 kB): 149,856 text and read-only data, 1,280 data. Of it, RunCPM's own object (Z80 core Model 1, BDOS, CCP, host layer) is 75,744 and the disk files 18,091 | `port_flash_bytes` |
| RAM | 801,344 bytes (782.6 kB): 775,488 zero-initialised (655,360 RAM-disk pool, 65,536 Z80 memory), 8,192 libc heap, 16,384 stack, 1,280 data. 925,288 of core 0's 1,310,720 bytes (1280.0 kB) of OCSRAM are spanned | `port_ram_bytes` |
| Start to the first `A0>` | 2,208 to 2,210 ms by the cycle counter (from its reset after board start-up), of which upstream's clock estimate is 2,170 to 2,172 ms; 2.3 to 2.5 s by the Mac after the load command returned | `runcpm_boot_ms` |
| Upstream's own clock estimate | 290,034,012 T-states in 2,170 ms: 133.7 MHz (it prints "133 MHz"); the Mac, same code, prints 290,034,012 in 48 ms | `runcpm_estimate_mhz` |
| ZEXDOC, all 67 groups | 331.30 s, three runs within 0.01 s | `runcpm_zexdoc_s` |
| Emulated speed | 46,734,978,649 / 331.30 s = 141.1 million T-states a second, 35.27 times a 4 MHz Z80 | `runcpm_z80_mhz_equiv` |
| Console input and the proof's pass counts | `PUTF` stores 3 typed lines and `TYPE` returns them; checks 92, 92 and 93 of 93 | `port_repl_checks` |

**How the speed is derived.** RunCPM's core does not count T-states. The exerciser's total comes from another source: the README of superzazu/z80 (MIT, commit `d64fe10`) lists `zexdoc.cim` at 5.76 billion instructions and 46.73 billion cycles, a figure it takes from z80emu and checks both emulators against. RunCPM's ZEXDOC.COM is not that file byte for byte (8,585 bytes (8.4 kB) against 8,588; 1,193 bytes (1.2 kB) differ, the first at offset 48, where the end-of-text address and message differ), so the same test sequence is assumed, not proved. The time is the board's cycle counter (the PMU, summed to 64 bits by a 500 ms callback, read as milliseconds at 800 MHz) between the exerciser's first line and its "Tests complete", reported by the board to the host. The speed is T-states divided by that time. Upstream's own estimate (133.7 MHz) runs a four-instruction loop; the exerciser's mix gives 141.1.

**Compared with published numbers.** The header of upstream's `cpu1.h` says this core (Model 1) runs at 6 MHz on an Arduino Due (Cortex-M3 at 84 MHz): 0.071 emulated MHz per host MHz; this board gives 0.176. The RunCPM issue "Speed tests" (#87) has a Teensy 4.0 (Cortex-M7 at 600 MHz; the thread names the board, not the clock) finishing a BASIC Mandelbrot in under 8 s, which a commenter put at about 143 MHz of Z80: the same figure as this board's 141 MHz from a different, T-state-counted method, so the match is loose. The same page has an ESP32 at 45 s and a Teensy 3.6 at 28 s for the same program, against 52 s for a 22 MHz Z80. The Intel Mac's own estimate is 6,042 MHz.

## Limits

- The disk is RAM: a reset or power cycle drops everything written, and the image's six files come back. "Survives a warm boot" means a program exit or `^C`, not a reset.
- 640 kB of files in all, 48 files, 384 kB each at most; one drive (`A`) at start. Further drives and user areas are created by the CP/M commands that make them.
- No PUN: or LST: files (the two device files RunCPM keeps as host files): those calls return without writing. No CP/M 3, no banked memory (the build is CP/M 2.2 with the 64 kB TPA RunCPM uses by default), no real-time clock: the BDOS date calls need a host clock this port does not have.
- Receive has no flow control and a 64-byte FIFO: type slowly, or send a character and wait for the echo as the script does (see "If it does not work").
- Only upstream's Model 1 Z80 core was built and run. Models 2 to 4 (`CPU=cpu2.h` and on) build the same way and were not run.
- The speed uses the published T-state count of a ZEXDOC that is not byte-identical to the one run (see above).

## Programs and licences

Kept in the repository (written for this port, source in `board/disk/`): UPTIME, PUTF, PATN and the text file HELLO.TXT that `build.sh` writes. Not kept: ZEXDOC.COM and ZEXALL.COM, Frank Cringle's exerciser, GNU GPL version 2 (the licence in its source, `zexall.src`; not read in the binary), fetched by `host/fetch_programs.sh` from RunCPM's `DISK/A0.zip` at the pinned commit into `out-runcpm/fetched/` (SHA-256 of ZEXDOC.COM `9983008770347bcbb8ebe103fc27b1edcb52a0c39932d4c38797481bf40a9924`, ZEXALL.COM `07f72770b73273799c681925b04d8f50848ebd3a530add01b577e0f41d38f99f`) and built into the image, so an image built here is a GPL work to pass on as such. The rest of that archive (DDT, ASM, PIP, MBASIC, Z80ASM and others) mixes licences and is not used. RunCPM itself is MIT.

## Changes to upstream

None to its files. The board layer is added around them (`-include`, `-Dmain=runcpm_main`, `-DCCP_INTERNAL`); `usleep()`, which upstream names in its throttle branch (off by default), is a stub in `board/main.c`.

## The line

The MCU+ SDK 12.01.00.33 has no CP/M or Z80 example (none found in its `examples/` tree). What existed: RunCPM's three host layers, one of which (Posix) is nearly what a bare-metal board needs; what was written: one host layer, a RAM disk and a board main. Nothing broke in the port itself.

Verdict: runs. Would upstream take it? It could: a `abstraction_am243.h` is the kind of file the project holds (it ships Arduino, Posix, Windows and RunVT ones), but this one leans on a TI SDK main and a RAM disk that other boards do not need; the useful piece for upstream is the RAM-disk header.

## If it does not work

**`set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>`.** Cause: the loader does not know which probe to use. Fix: set one of them, as in step 2. There is no default probe.

**`set FRL_PORT or pass --port`, or a serial open error.** Cause: no console port was named, or several probes are plugged in. Fix: set `FRL_PORT=<port>` or pass `--port <port>`, the probe's second serial port. The scripts do not guess among several probes.

**`CCStudio scripting/run.sh not found`.** Cause: CCStudio is not under `/Applications/ti` or `~/ti`. Fix: install CCStudio 21.0.1 or set `FRL_CCS` to its `ccs` folder. `ram_capture.py` and the host script search only those folders and `FRL_TI_ROOT`.

**`load failed:` followed by loader output, or an empty console.** Fix: see the console and load entries in the [LP-AM243 FAQ](../../am243x/FAQ.md).

**The proof reports `FAIL clock: board and Mac agree on the exerciser's time within 0.1 percent`.** The board's clock reads 0.1 percent longer than the Mac's (suspected: the 800 MHz taken as exact, the Mac's clock, or USB latency of the two lines). Fix: none needed; the other 92 checks pass.

**Garbled or missing characters at `A0>`.** Cause: the UART's 64-byte receive FIFO overran, because nothing holds the sender back. Fix: type a character at a time or paste slowly. The UART has a 64-byte FIFO and no flow control here.

**Files written at the prompt are gone after a reset.** Cause: the disk is RAM and refills from the image. Fix: none; only a reset empties it. It is how this port is built.

**`preflight_image.py` refuses the image.** Cause: that check assumes flash at address 0 and SRAM at 0x20000000, and this image is RAM-loaded at 0x70080000. Fix: ignore it; the image is never flashed. The check does not know RAM-loaded images.

## Where these facts come from

Logs in `logs/`: `proof-run1.txt` to `3` (the three runs), `zexall-run.txt` (ZEXALL, one run; its result is under Results), `zexdoc-mac-reference.txt`, `size.txt`. Numbers: `RESULTS-ROWS.csv`. Upstream: https://github.com/MockbaTheBorg/RunCPM (commit in `third-party/runcpm/README.md`); T-state count: https://github.com/superzazu/z80 (README, commit `d64fe10`); speed comparison: https://github.com/MockbaTheBorg/RunCPM/issues/87.
