# Reading two live power rails on the AM62L evaluation module

> **Not in this repository:** `docs/research/platform-2026-12-22/live/workbench.py`. The steps on this page that use it will not run from a clone.

On 22 December 2026 the portable INA228 kit read the existing VDD_CORE and DVDD3V3 monitors without resetting them. **Use a sleeping wait in the measurement tool.** Core-rail power was higher in every paired trial when the same polling thread spun between measurements.

| Rail and sampling loop | Run 1, mW | Run 2, mW | Run 3, mW | Median of run means, mW |
|---|---:|---:|---:|---:|
| VDD_CORE · wait asleep | 295.564 | 305.278 | 298.284 | 298.284 |
| VDD_CORE · spin | 316.078 | 311.833 | 314.729 | 314.729 |
| DVDD3V3 · wait asleep | 3.239 | 3.241 | 3.245 | 3.241 |
| DVDD3V3 · spin | 3.299 | 3.294 | 3.329 | 3.299 |

The two states describe **one Linux process**, not system sleep or full processor utilization. One physical board, performance governor, three consecutive pairs in fixed order. All 60 samples per phase and rail count, including the first reading taken before that wait loop starts. After the [initial reads](initial.csv) and before running the pairs, the prediction was higher VDD_CORE power during spin in all three pairs. There was no prediction for DVDD3V3. Core differences ranged from 6.56 to 20.51 mW. The small difference on DVDD3V3 needs a noise and load study. Neither result isolates the CPU from other running software. Repeat with counterbalanced order and an independent instrument to estimate the observer effect more precisely.

## Does the composed circuit meet the fitted rail requirement?

First Spin `tools/compose` at `85ee8ab101` produced a usable header and an overly optimistic electrical verdict for `tmds62levm-vdd-core`. These are separate checks. The fitted value comes from the board stack. A part example, a reference schematic or an evaluation board cannot supply the resistance for another assembly.

Run from a full-history notebook with `FS` pointing to a **trusted** First Spin checkout. This compiles and runs local C with that checkout's generated header. It needs no SDK or attached hardware.

```sh
python3 am62l-evm/tools/ina228/check_compose.py "$FS"
```

For that revision expect **exit 1** with 360 replayed core samples. Exit 0 requires the burden, input range, accepted driver codes and current register step checks, replay and coverage of the saved sample magnitudes across shunt tolerance. Exit 2 indicates incomplete or conflicting inputs or a failed replay. Use `--case DIR` for another trusted copy of the same case, with `requirement.json` and `out/7-config.h` beneath it.

