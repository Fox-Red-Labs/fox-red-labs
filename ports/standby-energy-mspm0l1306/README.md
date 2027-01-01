# STANDBY0 timer-wake current on the LP-MSPM0L1306, read with the board's own EnergyTrace probe

**What you get.** A measured current for a timer wake from STANDBY0 (the chip's lowest-power mode that keeps a timer running) on the LP-MSPM0L1306: 0.174 mA at the 3.3 V supply with a 1 Hz wake, for the whole board. The chip's own share cannot be separated from the board's circuits. 1,024 ADC wakes a second add 1.7 µA, less than expected, and a 1 kB flash erase and write once a second adds about 26 µA. Status: Works (3 runs per image; one miss named below).

Terms: [vocab](../../docs/vocab.md) (EnergyTrace, STANDBY0, DSLite, NONMAIN, Rosetta). Errors and fixes: [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md).

## Results

| Image | Wake | Captures | Mean current | Added over TICK | First expectation (2026-12-14) | Log |
|---|---|--:|--:|--:|--:|---|
| TICK | 1 a second, empty handler | 3 | 0.174 mA | | | `logs/rerun-2026-12-31/summary-SLEEPCFG.txt` |
| ADC | 1,024 a second, one 12-bit conversion | 3 | 0.175 mA | 1.7 µA | 20 to 50 µA | same |
| FLASH | erase and write 1 kB, then sleep about a second | 3 | 0.199 mA | 25.5 µA | 10 to 100 µA | same |

Measured 2026-12-31 on macOS 26.5 with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, DSLite from CCStudio 21.0.1 and `tools/energytrace/etcap.py`. The first expectation was written before the first capture on 2026-12-14 (`EXPECTATION.txt`). A second one, written before these captures from that earlier run, was 1 to 4 µA for ADC and 22 to 30 µA for FLASH, and both held (`logs/rerun-2026-12-31/expectations.md`). The probe powers the target at 3.3 V and samples 2,000 a second; each capture is 25 s with the first 5 s dropped (`host/summ.py`). A sample with no tick from the probe counts as zero, so every capture holds all of its about 50,000 samples (`logs/rerun-2026-12-31/check.txt`). One sample resolves about 0.2 mA, so only means over about 40 thousand samples are used. The three captures of one image agreed within 0.3 µA (TICK and ADC) and 1.7 µA (FLASH).

- **ADC missed the first expectation.** It was expected to add 20 to 50 µA over TICK and added 1.7 µA (175.4 against 173.7 µA). Cause: Unknown (suspected: each wake is shorter than the 20 µs expected). The wake time was not measured.
- **FLASH** adds 25.5 µA over TICK. Samples peak at 3.3 mA, which shows the erase and write bursts, spaced 1.03 s apart (`logs/rerun-2026-12-31/FLASH-SLEEPCFG-run1.csv`).

## Steps

Run from the repository root with your probe serial in `<probe serial>`, your board's `.ccxml` file in `<board ccxml>` and your CCStudio DSLite (TI's command-line flash tool) path in `DSLITE`.

