# LP-MSPM0G3507 lock-in: what does it read from its own DAC, op amp and ADC with no wire?

A fixed-point lock-in (`lockin/lockin.c`, 44 of 44 host checks) reads the chip's 12-bit DAC through OPA1 and ADC1 with nothing connected to the board. With the op amp as a buffer at 1 kHz and a DAC swing of 1,000 codes, the ADC amplitude is 0.9979 of the swing (mean of 3 runs of 40 windows). At 0.5 kHz to 5 kHz with a swing of 1,500 codes, the run-mean phase stays within 0.0014 degree of the value the firmware gave the DAC, but the gain there is 0.982 to 0.984. This is a lock-in core and a self-test of the path. It is not an LCR meter yet, and nothing outside the chip was measured.

Terms: [docs/vocab.md](../../docs/vocab.md) and the [LP-MSPM0G3507 FAQ](../../mspm0g3507/FAQ.md). **Lock-in**: measures one frequency's size and phase by multiplying samples by a sine and a cosine of that frequency and summing. **In-phase and quadrature sums**: the two sums. **DAC**: digital-to-analog converter. **OPA**: the chip's op amp. **MATHACL**: the chip's math accelerator. **CORDIC**: a shift-and-add routine that turns I and Q into magnitude and angle. **Swing**: the DAC sine's peak height in codes around mid code 2,048, so swing 1,500 reaches code 3,548. **Gain**: ADC amplitude divided by swing. **N-mux**: the op amp's inverting-input select; RTOP is the top of its on-chip resistor ladder (unity gain) and RTAP a tap (2x to 32x). **SysConfig** and **DriverLib**: TI's peripheral configuration tool and driver library. **Event fabric**: the chip's routing of a timer event to the ADC without the CPU. **`frl`**: this notebook's flash tool, `tools/frl/frl.py`. 1 kB = 1,024 bytes; 1 count = one ADC step.

## Read these numbers as

- Stimulus and reference come from one chip, one phase accumulator and one clock. Clock error, reference error and any gain common to the DAC and the ADC cannot show. Gain is a DAC-to-ADC ratio, not accuracy against a meter.
- Phase is near zero because the firmware writes each DAC value one sample ahead (`board/main.c` lines 77 to 87), so the phase figures show how the example is built, not analog phase accuracy. How much analog delay that hides was not tested.
- Microvolt values assume a 3.300 V supply. The supply was not measured.
- No outside signal and no outside part was measured.
- The window must hold a whole number of reference cycles. With 10.25 cycles in 500 samples the amplitude reads 0.7 percent low and the phase is 0.8 degree off (`logs/host-test.txt`).

## What was measured

Three runs, a chip reset before each, 40 windows per point, the first 3 windows after a change thrown away. Frequency is k x 100 Hz (500 samples at 50 kHz). Tables per point are in `logs/summary.txt`; the full list is [RESULTS.md](RESULTS.md).

| What | Number | Frequency, swing, path | Level |
|---|---|---|---|
| Gain | 0.9979 (spread of the 3 run means 0.00017) | 1 kHz, swing 1,000, DAC to OPA1 buffer to ADC | measured |
| Gain | 0.9982 (spread 0.00005) | 10 kHz, swing 1,000, op amp path | measured |
| Gain | 0.982 to 0.984 | 0.5 kHz to 20 kHz, swing 1,500, op amp path (0.9834 at 5 kHz) | measured |
| Gain | 0.9978 at 1 kHz, 0.9981 at 5 kHz, 0.9983 at 20 kHz (spread 0.00011 at most) | swing 1,500, DAC straight to ADC | measured |
| Phase against expected (shift minus 90 degrees) | run means within 0.0014 degree; single windows reach 0.010 degree | 0.5 kHz to 5 kHz, swing 1,500, op amp path | measured |
| Phase at higher frequency | 0.27 to 0.28 degree below expected | 10 kHz and 20 kHz, swing 1,500, op amp path | measured |
| Phase against a known digital shift (0, 45, 90, 180, -90, -45 degrees) | run means within 0.0045 degree; single windows reach 0.011 degree | 1 kHz, swing 1,500, op amp path | measured |
| Phase spread window to window | 0.002 to 0.003 degree (1 sd over 40 windows) | 0.5 kHz to 5 kHz, swing 1,500, op amp path | measured |
| DC offset | 2,037 counts read for mid code 2,048: 11 counts low (9 mV at 3.300 V assumed) | DAC held at 2,048, either path | measured |
| Noise, stimulus off | raw 0.97 count rms; lock-in amplitude 0.066 count (53 uV at 3.300 V assumed) | 1 kHz reference, op amp path, 120 windows per run | measured |
| Noise, stimulus off | raw 2.37 count rms; lock-in 0.162 count (130 uV at 3.300 V assumed) | DAC straight to ADC | measured |
| OPA gain steps, consecutive ratios (nominal 2) | errors -0.38 to 0.00 percent (3-run means) | 2x to 32x, same DAC swing for both gains of a pair | measured |
| Sample interrupt (read ADC, accumulate, write DAC) | per-window means 330 to 399 cycles, without interrupt entry and exit; window-end sample 0.99k to 1.06k; budget 1.6k | 80 MHz, SysTick count | measured |
| Sine and cosine pair | 126 cycles from the table, 99 with MATHACL (10 iterations, Q31) | 2,000 pairs, loop overhead removed, 3 identical reads | measured |
| Size | 12.3 kB code, 188 B RAM data and a 1 kB stack | TI Arm Clang 5.1.1.LTS, -O2 | measured |
| Host test | 44 of 44, three runs | `logs/host-test-run1.txt` to `-run3.txt` | measured |