- The checker verifies the reviewed First Spin binding `09bf25f4` and matches the rail voltage, address, shunt and tolerance. It verifies the historical bound capture separately and runs the actual generated macros through the notebook INA228 observer with the G5187 transport and host controller stub. It checks the captured register settings and the decoded voltage, current and power. The 360 VDD_CORE observations are from the existing Linux capture. No G5187 board read the rail.
- [TI's board guide, Table 2-30](https://www.ti.com/lit/ug/sprujg8b/sprujg8b.pdf#page=46) lists 20 mΩ ±1% at 0x40. At the requested 1 A this permits 19.8–20.2 mV across the shunt alone. The example's 20 mV maximum is met nominally. It cannot be guaranteed across that interval. The 20.2 mV control tests inclusive comparison and leaves no margin for temperature or wiring.
- At 8.15 A the hypothetical drop reaches 164.63 mV at the upper resistance limit. This exceeds the [INA228 wide input range](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=30) even when a separate 170 mV burden limit permits it. This is an arithmetic boundary test only. No such load was applied or proposed.

| Scratch case against 85ee8ab101 | Composer | Notebook check |
| --- | --- | --- |
| Saved 1 A, 20 mV | Composed | Burden fails at upper tolerance |
| 10 mV limit | Stopped | No header to replay |
| 20.2 mV limit | Composed | Both checked limits pass |
| Substitute 16.2 mΩ in fitted input | Composed | Conflicts with board |
| Omit tolerance | Composed | Incomplete input |
| 8.15 A, 170 mV | Composed | Input range exceeded |

Only the first row is the original requirement. For the others, change one field or the stated pair in scratch, retain the original binding and regenerate with `python3 chain/tools/compose.py DIR/requirement.json --out DIR/out`. The composer only sees the supplied requirement. A claim about a particular assembly also requires its binding. These checks cannot establish reference accuracy, component rating, layout, thermal suitability or software installation on the target.

## Can the proposed range cover the saved load?

Run the command above against each trusted checkout. The input is one bound capture with 360 core samples. The earlier unbound capture has another 360 core samples and stays separate. All three headers reproduced the bound words on the host. The example requirements changed between revisions.

| First Spin | Allowance | Upper drop at 20.2 mΩ | Samples above allowance at 20.2 / 20 / 19.8 mΩ | Exit |
| --- | ---: | ---: | ---: | ---: |
| 85ee8ab101 | 1 A | 20.20 mV | 0 / 0 / 0 | 1 |
| fb5b632735 | 0.5 A | 10.10 mV | 2 / 4 / 5 | 1 |
| 7693fb71c2 | 0.75 A | 15.15 mV | 0 / 0 / 0 | 0 |

A larger shunt increases the design drop at a specified current. A smaller shunt increases the current inferred from a given voltage. Check both endpoints. The largest absolute signed code gives 10.7075 mV at the captured range, or 0.535375 A nominal (run 1, spin, sample 29). At nominal resistance the other samples above 0.5 A are run 1 spin 10 and 16, and run 3 sleep 4.

For this replay alone the allowance must reach 10.7075 mV / 19.8 mΩ (about 0.541 A) to cover all saved samples, while 20 mV / 20.2 mΩ (about 0.990 A) is the burden ceiling. The comparison uses exact decimal products. The revised 0.75 A example lies inside that interval. It cannot satisfy a continuing 1 A requirement. Retain the original failed case when exploring alternatives. This sensitivity calculation excludes unsampled peaks, instrument errors, temperature, component ratings and safety margins. The example was chosen after seeing the capture.

### Recheck the selected range and the driver limits

At local First Spin `15e45d49ed`, the fitted example is 0.75 A and 15.15 mV at the upper shunt limit. It passes the same 360-sample replay as `7693fb71c2`. The earlier `059440488c` example was 0.5 A and missed four samples at nominal resistance. Keep the 1 A failure visible when selecting another allowance.

For new designs run `python3 am62l-evm/tools/ina228/check_compose.py "$FS" --design-ranges` on a trusted checkout. This runs the actual block designer twice. The JSON records both commands and output digests. Exit 0 means both selected shunts and ranges satisfy the independent code, burden and register step checks only. No stack, load or accuracy evidence is implied.

| 12 V, 1% tolerance, 1 mA step requested | Drop at high R | First Spin 7d581967b0 | First Spin 15e45d49ed |
| --- | ---: | --- | --- |
| 4.09 A, 42 mV cap, 10 mΩ selected | 41.309 mV | Reported met, but exceeded the 40.96 mV range | Selected the wider range, passes |
| 5 A, 60 mV cap, 11 mΩ selected | 55.55 mV | Wide range, passes | Wide range, passes |

The 5 A input here supplies a tolerance directly to the designer. The separate saved 12 mΩ example gives 60 mV nominal and warns that tolerance is unspecified. The fitted stack and new design have different inputs. Do not substitute one shunt for another.

**Observer limit.** The fitted replay also injects both signed endpoint words and both adjacent words into the compiled observer after checking all saved samples. The observer rejects codes +524287 and −524288. The checker uses the center of the last accepted positive code, +524286, as a conservative design boundary. In range 0 that is 163.839375 mV. Test the fitted input at 8.11088 A with a 170 mV cap. At +1% the computed drop of 163.839776 mV fits the theoretical 163.84 mV span but exceeds this boundary. At 8.11086 A the checked drop is inside it. These are arithmetic tests only. Neither the ideal code conversion nor the ADC and shunt errors on a unit were measured. Temperature, wiring and actual noise are outside the check.

**Remaining joins.** Use a fresh output folder. At `15e45d49ed`, after successful generation, an invalid tolerance returns 2 but leaves the previous `7-config.h` in the same folder. Reject the run regardless of file presence. Earlier `7d581967b0` incorrectly accepted −0.01 tolerance on the 1 A input. The current notebook independently requires the exact reviewed address, voltage, shunt and tolerance for the fitted board. The standalone composer still needs that board context to reject incorrect substitutions.

## Comparing the paired trials

Use the captures in the private notebook. The reader revision predates its data in both cases.

| Acquisition order | Reader | First commit with data | Raw data |
| --- | --- | --- | --- |
| Sleep then spin | d81b1affa | b30d8f357 | [readings.csv](readings.csv) |
| Spin then sleep | 2a5e42447 | 151bac29a | [bound/readings.csv](bound/readings.csv) |

Each file contains 720 rows. Group by file, run (1–3), phase and address. There are 60 samples per group, numbered 0–59. The two hex words contain a signed 20-bit code in bits 23–4. At these settings multiply the shunt code by 312.5 nV and the bus code by 195.3125 µV. Both settings were read on these two rails only. Divide by the nominal shunt for current, then average the products of current and voltage. The monotonic nanosecond bounds span the register sequence. They are not ADC conversion timestamps.

### How large is the effect compared with run variation?

For each VDD_CORE pair subtract the sleeping mean from the spinning mean, regardless of order. All figures are mW. Sample standard deviations use three runs per order. The 60 readings in a phase describe one window.

| Order | Differences for runs 1, 2, 3 | Mean difference | SD of differences | SD of sleep means | SD of spin means |
| --- | --- | ---: | ---: | ---: | ---: |
| Sleep first | 20.514, 6.555, 16.445 | 14.505 | 7.179 | 5.011 | 2.169 |
| Spin first | 28.868, 12.960, 16.474 | 19.434 | 8.357 | 6.352 | 2.516 |

The smallest spin mean across both orders (311.833) exceeded the largest sleep mean (305.278) by 6.555. The direction repeated across six pairs. Magnitude varied enough that a fixed correction would be misleading. The first sample precedes each phase's first wait. Dropping that sample as a sensitivity check leaves all six differences positive (6.481 to 28.533). The primary analysis keeps every sample. These were two successive sessions on one board with order fixed within each session. No randomized comparison or independent board replication.

### Limits on the block comparison

- The voltage samples span 0.747656–0.753516 V on VDD_CORE and 3.284961–3.291406 V on DVDD3V3. [Table 2-29](https://www.ti.com/lit/ug/sprujg8b/sprujg8b.pdf#page=45) gives nominal voltages. A compliance test needs applicable limits at the sense point, measurement uncertainty and coverage of relevant transients.
- Current variation within one window includes changing loads, sampling and instrument noise. [TI Table 8-2](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=32) gives typical noise-free resolution based on peak-to-peak noise. A live rail's sample standard deviation cannot test that figure directly. Keep `current_pp_by_run_mA` descriptive.
- Historical DVDD3V3 Linux idle was 78.9 mW over 30 seconds with the display services and Ethernet link recorded. The two recent sleep-phase medians were 3.241 and 3.255 mW. Those sessions report kernel 6.18.38-ti-kvm and lack equivalent service and link records. The cause of the difference is unknown. For scale, [a 1 µV offset allowance](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=5) on 100 mΩ gives 10 µA, about 1% of the observed 0.986–0.989 mA sleep means. This is an illustrative offset contribution, not a measured error.

## Why the two DVDD3V3 results must stay separate

**The historical reader reproduces the newer data.** The 78.9 mW idle row and `pwr.py` first appeared together at 40f8b30b3. No October register stream was found in the notebook. The October total of 560.9 mW is internally consistent with the five listed rails summing to 560.9 mW at displayed precision. That arithmetic cannot validate the individual readings.

Run `python3 am62l-evm/tools/ina228/compare_reader.py` from a checkout with that commit available. It verifies the sampler source digest and executes its original loop with in-memory substitutes for the clock and bus. The two captured addresses receive their December words. The other six are padded with zero solely to run the loop, and neither they nor the sum are scored. The JSON `power_comparisons` object gives 1,440 matched out of 1,440 saved powers, with an absolute tolerance of 0.501 nW. Each capture reports 720/720. Only comparisons that passed before display rounding count. An incomplete replay, duplicate capture or mismatching power stops the report. All 24 window means agree before display rounding. Both readers associate 0x4C with 100 mΩ, use the same range scaling and interpret the high 20 bits consistently for these inputs.

**Can the choice of December samples explain 78.9 mW?** No. All 720 DVDD3V3 samples fall between 2.8560 and 4.4503 mW. Even the highest sample is under 6% of the October mean. Any nonnegative weighted average of those samples stays inside that interval. This rules out reweighting the captured samples alone. It leaves unobserved activity, different board states and different acquisitions open.

**What remains unknown.** October used separate pointer writes and reads, a single CONFIG read per monitor, eight monitors and 30-second windows. December used repeated-start I2C_RDWR, checked settings at every sample, read two monitors and used roughly three-second windows. Replay cannot test physical transfers, prove which image actually ran in October or recover that run's settings. The two series belong to their original conditions only. Neither supplies a general idle baseline or calibration reference.

**Discriminating experiment.** The October row records a USB root filesystem. The December logs attest kernel 6.18.38-ti-kvm but omit root storage and USB power state. [TI Table 2-29](https://www.ti.com/lit/ug/sprujg8b/sprujg8b.pdf#page=46) and [PROC181E1-1 sheet 19](https://www.ti.com/lit/zip/sprcal9) put VDDA_3P3_USB and VDDSHV0/1 on this rail. This makes USB activity a testable candidate. The rail also supplies other I/O. A future comparison should first interleave the two transaction styles on the same boot with the same addresses, schedule, workload and display/network state, retaining raw words and statuses. Only after agreement compare matched USB states while holding the other factors fixed. No boot or USB change was made.

New runs append a small `rail_context` line to session.txt after successful acquisition. It reports the root block device's USB or MMC ancestry when visible, plus aggregate USB runtime states. Missing data stay unknown. This snapshot does not identify boot firmware media, distinguish SD from eMMC or measure activity during the window. Collect display, link and workload conditions separately. No context has been backfilled into older sessions.

### Timing the two transaction styles

The December `start_ns` and `end_ns` bracket one **seven-register rail observation**. Individual register times cannot be recovered. The October sampler replay exercises arithmetic only. A new, opt-in comparison uses the same current driver, register order and addresses for both styles. It does not reconstruct the historical workload.

For a separately authorized session, use `bash am62l-evm/tools/ina228/run.sh --styles NEW_FOLDER REVIEWED_STACK` with the reviewed stack and plan/contract pair below. The existing board identification, binding, exclusivity and address checks still apply. Exclusive bus use matters because another client could move the pointer between the split calls. Only a single register pointer byte may be sent. No configuration or accumulator access. Keep `--once` and `--paired` for the original combined-read CSV format.

- One boot, fixed load and equal sleeping waits. Target 120 slots on a 50 ms absolute schedule with the order ABBA BAAB repeated 15 times. A uses combined I2C_RDWR and B separates pointer write and read. Each style occurs 60 times. Each slot reads 0x40 then 0x4C. No catch-up after an overrun.
- Buffer 1,680 register events in memory and write `transactions.csv` after the loop. All times are CLOCK_MONOTONIC in ns. `target_ns` is the slot deadline for waking. `start_ns` precedes the register request after address selection. `split_read_ns` precedes the separate read. Leave it empty for I2C_RDWR because the host cannot timestamp the receive leg inside that ioctl. `end_ns` follows the call. None is an ADC conversion timestamp.
- Status 0 means a completed request. Codes 1, 2 and 3 indicate an incomplete pointer write, separate read or combined operation. A failed request has no word. Any failed run, including a missed slot, is diagnostic only. No completion digest is written by the runner for it.
- After success run `python3 am62l-evm/tools/ina228/style_timing.py NEW_FOLDER/transactions.csv`. Check request offsets from scheduled time for VSHUNT and VBUS by rail and style. Review raw settings and device words for changes separately. If timing differs systematically, vary the slot phase independently of style and repeat. Timing overlap alone cannot establish matched load or equivalent conversion phase. Keep USB state as a separate experiment.

Linux host regression from the notebook root, with fake time and bus calls. Use a new temporary directory. The included header identifies the fixture for compilation only.

```sh
d=am62l-evm/tools/ina228
p=portability/parts
tmp=$(mktemp -d)
gcc -O2 -Wall -Wextra -Werror -std=c99 -DBOUND -I"$d/bound" -I"$p/ina228" -I"$p/port" \
    "$d/test_styles.c" "$p/ina228/ina228.c" -lm -o "$tmp/test"
"$tmp/test" > "$tmp/synthetic.csv"
(cd "$tmp" && sha256sum synthetic.csv > synthetic.sha256)
python3 "$d/style_timing.py" "$tmp/synthetic.csv"
for fault in SHORT_IOCTL SHORT_POINTER SHORT_READ LATE; do
    rc=0
    env "$fault"=1 "$tmp/test" > /dev/null || rc=$?
    test "$rc" = 1 || exit 1
done
```

In the host test, deliberately assigning 300 µs to a combined request and 400 µs to a split request delays the start of DVDD3V3 VSHUNT by 1.2 ms despite identical slot spacing. This is a constructed timing counterexample. It supplies no board evidence.

### Does the sign survive shorter comparisons?

The primary comparison uses six paired windows per rail. Each side has 60 readings. As a post hoc sensitivity check, `compare_reader.py` also compares samples 0–29 and 30–59 separately, then even and odd indices separately. Compare like indices within each run. Each table cell counts positive spin-minus-sleep differences and gives the range in mW.

| Rail | Full windows | First and second halves | Even and odd samples |
| --- | --- | --- | --- |
| VDD_CORE | 6/6, +6.555 to +28.868 | 12/12, +4.622 to +33.059 | 12/12, +1.994 to +33.526 |
| DVDD3V3 | 6/6, +0.0410 to +0.0843 | 8/12, −0.0336 to +0.1783 | 9/12, −0.0948 to +0.1949 |

The core difference retained its sign in both checks. The smaller DVDD3V3 difference is sensitive to which samples are included. These partitions reuse the same data and halve the sample count. They add no independent trials and cannot establish aliasing, a causal explanation or a fixed power penalty. Keep the full-window estimates as the primary observations. The JSON fields `sample_min_mW`, `sample_max_mW` and `paired_sensitivity` expose the checks for both sessions.

### Sampling uncertainty and averaging

- The sample SDs of the three core differences per order were 7.179 and 8.357 mW. Dividing by √3 gives descriptive standard errors of 4.145 and 4.825 mW **if the pairs are independent**. They are consecutive pairs, with one order per session. These are not uncertainty bounds for an individual pair or evidence that the observation process is unbiased.
- Core mean intervals between rail observation starts ranged from 50.419 to 50.664 ms for sleeping waits and were about 50.002 ms for busy waits. Across the twelve windows, correlations of adjacent power samples ranged from −0.264 to +0.182. This does not establish independence or rule out periodic aliasing. Counterbalance waits within a session and vary the sampling phase independently of the wait mode before assigning a causal magnitude.
- [TI’s conversion sequence](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=14) and [ADC_CONFIG fields](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=23) imply 3 × 1.052 ms per cycle at 0xFB68. Averaging 16 cycles would produce one update every 50.496 ms nominally, with 16.832 ms of interleaved shunt conversions. A 50 ms poll could reuse a result. Multiplying averaged current and voltage also omits their covariance. A future test needs distinct update windows, matched load, an independent energy reference and explicit handling of skipped or repeated updates. This is a calculation only.

## Could counters replace sparse polling?

**Use a paired comparison first.** The INA228 can accumulate with the observed settings. Its reads consume diagnostic state. The December files contain no counter words. No historical energy estimate can be promoted to a counter measurement.

[SLYS021A §7.3.2](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=13) updates charge after a shunt conversion and energy after a bus conversion, using the preceding current estimate and latest bus voltage. Accumulation includes every conversion cycle regardless of the averaging setting. This preserves products of sequential observations, with different apertures for current and voltage. Simultaneous power, unsampled spikes and absence of aliasing remain unverified. At [0xFB68](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=23) the nominal cycle is 3.156 ms, including 1.052 ms of shunt conversion. [Triggered mode](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=14) cannot supply elapsed time for this calculation.

With CONFIG 0 and SHUNT_CAL 4096, [equations 2–6](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=31) give CURRENT_LSB × R = 312.5 nV. This matches the VSHUNT scale after removing the four reserved bits. Equal codes are a same-conversion prediction. Neither CURRENT nor simultaneous readout was captured. [Equation 7](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=32) gives one CURRENT_LSB in coulombs per signed CHARGE count. ENERGY is unsigned, with 51.2 × CURRENT_LSB joules per count. Use elapsed seconds for each counter independently. Do not sum current codes as coulombs or interpret unsigned energy as net signed flow.

| Nominal shunt | CHARGE step | ENERGY step | Illustrative constant load | Days from zero to positive CHARGE boundary | Days from zero to ENERGY boundary |
| --- | ---: | ---: | ---: | ---: | ---: |
| VDD_CORE 20 mΩ | 15.625 µC | 800 µJ | 0.4 A, 0.3 W | 248.55 | 33,935.54 |
| DVDD3V3 100 mΩ | 3.125 µC | 160 µJ | 0.986 mA, 3.24 mW | 20,166.44 | 628,436.00 |

These are illustrative rates, with 2^39 and 2^40 counts respectively. The initial value on a running board is unknown. The data sheet describes restart at zero on overflow. Do not infer signed rollover behavior from a 40-bit mask. Keep the first trial forward-only and reject a suspect window. Check the starting headroom against a conservative maximum increment for the entire elapsed interval including read skew. Reject any ambiguity about reset, configuration, saturation, wrap, direction or time continuity. [Full-scale error ratings](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=5) do not establish low-load precision.

### What reads change

[Table 7-16](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=27) says that each counter read clears its own overflow bit. Reading DIAG_ALRT clears conversion-ready and can acknowledge latched alerts. Reading the counters leaves the accumulated totals running. No RSTACC is required for a clean difference. A diagnostic read before the counters cannot exclude overflow between transactions. The driver retains prior events and its wrap flags are not interval-local. Record the actual raw flags, their provenance and all transaction times.

The existing Linux `read.c` admits only listed two- and three-byte reads. Its normal observer avoids clearing flags. The kit already has `ina228_read_accum`, which reads diagnostics then two five-byte words. Its scaling uses an initialized board configuration, and `ina228_init` resets and writes the device. Do not call that initializer on the live shared monitors. The host test now fails the last transfer deliberately. The driver returns no new pair, while the model has already cleared CNVRF and ENERGYOF. CHARGEOF survives. Preserve partial logs and invalidate the whole interval. The host model supplies counter words and cannot validate elapsed-time integration.

### A falsifiable comparison

Run `python3 am62l-evm/tools/ina228/accumulator_plan.py` offline. The script checks both saved capture hashes, verifies settings, replays snapshot deltas and sizes hypothetical windows. At three seconds the core ENERGY step is 0.267 mW in mean power, small against the six observed 6.555–28.868 mW snapshot differences. For DVDD3V3 the step is 0.0533 mW, comparable to the 0.0410–0.0843 mW differences. At 90 seconds two counts across two DVDD3V3 windows correspond to 0.00356 mW, below one tenth of the smallest historical contrast. This is a planning target assuming fractional carry and stable load. Internal precision, oscillator error, read timing, thermal drift and run variation still need checks.

1. Before touching hardware, establish exclusive use of the consumed events. Plan a separate opt-in reader that verifies the adapter node, binding, rail, settings and identity without initialization or configuration writes. If any other consumer needs the flags, keep the existing observer. Preserve the original binary and plan.
2. First collect a stationary pilot with per-transfer monotonic start and end times, raw status before counters, raw 40-bit words and bracketing configuration checks. Compare nested windows and check that low-load ENERGY progresses across many cycles. A repeated counter value for one cycle may reflect quantization. Keep the workload stable across endpoint reads. Compute each elapsed-time interval from the two read brackets and report endpoint uncertainty.
3. Compare both estimators **in the same window** using unchanged snapshot polling during the overlap. Vary polling phase, counterbalance sleep and spin, and report per-window differences and scatter over independent repeats. Separately compare counter-only windows to estimate the effect of polling itself. Never fill missing windows or treat 60 samples as independent replicates.
4. Check scaling, mode, timing and load variability if estimates disagree. Reduced scatter is a hypothesis about sampling error. Real workload variation can dominate both methods. Agreement between two paths through one monitor cannot establish accuracy. Preserve raw observations separately from reference comparisons.

## Evidence and interpretation

The source is [readings.csv](readings.csv). Each row retains the start and end of the I²C sequence on the monotonic clock, address, nominal shunt, configuration, raw words and derived quantities. The [result rows](../../../data/results/am62l-evm.csv) use test `rail_observation_mw`. Keep the older 30-second whole-set measurements separate.

- Both addresses reported manufacturer 0x5449 and device 0x2281. All recorded CONFIG, ADC_CONFIG and SHUNT_CAL values were 0x0000, 0xFB68 and 0x1000 respectively. These are readbacks of the existing settings. IDs identify a type, not a unique unit.
- The [board manual, table 2-30](https://www.ti.com/lit/ug/sprujg8b/sprujg8b.pdf) specifies 20 mΩ ±1% at 0x40 and 100 mΩ ±0.5% at 0x4C. The actual resistors were not measured. The rail reader divides VSHUNT by the nominal resistance and multiplies by VBUS for each power sample. It never uses the chip's CURRENT or POWER engine. At the observed range the [INA228 conversion scale](https://www.ti.com/lit/ds/symlink/ina228.pdf) gives 15.625 and 3.125 µA per raw shunt code respectively. Those are quantization steps, not accuracy or noise specifications.
- VSHUNT and VBUS are successive reads. Sampling was approximately every 50 ms per rail. Fast events can be missed. Reported power is the arithmetic mean of sampled products. Do not interpret the two rails as board input power. Digital Lab estimates window energy from the nearest timed samples.
- The executable was compiled on the target in temporary storage using [these source hashes](inputs.sha256) at [this revision](revision). The session record includes the binary hash and compiler. No flashing, rail control, register programming, clearing of status flags or fault injection occurred. No claim of calibration, reset recovery or custom PCB validation.

## From a monitor address to a usable current path

The [board guide, Table 2-30](https://www.ti.com/lit/ug/sprujg8b/sprujg8b.pdf#page=46) and the original sampler agree on all eight nominal values. **Only seven shunts are populated on the documented assembly.** In [TI's Rev B design package](https://www.ti.com/lit/zip/sprcal9) for PROC181E1-1, the standard schematic PDF shows the monitor inputs on pages 47–48. Follow the sense nets to the pages below. The BOM worksheet in `PROC181E1-1_BOM.xls` lists all eight INA228 devices on row 215. Row numbers below count from one in that worksheet.

| Rail | Address | Monitor | Shunt | Nominal mΩ | PDF page | BOM row | Assembly |
| --- | --- | --- | --- | ---: | ---: | ---: | --- |
| VDD_CORE | 0x40 | U108 | R184 | 20 ±1% | 16 | 147 | fitted |
| DVDD3V3 | 0x4C | U52 | R197 | 100 ±0.5% | 18 | 146 | fitted |
| DVDD1V8 | 0x45 | U106 | R183 | 100 ±0.5% | 16 | 146 | fitted |
| VDDA1V8 | 0x4D | U123 | R214 | 100 ±0.5% | 16 | 146 | fitted |
| LPDDR4_PMIC1 | 0x47 | U45 | R190 | 40 ±1% | 16 | 148 | **absent** |
| LPDDR4_PMIC2 | 0x49 | U128 | R240 | 40 ±1% | 17 | 151 | fitted |
| VDD_RTC | 0x44 | U117 | R505 | 1000 ±0.5% | 15 | 171 | fitted |
| VDDS_RTC1V8 | 0x46 | U115 | R516 | 1000 ±0.5% | 15 | 171 | fitted |

R190 and PMIC U48 are crossed out on page 16 and listed with quantity zero (rows 148 and 218). The legacy zero at 0x47 is consistent with that variant. A responding U45 cannot demonstrate a current path. The standalone `pwr.py` now skips this address and labels its seven-path sum. Prior results remain as recorded. Confirm the actual assembly before extending this rule to other boards. This review establishes the design population only. No unit revision or fitted resistance was measured.

## What the current steps can test

The two campaigns each saved 360 samples per rail. At ADCRANGE 0 the voltage step is 312.5 nV. For each campaign, `check.py` compares every saved current with the signed VSHUNT code scaled by the declared resistance. It then sorts distinct saved currents by rail and range and reports the smallest positive difference. A constant trace gives no spacing, and skipped codes can increase the smallest difference.

| Rail | Predicted µA | Smallest saved gap µA, original / bound | Distinct currents, original / bound |
| --- | ---: | ---: | ---: |
| VDD_CORE | 15.625 | 15.625 / 15.625 | 343 / 348 |
| DVDD3V3 | 3.125 | 3.125 / 3.125 | 75 / 78 |

All 720 core samples also pass divisibility by 3.125 µA. A one-code change to the saved core current remains on both grids but disagrees with the original register. The offline regression tests this case. These checks verify software scaling. The same nominal resistance entered the acquisition, so matching steps cannot establish the physical shunt, the absolute current or a calibrated CURRENT register. The summary power rows discard the individual codes.

### Can DVDD3V3 resolve 1 µA?

With the observed CONFIG bit ADCRANGE = 0, the 100 mΩ shunt gives a 3.125 µA code step. The [alternate range](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=25) would give 78.125 nV / 0.100 Ω = 0.78125 µA per code and a nominal ±409.6 mA full scale. At the proposed 100 mA design point the burden would be 10 mV in either range. This alternative meets the arithmetic step target only. The observed setup and the alternative both lack proof of usable 1 µA resolution or accuracy. Establish peak current, bandwidth, noise, drift and uncertainty separately. No settings were changed.

## Replication from First Spin before compilation

First Spin `tools/binding-export` at `2c0802f5de` supplied the stack, binding `09bf25f4` and plan before the second build. Notebook `2a5e42447` compiled [the generated header](bound/rails.h) on the board. Both the two-read check and the paired trial used the same executable hash. The program verified the open adapter against its device-tree node before addressing either monitor. The acquisition used the binding for the bus path, addresses and nominal shunts. The independent decode retained the fixed board table.

I reversed the order for all three pairs. After the initial check I predicted higher VDD_CORE power during spin for every pair. All 720 [paired observations](bound/readings.csv) are included.

| Rail | Spin first, mW | Sleep second, mW | Median of spin means, mW | Median of sleep means, mW |
|---|---|---|---:|---:|
| VDD_CORE | 321.982, 317.094, 320.572 | 293.114, 304.134, 304.097 | 320.572 | 304.097 |
| DVDD3V3 | 3.289, 3.310, 3.296 | 3.239, 3.258, 3.255 | 3.296 | 3.255 |

The core difference between medians was 16.474 mW. All six paired differences across the two orders were positive on one board. The sampler and workload share that board. Order was reversed between sessions, never randomized. A time trend, load and measurement overhead remain possible influences.

The two campaigns have separate rows. The later 16 carry the driver file digest, binding, quantity, build and explicit absence of a reference. Twelve are phase means and four summarize the same samples. The original 16 remain unbound. The on-board XDS lease identifies a lab fixture. Neither the adapter nor the part ID authenticates the PCB serial. First Spin's 30-row plan regenerated exactly. It requires UART where this path uses Linux I2C_RDWR and has no power acceptance row. Leave bench_record empty. No reset, unused-address probe, independent reference or custom board test was attempted.

The historical acquisition plan labels all 30 rows UART. All 20 configuration rows require values before writes since power-up. The observed CONFIG, ADC_CONFIG and SHUNT_CAL match [TI’s defaults](https://www.ti.com/lit/ds/symlink/ina228.pdf#page=22). The Linux session cannot establish the prior write history. A future plan should distinguish in-service readback from a reset check and name the actual Linux transport and fixture.

**Keep the acquisition plan with its contract.** Historical replay uses the saved First Spin plan `db88ce09` and the exact contract `f0ed2938` at the acquisition revision. Adding `ina228_observe` to the API list changes the contract to `a15951e3`. All 30 rows in the corresponding 22 December plan `f98c523b` cite that new digest. Their expectations and the generated rail header are unchanged. Mixed pairs fail before target access. Keep the saved stack for replay. For a new acquisition use a separate stack copy with a freshly generated and reviewed plan. A different date also changes its digest and needs review.

**Compose planner.** First Spin 85ee8ab101 keeps binding `09bf25f4` but now names the Linux transport, records reset preconditions and separates device type from silicon revision with mask 0xFFF0. Its saved plan `77a372cd` cites the older contract. Regenerating against `a15951e3` at the same date gives `240558ff`. The explicit register mask in contract `ddf12272` now pairs with plan `1102d9da` generated by the same planner at the saved date. Only the 30 citation hashes changed from `240558ff`. The stack tests exercise both the stored and regenerated copies. Historical replay still requires the archived plan.

For new bound runs, the host checks the cited notebook files at the committed acquisition revision before contacting the board. It compares both named tuples in the nominal `pwr.py` table against the reviewed stack and requires the cited text in the sampler, board notes and boot log. It never executes the sampler. Historical replay with `--stack` checks the original trial revision. This added check is retrospective for that run. It does not parse TI PDFs, establish the current state of Linux or validate uncited changes to the sampler.

Run the following from the notebook root with full history. The optional stack argument regenerates the exact header and checks the pinned plan and contract. The verifier recomputes all 16 rows. The replay uses the actual transaction times.

```sh
p=am62l-evm/tools/ina228
python3 "$p/verify_bound.py"
stack="$FS/chain/stacks/tmds62levm-ina228"
python3 "$p/verify_bound.py" --stack "$stack"
python3 docs/research/platform-2026-12-22/live/workbench.py lab --open --rails "$p/bound"
```

## Reproduce

From the notebook root, use Python 3 to independently decode the register words. This does not import the C driver or access the board. The optional `--fitted PATH` argument compares the two rail declarations and read-back settings to a local fitted-case engineering file after acquisition. Supply a population-aware case such as First Spin 7693fb71c2. Both compared addresses must explicitly declare a fitted shunt with a source, matching designator, resistance and tolerance. An unrelated absent shunt is allowed. The source field is a citation. Independent checks against the reviewed design BOM cover the two declarations, with no inspection of the unit. Older files without population evidence fail this comparison. Their captures still decode separately.

```sh
p=am62l-evm/tools/ina228
python3 "$p/check.py"
# Optional comparison with a trusted First Spin checkout.
python3 "$p/check.py" "$p/bound/readings.csv" --fitted "$FS/library/blocks/isense-ina228-single/engineering.json"
# The earlier sources predate the binding support.
while read -r sum src; do
  test "$(git show "$(cat "$p/revision"):$src" | shasum -a 256 | cut -d' ' -f1)" = "$sum" || exit 1
done < "$p/inputs.sha256"
(cd "$p" && shasum -a 256 -c readings.sha256)
```

For a fresh trial on the identified, released TMDS62LEVM running Linux, use its existing onboard I²C1 wiring. No jumper, additional bus master or external load is needed. The private host runner expects the registered lab probe lock, an established SSH host key, an available bus, Linux I²C headers, GCC and space for a temporary executable. Set `LAB_KNOWN_HOSTS` to the trusted lab host file if needed. Check `--once` before running `--paired`. The latter varies CPU load for about 18 seconds. Do not use during a concurrent experiment.

```sh
stack="$FS/chain/stacks/tmds62levm-ina228"
trial=$(mktemp -d)
bash "$p/run.sh" --once "$trial/check" "$stack"
cat "$trial/check/readings.csv"
# After confirming both monitors and the load window
bash "$p/run.sh" --paired "$trial/pairs" "$stack"
python3 "$p/check.py" "$trial/pairs/readings.csv"
```

The board port only permits the two addresses and seven register reads. It selects a register with one byte followed by a repeated-start read. It does not force an address away from a kernel driver. Coordinate with other users since advisory locks cannot exclude unrelated clients.