1. Build an image: `mspm0l1306/bench/power/energy/build.sh TICK SLEEPCFG`. You see the FLASH and SRAM size lines from the linker map.
2. Flash, wait and capture three times: `LOGDIR=out DSLITE=<path to DSLite> bash ports/standby-energy-mspm0l1306/host/run.sh TICK-SLEEPCFG <probe serial> <board ccxml>`. The flash log ends "Program verification successful", and the script waits 6 s for the image's own 3 s delay and software reset. `LOGDIR=out` puts the captures in `out/`; without it the script writes over the logs in this folder.
3. The capture runs `python3 tools/energytrace/etcap.py --serial <probe serial> --seconds 25 --csv out/TICK-SLEEPCFG-run<n>.csv --json out/TICK-SLEEPCFG-run<n>.json` for n = 1 to 3, which reads the probe over libusb (`brew install libusb` on a Mac). Its output, a `current: mean` line with a figure in mA, goes to `out/TICK-SLEEPCFG-run<n>.txt`; the mean to use is the one step 4 prints on screen, without the first 5 s. Name the serial on a bench with several probes.
4. The script summarizes each capture with `python3 ports/standby-energy-mspm0l1306/host/summ.py out/TICK-SLEEPCFG-run<n>.csv TICK-SLEEPCFG-run<n>`. You see about `n=40000 mean=0.1736 mA` for a TICK capture.
5. For ADC or FLASH, repeat steps 1 to 4 with `ADC` or `FLASH` in place of `TICK`.
6. For the counted FLASH image: `EXTRA=-DFLASH_ROUNDS=3 TAG=-COUNT mspm0l1306/bench/power/energy/build.sh FLASH SLEEPCFG`, then `DSLITE=<path> bash ports/standby-energy-mspm0l1306/host/count.sh <probe serial> <board ccxml> 0x8400 0x8404 1`. You see `0x00008400: 00000003 00000000` (3 good rounds, 0 bad). This step writes over `logs/count-flash-1.log` and `logs/count-read-1.txt` here; restore them with `git checkout` afterwards.

## Flash rounds

The counted build writes its good and bad round counts to flash, then stays awake. A debugger attach resets the chip and clears RAM, so the counts are read from flash. A 3-round image read 3 good and 0 bad (`logs/count-read-2.txt`), and the sector holds the marker pattern, first word 0xB10C0000 and last word 0xB10C00FF. The flash figure rests on 3 verified rounds plus that pattern. One attempt with a longer round count left no record: `logs/count-read-1.txt` reads erased flash. No longer count was verified.

## What kept the first images awake

Built on the generated configuration of TI's `timx_timer_mode_periodic_standby` example, TICK read 4.55 to 4.57 mA in three captures (`logs/summary-TICK.txt`), an awake chip. The example's configuration drives pins PA2 to PA28 as low outputs. The sleep images use a configuration that leaves them alone, with TIMG0 (a general-purpose timer) added in `main.c` and clocked from LFCLK (the 32.768 kHz low-frequency clock): `build.sh <mode> SLEEPCFG`. Making PA10 a plain pin (the example routes clock-out there) changed nothing (`logs/before-pa10-fix/`). Which single pin caused the 4.4 mA is not isolated. The backchannel UART pins are the suspect, since 3.3 V over about 750 ohms is 4.4 mA. Tag: Unknown (suspected: UART pins driven low). Pin isolation was not attempted.

## Backup and restore

The board was backed up before each flashing step and restored afterwards. Main flash read back equal (sha256 00669cb8b1c4ba57) and NONMAIN, the boot and security region, read back equal (8efad7ee61b9c48a, read only): `logs/restore.txt` and `logs/restore2.txt`. After the captures in `logs/rerun-2026-12-31/` the board was restored and read back equal again (`logs/rerun-2026-12-31/restore.txt`).

## What this does not show

- The chip's own share of the 0.174 mA: the probe cannot split board floor from chip.
- A check against a second meter. A 2.2 kΩ load read by the same probe on this board rose 11 % less than Ohm's law gives, cause not known (`../../docs/research/forum-queue/evidence/2026-12-31-mspm0-standby-causes/l1306-rerun/how.md`).
- A current for any wake rate or flash size other than the three images above.
- Why the ADC wakes add only 1.7 µA.
- A flash result over more than 3 rounds.
- Which pin of TI's example configuration holds the chip awake. Two single-change builds would show it: unused pins set back to reset state after init, and the 3 s delay and software reset removed.

## FAQ

**etcap.py says "incompatible architecture".** CCStudio's XDS110 library is x86_64 only. Use the default backend, which talks to the probe through libusb and needs no Rosetta 2.

**A timer-wake image reads about 4.5 mA, not about 0.17 mA.** It was built on TI's example configuration, which drives PA2 to PA28 low. Build on the sleep configuration (`build.sh <mode> SLEEPCFG`).

**How do I read the flash round counts?** A debugger attach resets the chip and clears RAM, so the counted image writes them to flash at 0x8400. Step 6 flashes that image, waits 40 s and reads them back with `host/count.sh`.
