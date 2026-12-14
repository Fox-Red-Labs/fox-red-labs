<!-- experiment
id: E368
board: LP-MSPM0L1306
date: 2026-12-11
status: line found
reached: verified
line: probe-rs 0.32.0 works on the LP-MSPM0L1306: it read flash equal to a backup and wrote and verified TI's blink in 0.67 to 0.85 s, three times out of three, with the LED pin check passing each time. pyOCD 0.47.0 as installed does not: its pack install exits 0 and installs nothing, and with TI's pack passed by hand the connect ends in "No cores were discovered!". With a user script and one option it connects, reads and writes.
stop: tools; pyOCD finds no core as installed; a user script gets it connected, reading and writing
page: none
-->
# Do probe-rs and pyOCD flash the LP-MSPM0L1306 from a Mac?

**Short answer.** probe-rs does. pyOCD does not connect as installed; with a user script and one option it connects, reads and writes (added 2026-12-12, below). On an Apple Silicon Mac, probe-rs 0.32.0 wrote and verified TI's blink on the LP-MSPM0L1306 in 0.67 to 0.85 s, three times out of three (the same image each time), and the LED pin, timed through OpenOCD, matched the pattern each time. pyOCD 0.47.0 with TI's pack stopped at "No cores were discovered!" before any write.

| Tool | Connect | Read | Write and verify | LED pin check |
|---|---|---|---|---|
| probe-rs 0.32.0 | Works with `--chip MSPM0L1306` | 64 of 64 words equal to a backup | 0.85, 0.67, 0.67 s | Pass, 3 of 3 |
| pyOCD 0.47.0 as installed | "No cores were discovered!" | Not reached | Not reached | Not reached |
| pyOCD 0.47.0 with a user script and one option (2026-12-12) | Works | 64 of 64 words equal to a backup, 3 of 3 | 3 of 3 written (`--format elf` needed for `.out`); no pyOCD verify, LED check and read-back instead | Pass, 3 of 3 |

Terms: [docs/vocab.md](../vocab.md). A **pack** is the device file pyOCD needs for a chip it does not carry itself.

**Question.** Both tools are common ways to flash an Arm chip with no vendor IDE, and both have public reports of trouble on MSPM0. Which of them works on this board today?

**What was expected.** Written before the first command: probe-rs connects, reads and writes; pyOCD fails to find a core, as an outside report says. Four of seven points held, two missed and one was not tried (a pyOCD write; tried 2026-12-12, below). The two misses are below.

## probe-rs

```
probe-rs read --chip MSPM0L1306 --protocol swd --probe <probe> b32 0x0 64
probe-rs download --chip MSPM0L1306 --protocol swd --probe <probe> --verify gpio_toggle_output.out
```

- The read returned the same 64 words as a backup taken with OpenOCD just before it.
- The download wrote the 440-byte image and verified it. The whole command took 0.91 to 1.33 s.
- After each download, the LED pin was timed through OpenOCD and matched 150, 150, 150, 900 ms.
- If you see `The connected chip could not automatically be determined` from `probe-rs info`: that command ignores `--chip` and cannot name this chip. Use `read` or `download` with `--chip MSPM0L1306`.
- `<probe>` is the value `probe-rs list` prints. With one probe plugged in, `--probe` can be left out.

Never add `--chip-erase` on an MSPM0. The runs here wrote main flash only.

## pyOCD

- If you see `Target type mspm0l1306 not recognized` after `pyocd pack install mspm0l1306` reported no error: the pack was not installed. `pyocd pack show` lists what is. The install exited 0 twice here and installed nothing; the address in pyOCD's index answers only after two redirects.
- Downloading the pack file and passing it with `--pack TexasInstruments.MSPM0L_DFP.1.2.1.pack` gets the target listed.
- The connect then ends in `No cores were discovered!`. A verbose run shows the debug port answering (DP IDR 0x6ba02477) and five access ports, then no core.
- No write was tried with pyOCD on 2026-12-11.