Library, board example, connections and the OPA gain-write finding: [RESULTS.md](RESULTS.md). Sources: `logs/summary.txt`, `logs/trig-timing.txt`, `logs/size.txt`, `logs/host-test.txt`.

## Ten-minute path

Step 3 replaces the program on the board. Back it up first, and restore it afterwards:

```
python3 tools/frl/frl.py backup --board mspm0g3507 --probe <probe serial>
python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>
```

1. Terminal: `sh ports/lockin-mspm0g3507/host/run_tests.sh`. You should see `PASS 44/44`.
2. Terminal: `bash ports/lockin-mspm0g3507/build.sh`. It builds with TI Arm Clang and SysConfig and prints `built .../out/lockin.out`.
3. Terminal: `python3 tools/preflight_image.py mspm0g3507 ports/lockin-mspm0g3507/out/lockin.out`, then `python3 tools/frl/frl.py flash --board mspm0g3507 --image ports/lockin-mspm0g3507/out/lockin.out --probe <probe serial>`. You should see `OK: programmed and read back`.
4. Terminal: `(mkdir -p ports/lockin-mspm0g3507/out/logs && cd ports/lockin-mspm0g3507/out && for r in 1 2 3; do /usr/bin/python3 ../host/measure.py <probe serial> $r; done)` (needs pyserial; about 40 s a run), then `/usr/bin/python3 ports/lockin-mspm0g3507/host/analyze.py ports/lockin-mspm0g3507/out/logs`. You should see tables like those in `logs/summary.txt`.
5. Terminal: open the probe's serial port at 115200 in any serial terminal and type `M 3`. You should see three lines like `W 0 255503 -89997 ...`: window number, amplitude in 1/256 count, phase in milli-degrees.

Library use is four calls: `lockin_start(&l, lockin_step_from_cycles(k, N), N, 0)`, `lockin_push(&l, sample)` in the sample interrupt (it returns 1 when the window is full), then `lockin_result(&l, &r)` outside the interrupt (the divisions are there). N samples must hold k whole reference cycles.

## Misses against the expectation

`EXPECTATION.txt` was written before the first run and is not edited. Where it was wrong (the interrupt, MATHACL, size and clipping misses are in [RESULTS.md](RESULTS.md)):

- **Gain at swing 1,500.** The op amp path read 0.982, below the expected 0.985 to 1.005. At swing 1,250 (peak code 3,298) it reads 0.9973 and at 1,500 (peak 3,548) 0.982, so the gain falls somewhere between. At 10 kHz and 20 kHz with swing 1,500 the phase also moves by about -0.27 degree; at 1,250 it does not. Cause not found. The direct DAC-to-ADC path does not do it, so the op amp is suspected; this was not tested further.
- **Direct-path noise.** Raw noise from the DAC straight to the ADC is 2.37 count rms, 2.4 times the 0.97 through the op amp. The expectation did not separate the two. Cause not found; no test was run to find it.
- **DC offset.** The 11-count offset is not separated into DAC and ADC parts. Suspected: the sum of both offsets; neither was measured alone.


## What this does not show

Anything in "Read these numbers as", plus: no resistor, capacitor or inductor was measured, so there is no LCR number and no impedance accuracy. Only ADC1 samples, so current and voltage cannot be read at once. Frequencies above 20 kHz, windows other than 500 samples, a sample rate other than 50 kHz, and temperature or supply drift were not run.

## If you see this

| What you see | Cause | Do this |
|---|---|---|
| The op amp path reads a rail value (4,091 counts) at gain 2x or more | The gain registers were changed while the OPA ran | Disable, `DL_OPA_init` with the full configuration, enable, wait 25 us (`set_gain` in `board/main.c`) |
| Gain reads 0.982 instead of 0.998 | Swing 1,500 on the op amp path (cause not found) | Use swing 1,250 or less |
| Amplitude reads low and phase is off by a fraction of a degree | The window holds a fractional number of reference cycles | Pick k whole cycles in N samples (`lockin_whole_cycles` checks it) |
| `FRL-E032 programming did not verify` on flash | OpenOCD's own check times out on this board | Run `frl verify-image`; see the board's `AGENTS.md` |
| `ModuleNotFoundError: No module named 'serial'` | The first `python3` has no pyserial | Use `/usr/bin/python3`, which has it |

## Next step

An outside-signal test needs a reference resistor (for example 1 kohm, 0.1 percent) and jumpers, with OPA1 as an inverting amplifier in the shape of the SDK's `opa_inverting_pga_with_dac` example: DAC out is J3 pin 30 (PA15), OPA1 inverting input 1 is J3 pin 28 (PA17), OPA1 output is J3 pin 29 (PA16, jumper J15 1:2). The part under test sits between J3 pin 30 and J3 pin 28, and the reference resistor between J3 pin 29 and J3 pin 28. The firmware mode for it is not written. The example README lists these pins (`logs/tool-versions.txt`).

## Where these facts come from

Checked 2026-12-14 on an Intel Mac, macOS 26.5.1, with TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, MSPM0 SDK 2.11.00.07 and pyserial 3.5 (`logs/tool-versions.txt`), on one LP-MSPM0G3507. Data sheet SLASEX6C, sections 7.12, 7.17, 7.19, 8.17 and 8.30. The board was backed up first and restored afterwards; main flash read back with the same sha256 before and after (`logs/backup-restore.txt`). The OPA and DAC SysConfig properties are written from TI's `opa_inverting_pga_with_dac` and `opa_non_inverting_pga` examples, the timer-to-ADC link from `adc12_triggered_by_timer_event`, and the clock lines from `ports/canopennode-g3507/board/canopen-80mhz.syscfg`. Files written for this port are BSD-3-Clause.
