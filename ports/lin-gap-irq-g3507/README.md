# The LIN compare interrupt on an idle line, LP-MSPM0G3507

Matched on hardware: with UART0's LIN counter set up as [libxr issue 366](https://github.com/xrobot-org/libxr/issues/366) describes (clear on a falling edge of RXD, compare match, `LINC0` 6598), the match interrupt fired 3,047 to 3,048 times in 5 SysTick seconds on an idle line, about 609.5 a second, in every run. The issue reports about 600 a second, and 40 MHz / 65,536 is 610.35 a second. The issue's own setup jumpered PA10 to PA11; this page used the UART's internal loopback, so no wire and no second board were used. The host clock puts each window at about 4.94 s, so the rate on host time is 614 to 618 a second (Limits). A handler that masks the match interrupt after one match and unmasks it when a byte arrives cut it to 1 interrupt in 5 s at idle; that fix is a model handler in a small test image, and the libxr driver itself was not built or run.

All four lines are from internal loopback, no wire (trimmed from `logs/run-80mhz-1.txt`: window C and the `sent=` and `cnt=` fields are left out).

```text
WINDOW A-counter-off ticks=500 irq=0 match=0 rx=0 other=0
WINDOW B-idle        ticks=500 irq=3048 match=3048 rx=0 other=0
WINDOW D-fix-idle    ticks=500 irq=1 match=1 rx=0 other=0
WINDOW E-fix-traffic ticks=500 irq=100 match=50 rx=50 other=0
```

Terms: [vocab](../../docs/vocab.md). The **LIN counter** is a 16-bit counter inside the UART that measures gaps on the receive line. **Compare match** raises an interrupt when it equals `LINC0`. **Loopback** feeds the UART's transmitter into its own receiver inside the chip. 1 kB = 1,024 bytes.

Contents: [What it does](#what-it-does), [Build and run](#build-and-run), [What was measured](#what-was-measured), [Limits](#limits). FAQ entry for this problem: [LP-MSPM0G3507 FAQ](../../mspm0g3507/FAQ.md) (the proposed row is in `BOARD-DOC-LINES.md`).

## What it does

`board/main.c` sets `LINCTL` to 0x43 (counter enabled, zero on a falling edge of RXD, compare match) and `LINC0` to 6598, with the CPU at 80 MHz from the PLL and the UART clock at 40 MHz (`board/lin-80mhz.syscfg`), turns on the `LINC0` match interrupt and counts UART0 interrupts by cause over 5 s windows timed by SysTick. Five windows in a loop:

| Window | Setup |
|---|---|
| A counter-off | `LINCTL` 0; the control |
| B idle | the issue's setup; the handler only clears the flag, as the driver in the issue does |
| C traffic | same, one byte (0x55) every 100 ms through the loopback |
| D fix-idle | the handler masks the match interrupt after a match; a receive interrupt unmasks it |
| E fix-traffic | the fix, one byte every 100 ms |

The loopback is on only inside a window; results are printed after it, so the console does not disturb the count. In the traffic windows the transmitted bytes also appear on PA10.

## Build and run

Warning before step 2: the flash step overwrites the board's main flash, so the program on the board now is lost unless you run the backup first. The backup is what step 3 restores. NONMAIN is only read, never written.

1. `bash ports/lin-gap-irq-g3507/build.sh`, then `python3 tools/preflight_image.py mspm0g3507 ports/lin-gap-irq-g3507/out-80mhz/lin.out`; you should see `cpuclk 80000000` (`logs/size-80mhz.txt`).
2. Back up, flash, capture (pyserial needed): `python3 tools/frl/frl.py backup --board mspm0g3507 --probe <probe serial>` ends with `OK: backed up to <folder>`; `python3 tools/frl/frl.py flash --board mspm0g3507 --image ports/lin-gap-irq-g3507/out-80mhz/lin.out --probe <probe serial>` ends with `OK: programmed and read back lin.out` (`logs/flash-80mhz.txt`); `bash ports/lin-gap-irq-g3507/host/run3.sh <probe serial> 80mhz` prints `run N: rounds seen 3 of 3` three times, about 80 s per run. Open `logs/run-80mhz-1.txt`: the `WINDOW B-idle` line shows `irq=3047` or `irq=3048`.
3. Restore: `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`; it ends with `OK: restored and read back` (`logs/backup-restore.txt`).

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Match interrupts, idle line, issue's setup | 3,047 to 3,048 per 5 SysTick seconds (about 609.5 a second; 614 to 618 a second on host time) | UART internal loopback, no LIN wire or second node; 9 windows (3 runs of 3 rounds), 80 MHz CPU, 40 MHz UART clock | measured | `logs/run-80mhz-1.txt` to `run-80mhz-3.txt` |
| Same, one byte every 100 ms | 3,046 match + 50 receive per 5 SysTick seconds | same, loopback | measured | same |
| Counter off | 0 per 5 SysTick seconds | same, loopback | measured | same |
| Fix, idle | 1 per 5 SysTick seconds (the first match, then masked) | same, loopback | measured | same |
| Fix, one byte every 100 ms | 50 match + 50 receive per 5 SysTick seconds (20 a second) | same, loopback | measured | same |
| Flash | 5.9 kB text, 0.5 kB bss | linker, -Os | measured | `logs/size-80mhz.txt` |

The three runs agree window for window. Windows are 500 SysTick ticks of 10 ms at 80 MHz. The SysTick time was not compared with the host clock directly; the host timestamps in the logs put ten consecutive windows 49.25 to 49.57 s apart, so each window is 4.93 to 4.96 s on host time, about 1% shorter than 5 s. The true rate is then 614 to 618 a second, not 609.5. The cause is not known (suspected: the real clock runs about 1% above 80 MHz); the counts per window are unaffected. In window C of round 2 in every run the line shows `sent=51` with `rx=50`; the 51st byte was not explained.

## Limits

- Internal loopback holds RXD idle; a real idle line floating or driven by a transceiver was not tried. Suspected cause (silicon behavior, not probed): the counter wraps onto the compare value while no edge arrives. The rate matches 40 MHz / 65,536 within 0.2% on SysTick time and sits 0.6% to 1.2% above it on host time. The 40 MHz UART clock comes from `board/lin-80mhz.syscfg`; the log prints only `uartclk_note=ULPCLK`.
- The libxr driver itself (its Extend receive mode with DMA) was not built; the handler in this folder is a handler with two added lines that models its behavior. The fix shown is a sketch that counts interrupts, not a tested change to that driver; the 6,598 value is the issue's.
- The CPU share of the interrupts and the effect on power were not measured.
- One unit, one clock setup. The G3519 was not checked.

Next: repeat window B with a wire or a transceiver on PA11; this was not tried.

Checked 2026-12-14 on one LP-MSPM0G3507 from a Mac (macOS 26.5.1, pyserial 3.5, OpenOCD 0.12.0), TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0 (`logs/tool-versions.txt`). Issue: [xrobot-org/libxr issue 366](https://github.com/xrobot-org/libxr/issues/366), open when checked 2026-12-14. Expectation: `EXPECTATION.txt`. Rows: `RESULTS-ROWS.csv`.