### Added 2026-12-12: pyOCD connects with a user script

- With [`pyocd_user.py`](../../mspm0l1306/logs/pyocd-base-fixup-2026-12-12/pyocd_user.py) passed by `--script` and `-O cmsis_dap.limit_packets=true`, pyOCD 0.47.0 connected and read 64 words equal to a backup, 3 of 3.
- The cause of "No cores were discovered!": access port 0 reports BASE 0xF0000002 ("entry present" bit clear) although a ROM table is at 0xF0000000, and pyOCD skips the port. The script checks for the table and tells pyOCD to use it.
- Without the option, a 256-byte read did not return in 40 s (LP-MSPM0L1306 with the script, 1 run; LP-MSPM0G3507 without it, 1 run).
- Control: an LP-MSPM0G3507 (BASE 0xF0000003) connects without the script when the option is given, 3 of 3, and behaves the same with the script, 3 of 3.
- Write: `pyocd load ... -e sector --format elf` of TI's blink after a restore each round erased 1 sector and programmed 512 bytes, 3 of 3, and the LED check passed each time. Without `--format elf` pyOCD stops at `unknown file format 'out'`.
- Still not tried: a debug session with pyOCD.
- Runs and the script: [mspm0l1306/logs/pyocd-base-fixup-2026-12-12](../../mspm0l1306/logs/pyocd-base-fixup-2026-12-12/README.md). Rows `connect_step / pyocd-arm64-user-script` and `blink_flash / pyocd-arm64-user-script` in `data/results/mspm0l1306.csv`.

Use OpenOCD ([the frl page](../frl.md)) or probe-rs on this board, or pyOCD with the script and the option above.

## Repeat it

- Host: Apple M5 Pro, macOS 26.5.1. Probe: the board's own XDS110, firmware 3.0.0.43.
- probe-rs 0.32.0: the `aarch64-apple-darwin` archive from its GitHub release page. pyOCD 0.47.0: `pip install pyocd==0.47.0` in a virtual environment.
- Image: TI's `gpio_toggle_output` from the MSPM0 SDK with the delays changed to 150, 150, 150 and 900 ms. `./start.sh mspm0l1306 blink` builds it and also writes it to the board ([the frl page](../frl.md)).
- Back up first: `python3 tools/frl/frl.py backup --board mspm0l1306`. Put it back after: `python3 tools/frl/frl.py restore <backup folder>` (the backup prints its folder).
- LED check: `python3 tools/frl/frl.py verify --board mspm0l1306 --pattern 150,150,150,900`.
- pyOCD pack by hand (`-L` follows the redirects):

```
curl -L -O http://software-dl.ti.com/msp430/esd/MSPM0-CMSIS/MSPM0L/latest/exports/TexasInstruments.MSPM0L_DFP.1.2.1.pack
pyocd cmd --pack TexasInstruments.MSPM0L_DFP.1.2.1.pack -t mspm0l1306 -u <probe> -c 'read32 0x0 32'
```

## Limits

- One Mac, one version of each tool. The probe-rs runs used one board and one probe. The 2026-12-12 pyOCD runs added an LP-MSPM0G3507 on its own probe as a control.
- Only the first probe-rs download changed what the board ran; the second and third wrote the same image again.
- The LED check connects with OpenOCD, and that connect resets the chip. So these runs do not show whether the program starts by itself after a probe-rs download.
- The board was backed up first and restored after, and the read-back matched.

Logs and the result against the expectation: [mspm0l1306/logs/probe-rs-pyocd-2026-12-11](../../mspm0l1306/logs/probe-rs-pyocd-2026-12-11/README.md). Rows: `blink_flash / probe-rs-arm64` and `blink_flash / pyocd-arm64` in `data/results/mspm0l1306.csv`. More answers for this board: [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md).
