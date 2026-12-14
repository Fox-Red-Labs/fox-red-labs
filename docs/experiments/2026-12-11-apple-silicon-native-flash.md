<!-- experiment
id: E365
board: LP-MSPM0L1306
date: 2026-12-11
status: works
reached: verified
line: Works on the LP-MSPM0L1306: the arm64 build of xPack OpenOCD 0.12.0-7, started from an arm64 Python on an Apple M5 Pro, backed up the chip, wrote and read back TI's blink in 0.6 to 0.7 s three times, passed the pin check each time, and restored the earlier image with a matching read-back. The compiler and SysConfig still ran as Intel programs under Rosetta.
stop: none
page: none
-->
# Does a native Apple Silicon OpenOCD flash the LP-MSPM0L1306 with no CCStudio?

**Short answer.** Yes. On an Apple M5 Pro, the arm64 build of xPack OpenOCD 0.12.0-7 wrote and read back TI's blink on the LP-MSPM0L1306 in 0.6 to 0.7 s, three times out of three. The whole command (prepare, build, write, check the LED pin) took 10.12 to 11.91 s. The image the board held before was backed up first and restored after, and the read-back matched.

| Run | Build | Write and read-back | Whole command | LED pin check |
|---|---|---|---|---|
| 1 | 2.9 s | 0.6 s | 10.12 s | Pass |
| 2 | 2.9 s | 0.6 s | 10.26 s | Pass |
| 3 | 4.1 s | 0.7 s | 11.91 s | Pass |

Terms: [docs/vocab.md](../vocab.md). **Rosetta** is the macOS layer that runs Intel programs on Apple Silicon. **arm64** is the native Apple Silicon build of a program.

**Question.** The Mac rows on [the frl page](../frl.md) before this one are an Intel Mac that flashed the board and an Apple Silicon Mac that built the image but had no board. Does the native arm64 build of OpenOCD, on Apple Silicon, flash the same board?

**What was expected.** Written before the first command: the chip is named, the backup reads twice identical, the write takes about 1 s, the whole command with a backup takes 13 to 14 s, the pin check passes three times with no connect error, and the restore reads back equal. Four of the five points held as written. The write was faster than guessed, 0.6 to 0.7 s, the same as the Intel build's 0.6 to 0.7 s (row `blink_flash_repeat`, `frl`).

## What ran

| Part | Version | Runs as |
|---|---|---|
| xPack OpenOCD | 0.12.0-7 | arm64, native |
| Python | 3.9.6, the one macOS ships | arm64, native |
| TI Arm Clang | 5.1.1.LTS | Intel, under Rosetta |
| SysConfig | 1.28.0 | Intel, under Rosetta |
| MSPM0 SDK | 2.11.00.07 | source |
| Probe | the board's XDS110, firmware 3.0.0.43 | |

To see which build of a program you have, run `file` on it: it prints `arm64` or `x86_64`. If `python3 -c 'import platform; print(platform.machine())'` prints `x86_64`, your Python is an Intel build; `/usr/bin/python3` from Apple's command line tools is arm64.

The steps, each through [the frl tool](../frl.md):

1. `identify` named the chip behind the probe (DEVICEID 0x1BB8202F).
2. `backup` read the 64 kB of main flash twice. Both reads were identical.
3. `run` three times: set the pattern 150, 150, 150, 900 ms in TI's `gpio_toggle_output`, build, write, read back, then time LED2 red (PA26) through the debugger. Measured levels on run 1: 150, 149 and 895 ms.
4. `restore` wrote the backup back. The read-back matched the backup.
5. A second `backup` read the same bytes again.

## Do it yourself

You need the tools in [the frl page's list](../frl.md), with one change: download the `darwin-arm64` archive of xPack OpenOCD 0.12.0-7, not `darwin-x64`.

Run these from the repository folder, with the archive in your downloads folder:

```
mkdir -p ~/openocd-arm64
tar xzf ~/Downloads/xpack-openocd-0.12.0-7-darwin-arm64.tar.gz -C ~/openocd-arm64
xattr -dr com.apple.quarantine ~/openocd-arm64/xpack-openocd-0.12.0-7
export FRL_OPENOCD=~/openocd-arm64/xpack-openocd-0.12.0-7
python3 tools/frl/frl.py doctor --board mspm0l1306
./start.sh mspm0l1306 blink
```

`doctor` prints `OK: ready for LP-MSPM0L1306 blink-pattern by the terminal route` when the tools are found. The last command backs the board up, builds, writes and checks the LED. It prints a line that starts `OK:`, then the time it took. This block ran on 2026-12-11, with the archive in the downloads folder, and took 13.8 s by the shell's clock (the tool printed 13 s). More than one board was plugged in for that run, so the last line had `--probe <probe serial>` added; `python3 tools/frl/frl.py detect` lists the serials. With one board plugged in, run it as shown.

If macOS says the program cannot be opened because it is from the internet, the `xattr` line above is the fix. More answers for this board: [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md).

## Limits

- One board, one probe, one Mac: only the LP-MSPM0L1306 ran here.
- The LED pin check connects with OpenOCD, and that connect resets the chip.
- The compiler and SysConfig ran under Rosetta, so this is a native write path, not an install with no Rosetta.
- Three runs, plus one run of the block above. The times are from the computer's clock.

Logs, the expectation and the per-step record: [mspm0l1306/logs/frl-2026-12-11-apple-silicon](../../mspm0l1306/logs/frl-2026-12-11-apple-silicon/README.md). Rows: `blink_flash_repeat / frl-openocd-arm64` and `time_to_blink / cli-frl-run-arm64` in `data/results/mspm0l1306.csv`.
