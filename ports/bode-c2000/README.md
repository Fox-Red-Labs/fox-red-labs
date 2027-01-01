# Bode plot of a simulated 20 kHz control loop on the LAUNCHXL-F2800137, with a live data stream, from a Mac

The plant here is a model computed on the chip, not a real power stage, so this shows a measurement method on a loop with no ADC, PWM or noise. The near-zero error (0.0001 dB) is the chip's arithmetic compared with the same arithmetic computed on the Mac, digital against digital: it shows the sine injection, correlation and plot are correct, not how a real converter would measure.

![Bode plot measured from the simulated loop, first sweep](logs/sweep-run1.png)

## What you get

- **A frequency-response method that runs on the chip and plots on a Mac.** A Python script injects a small sine into the 20 kHz loop at 34 frequencies from 10 Hz to 5 kHz and draws gain and phase for the plant and the open loop in 7 s. No Windows program is needed. TI's SFRA (Software Frequency Response Analyzer) library is not in the installed C2000Ware (`logs/sfra-search.txt`), so this is our own code for the standard method: correlate the loop signals with cos and sin of the injection phase over whole periods, then divide.
- **Margins read from the measurement.** Crossover 752.6 Hz, phase margin 64.11 degrees, gain margin 9.52 dB; the exact values are 752.6 Hz, 64.14 degrees, 9.57 dB.
- **A live stream that does not halt the CPU.** Two signals go out as 8-byte frames at 1,428.6 frames a second (99.2 percent of the 115200 baud line), 0 of 428,605 frames lost in 5 minutes, using 2.79 percent of the CPU.

Terms: a **Bode plot** is gain and phase of a transfer function against frequency. **Open loop** is compensator times plant, the loop cut at the plant input. **Crossover** is where the open-loop gain falls through 0 dB. **Phase margin** is 180 degrees plus the open-loop phase there. **Gain margin** is how many dB the gain is below 0 dB where the phase passes -180 degrees. **Decimation** is one stream frame every N control interrupts. **SCI-A** is the chip's serial port, wired to the probe's USB serial port. **ePWM** is its PWM output block and **ADC** its analog converter. More: [vocab](../../docs/vocab.md), [board FAQ](../../c2000-launchpad/FAQ.md).

## The proof numbers

Every measured number, with its log, is in MEASUREMENTS.md.

| Check | Result |
|---|---|
| Sweep against the exact curve (same arithmetic, simulated plant) | Worst error 0.0001 dB and under 0.0005 deg against a written bound of 0.1 dB and 1 deg (`EXPECTATION.txt`), the same in three sweeps (`logs/sweep-run1-summary.txt`) |
| Stream, 1 frame per 14 interrupts | 0 lost in 60 s, 60 s and 300 s (`logs/stream-dec14-run3-300s-summary.txt`) |
| Stream, 1 frame per 13 interrupts | 2,075 of 46,026 frames lost: the line is full (`logs/stream-dec13-summary.txt`) |
| Interrupt cost | 127.0 counts a sample (2.12 percent of the CPU) quiet, 167.3 (2.79 percent) streaming (`logs/cpu-run1-summary.txt`) |

The error is far below the bound because the loop is deterministic and the exact curve uses the same coefficients (`host/model.py` generates `board/loop_coeffs.h`). The comparison therefore checks the injection, correlation and plot, not the plant model. Two things stay independent of that shared model. A 2 percent change of the inductor value in the exact curve gives 0.318 dB and 2.32 deg of error, so the check can fail. The streamed samples skip the on-chip correlation and give the plant gain at 200 Hz within 0.004 dB of the exact value (`logs/stream-dec14-run1-summary.txt`).

## The loop on the chip

One 20 kHz timer interrupt (`board/main.c`) runs a PI compensator into a second-order buck stage (12 V in, 22 uH, 100 uF, 1 ohm), stepped by its exact discretisation. The injected sine has amplitude 0.02 of duty at m x 10 Hz, so each window of 2k samples holds exactly m periods and the correlation has no leakage. Six float sums go to the host over SCI-A.

## Run it

You need CCStudio 21.0.1 (its scripting runner), cl2000 25.11.1.LTS, a C2000Ware 26.02.00.00 core folder and one LAUNCHXL-F2800137. Run every command from `ports/bode-c2000`. If the tools are not in the default install folder, set `FRL_C2000WARE` and `FRL_C2000_CGT`. Python versions are in `logs/versions.txt`.

1. Python packages: `python3 -m venv venv && venv/bin/pip install pyserial numpy matplotlib`, then `PY=$PWD/venv/bin/python`.
2. Back up the flash: `python3 ../../tools/frl/frl.py backup --board f2800137 --probe <probe serial>`. You should see `read twice, identical` and `OK: backed up`. Keep the folder named after `Backup:`.
3. Build: `bash build.sh`. You should see `ram_used_words=5021`. The build rewrites the saved `logs/size.txt`.
4. Load into RAM and start: `PROBE=<probe serial> bash load.sh`. You should see `firmware running`. Nothing is written to flash, so a reset brings back the old image.
5. Sweep: `(cd host && $PY sweep.py /dev/cu.usbmodem<probe serial>1 ../logs/mysweep)`. After about 7 s you should see `RESULT: PASS (points ok, margins ok)` and `logs/mysweep.png`, `.csv` and `-summary.txt`.
6. Stream: `(cd host && $PY stream.py /dev/cu.usbmodem<probe serial>1 stream ../logs/mystream --dec 14 --seconds 60)`. You should see `lost 0` and `RESULT: PASS`. Add `--fit` (300 s or more) for the clock fit. `--dec 13` shows loss past the line's capacity.
7. Interrupt cost: `(cd host && $PY stream.py /dev/cu.usbmodem<probe serial>1 cpu ../logs/mycpu --seconds 5)`.
8. Check the flash is untouched: `mkdir -p out/runs && PROBE=<probe serial> bash readback.sh $PWD/out/runs/after.bin reset`, then `cmp out/runs/after.bin "<backup folder>/main-flash.bin"` prints nothing when they match. The reset also starts the flash image again.

## Traps on this chip

- **16-bit `char`.** The serial port moves 8-bit values in 16-bit words, so every frame byte is a `uint16_t` masked with `0xFF`. A `float` is two words, low word first (`<f` on the host).
- **RAM-only image.** The link file `board/ram_lnk.cmd` needs a `.TI.ramfunc` section (`.TI.ramfunc : > RAMLS01`) because driverlib uses it, even with nothing in flash.
- **Serial line.** SCI-A on GPIO28 (RX) and GPIO29 (TX) is the probe's backchannel. The runs used 115200 baud; higher rates were not tried. The stream's ceiling is that line, not the CPU.

## If you see this

| What you see | Cause | Do this |
|---|---|---|
| `lost` is not 0 in a stream run | The decimation is below 14, which is more than the 115200 baud line carries | Use `--dec 14` or higher |

## What this does not show

- A real power stage: no ADC, PWM, noise or quantisation, so injection amplitude and averaging time on hardware are untested.
- A comparison with TI's SFRA output.
- Code in flash, an ePWM or ADC trigger, frequencies above 5 kHz, other window lengths, an unstable loop, baud rates above 115200, stack use, Linux, Windows, or a second board. Only macOS was run.
- Why one interrupt in each 5 s "injecting" run took 326 counts (the average is 155.0). Its cause was not examined (`logs/cpu-run1-summary.txt`).

Next step: replace the simulated plant with a real ADC and PWM stage and rerun the sweep.
