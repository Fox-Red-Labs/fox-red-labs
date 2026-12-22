# STANDBY0 timer-wake current on the LP-MSPM0L1306, read with the board's own EnergyTrace probe

**What you get.** A measured current for a timer wake from STANDBY0 (the chip's lowest-power mode that keeps a timer running) on the LP-MSPM0L1306: 0.188 mA at the 3.3 V supply with a 1 Hz wake. That figure is the board's own circuits plus a chip share under the probe's resolution. A 1 kB flash erase and write once a second adds about 28 µA. The ADC wake result missed the expectation and is not explained. Status: Works (3 runs per image; one miss named below).

Terms: [vocab](../../docs/vocab.md) (EnergyTrace, STANDBY0, DSLite, NONMAIN, Rosetta). Errors and fixes: [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md).

## Results

| Image | Wake | Captures | Mean current | Expected | Log |
|---|---|--:|--:|--:|---|
| TICK | 1 a second, empty handler | 2 used | 0.188 mA | 0.20 mA | `logs/summary-SLEEPCFG.txt` |
| ADC | 1,024 a second, one 12-bit conversion | 3 | 0.190 mA | 0.21 to 0.25 mA | `logs/summary-SLEEPCFG.txt` |
| FLASH | erase and write 1 kB, then sleep about a second | 3 | 0.216 mA (sd 0.28) | 0.21 to 0.30 mA | `logs/summary-SLEEPCFG.txt` |

The expectations were written before the first capture (`EXPECTATION.txt`). The probe powers the target at 3.3 V and samples 2,000 a second; each capture is 25 s with the first 5 s dropped (`host/summ.py`). One sample resolves about 0.1 mA, so only means over about 36 thousand samples are used, and a difference under about 10 µA is read as "under the probe's resolution".

- **ADC missed the expectation.** It was expected to add 20 to 50 µA over TICK and added 2 µA (0.190 against 0.188 mA). Cause: Unknown (suspected: each wake is shorter than the 20 µs expected, so the added charge is under the probe's resolution).
- **The floor read 0.188 mA, not the expected 0.198 mA.** Cause: Unknown.
- **FLASH** adds 27.6 µA over TICK. Samples peak at 3.3 mA, which shows the erase and write bursts, spaced 0.959 s apart (`logs/FLASH-SLEEPCFG-run1.csv`).
- **The first TICK capture** (0.509 mA) held the probe's power-up spike (39.9 mA peak) and is not used.

## Steps

Run from the repository root with your probe serial in `<probe serial>`, your board's `.ccxml` file in `<board ccxml>` and your CCStudio DSLite (TI's command-line flash tool) path in `DSLITE`.

1. Build an image: `mspm0l1306/bench/power/energy/build.sh TICK SLEEPCFG`. You see the FLASH and SRAM size lines from the linker map.
2. Flash, wait and capture three times: `DSLITE=<path to DSLite> ports/standby-energy-mspm0l1306/host/run.sh TICK <probe serial> <board ccxml>`. The flash log ends "Program verification successful", and the script waits 6 s for the image's own 3 s delay and software reset.
3. The capture runs `arch -x86_64 /usr/bin/python3 tools/energytrace/etcap.py --serial <probe serial> --seconds 25 --csv out.csv --json out.json`. CCStudio's XDS110 library is x86_64 only, so on an Apple Silicon Mac it works only under Rosetta (Apple's Intel translator). You see `current: mean 0.188 mA` for TICK. Name the serial: `--list` opens every probe on the bench.
4. Summarize: `python3 ports/standby-energy-mspm0l1306/host/summ.py out.csv TICK-run2`. You see `n=36337 mean=0.1881 mA` for a settled TICK capture.
5. For ADC or FLASH, repeat with `ADC` or `FLASH` in place of `TICK`.
6. For the counted FLASH image: `EXTRA=-DFLASH_ROUNDS=3 TAG=-COUNT mspm0l1306/bench/power/energy/build.sh FLASH SLEEPCFG`, then `DSLITE=<path> ports/standby-energy-mspm0l1306/host/count.sh <probe serial> <board ccxml> 0x8400 0x8404 1`. You see `0x00008400: 00000003 00000000` (3 good rounds, 0 bad).

## Flash rounds

The counted build writes its good and bad round counts to flash, then stays awake. A debugger attach resets the chip and clears RAM, so the counts are read from flash. A 3-round image read 3 good and 0 bad (`logs/count-read-2.txt`), and the sector holds the marker pattern, first word 0xB10C0000 and last word 0xB10C00FF. The 28 µA rests on 3 verified rounds plus that pattern. One attempt with a longer round count left no record: `logs/count-read-1.txt` reads erased flash. No longer count was verified.

## What kept the first images awake

Built on the generated configuration of TI's `timx_timer_mode_periodic_standby` example, TICK read 4.55 to 4.57 mA in three captures (`logs/summary-TICK.txt`), an awake chip. The example's configuration drives pins PA2 to PA28 as low outputs. The sleep images use a configuration that leaves them alone, with TIMG0 (a general-purpose timer) added in `main.c` and clocked from LFCLK (the 32.768 kHz low-frequency clock): `build.sh <mode> SLEEPCFG`. Making PA10 a plain pin (the example routes clock-out there) changed nothing (`logs/before-pa10-fix/`). Which single pin caused the 4.4 mA is not isolated. The backchannel UART pins are the suspect, since 3.3 V over about 750 ohms is 4.4 mA. Tag: Unknown (suspected: UART pins driven low). Pin isolation was not attempted.

## Backup and restore

The board was backed up before each flashing step and restored afterwards. Main flash read back equal (sha256 00669cb8b1c4ba57) and NONMAIN, the boot and security region, read back equal (8efad7ee61b9c48a, read only): `logs/restore.txt` and `logs/restore2.txt`.

## What this does not show

- The chip's own share of the 0.188 mA: the probe cannot split board floor from chip.
- A current for any wake rate or flash size other than the three images above.
- Why ADC added 2 µA and why the floor read 0.188 mA.
- A flash result over more than 3 rounds.

## Needs hands

Restore the board from the backup folder `mspm0l1306-<probe serial>-20261214-183123` (`logs/backup3.txt`). It holds the counted FLASH image, and no restore log follows that backup.

Next: build the two single-change variants of the example configuration (unused pins set back to reset state after init; the 3 s delay and software reset removed) to isolate the pin.

## FAQ

**etcap.py says "incompatible architecture".** CCStudio's XDS110 library is x86_64 only. Update `tools/energytrace/etcap.py`: since 2026-12-21 its default backend talks to the probe through libusb and needs no Rosetta 2. With an older copy, run it as `arch -x86_64 /usr/bin/python3 tools/energytrace/etcap.py ...`.

**A timer-wake image reads about 4.5 mA, not about 0.2 mA.** It was built on TI's example configuration, which drives PA2 to PA28 low. Build on the sleep configuration (`build.sh <mode> SLEEPCFG`).

**How do I read the flash round counts?** A debugger attach resets the chip and clears RAM, so read the counts from flash at 0x8400 with `host/count.sh`.
