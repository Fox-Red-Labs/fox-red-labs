<!-- experiment
id: E369
board: LP-AM243
date: 2026-12-20
status: works
reached: verified
line: Works on the LP-AM243: RTU_PRU0 polls R31 bit 16 every 2 cycles (10 ns) and logs each edge of the pad PRU0 drives, with no wire; 900 of 900 pulses of 20 ns were caught, widths of 100 ns to 50 us read exact, and the constant -1 cycle in the period was fixed with K+1 in the falling handler (period error -1 to +1, mean 0, 9 runs).
stop: none
page: none
-->
# PRU edge capture on the LP-AM243: can an RTU core log a pad PRU0 drives?

Terms: [vocab](../vocab.md) (R5F). PRU and RTU are the AM2434's small real-time cores inside its ICSSG0 block (PRU0 and RTU_PRU0 here); R30 and R31 are a PRU core's output and input registers; GPI is the pad-input path into R31; GPM_BIDI is the register bit that lets that path follow an output pad; a handler is the code that runs after an edge is seen. 1 cycle = 5 ns at the PRU's 200 MHz. 1 kB = 1,024 bytes.

An RTU_PRU0 loop logged all 900 pulses of every width from 4 to 10k cycles, and widths of 20 cycles and up came back exact. Code: `am243x/pru-edgecap/`; rerun it with the build and run steps in its README. Rows: `data/results/am243x.csv`. Problems and fixes: [`am243x/FAQ.md`](../../am243x/FAQ.md).

**Question.** Can an RTU core log every edge of a pad that PRU0 drives, with no wire, and how short a pulse can it keep?

**Setup.** PRU0 of ICSSG0 drives R30 bit 16 (pad PRG0_PRU0_GPO16, mode 0, input buffer on); RTU_PRU0 polls R31 bit 16 and writes (cycle stamp, level) into shared RAM; the R5F host loads both from RAM and checks widths and periods.

Tested with: ti-cgt-pru 2.3.3, MCU+ SDK 12.01.00.33, CCStudio 21.0.1, the LaunchPad kit's XDS110 probe, runs of 2026-12-20 and 2026-12-21. `K` below is the number of cycles the handler adds to the running count.

## Expectation (written before the first run)

- The pad PRG0_PRU0_GPO16 read through the GPI path would follow R30 bit 16, so RTU_PRU0 (same slice, same pins) could log it with no wire.
- A 2-instruction poll gives 2 cycles (10 ns). Widths should read as the generator's model, 2n+2 cycles, to within one poll.
- Edges closer than the store handler would be missed or read as the handler time.
- The TRM (the AM64x/AM243x technical reference manual) says GPI is held low unless GPM_BIDI is set, so the expectation was 0 events with it clear.

## Runs

- First run: the generator stopped after two rows with the pin high. The RTU status word sat at 0x10020, inside the pulse table. Moved to 0x10100.
- Controls, 3 loads: pad in GPIO mode: 0 events. GPO mode, input buffer off: 0 events. GPO mode, input on, BIDI clear: 2000 events. Input off with BIDI set: 0 events. So the pad is the path, and BIDI is not needed here, against the expectation. The register read back 0x10000 when set.
- Measured, 3 loads of 3 runs: 2000 of 2000 events, 10 of 10 rows complete each run. Widths 20 to 10k cycles exact in every pulse. Widths 4, 6, 8 read 10 (handler floor). Period error -2 to 0, mean -1.0. Total generator time 2.14 M cycles against 10.727 to 10.729 ms on the R5F: about 199.7 MHz, 0.2% under the earlier 200.000 MHz row; the host's 10 µs wait step and its start and stop overhead are the suspected cause of the gap, not checked.
- One earlier run read a 98 for a 100-cycle width once; it did not recur in 9 runs. It was later traced to R5F reads of shared RAM (see The short width reads).

## What broke and the fix

- The table overlap above.
- The first handler constant guess (K = 8, counted from the instructions) was right: widths matched with no tuning.

**How far it got.** 3 loads of 3 runs, 100 pulses per width per run; every edge logged.

**The line.** Yes: with no wire, RTU_PRU0 logs every edge of the pad PRU0 drives, to 10 ns poll resolution, and widths from 100 ns read exact. Pulses under 50 ns read as 50 ns.

## Why the period reads 1 cycle short

Explained from the code; the fix ran the same day and matched (next section).

- `cap.asm` adds the same `K = 8` after both edges. The rising-edge handler is `mov, ldi, sbbo, add, qbeq, add`, then falls into `hi:`. The falling-edge handler is the same six instructions plus `qba lo`, so it takes one cycle more than the rising one (every PRU instruction is one cycle; TI's PRU Assembly Instruction User Guide and the TRM, SPRUIM2K chapter 6.4, https://www.ti.com/lit/ug/spruim2k/spruim2k.pdf).
- K was tuned on widths, which only include the rising handler (rise stamp to fall stamp), so K = 8 is exact for it. A period (rise to next rise) also includes the falling handler, which the count credits 8 cycles for and which takes 9. Every period is therefore counted 1 cycle short.
- The 2-cycle poll grid then spreads that to the observed -2, -1, 0 around a mean of -1 (log means 1007.0 against 1008, 1008.98 against 1010, and so on, at every width).
- The extra cycles that make 6 instructions cost 8 (the 8-byte store to shared RAM) are inferred from the calibration, not measured separately.

## Result of the K+1 fix

**Expectation (written before the run).** Period error mean 0, spread -1 to +1 from the 2-cycle poll grid; widths unchanged; controls unchanged.

**Run.** `cap.asm` falling handler now `add r5, r5, K+1`; rebuilt, 3 image loads of 3 runs, same host and widths (`am243x/pru-edgecap/logs/run-k1-1.log` to `run-k1-3.log`).

**Result: matches.** 9 of 9 runs 10 of 10 rows complete, 2000 events each. Period error min -1, max +1 in every row (9000 of 9000 intervals); row means from -0.04 to +0.01 cycles (before: -1.0). Widths identical to before (20 cycles and up exact, 4 to 10 read 10). Controls: 0, 0, 2000, 0 events as before. Row: `pru_capture_period_err_cyc` variant `icssg0-rtu0-gpo16-pad-kplus1`.

## The open-pru layout, run as built

open-pru is TI's public repository of PRU examples and its build layout.

**Expectation.** The same numbers as the bench copy: controls 0, 0, 2000, 0, 10 of 10 rows, period error -1 to +1 with the K+1 change.

**Run.** The open-pru package (`examples/pru_edgecap`, PRU images from its own makefiles, R5F image from its `mcuplus` project) was built with the K+1 change and loaded to RAM, 3 loads of 3 runs (`logs/run-openpru-1.log` to `-3.log`; console prefix `EDGECAP`). **Result: matches.** 9 of 9 runs 10 of 10 rows, controls as expected, period error -1 to +1, row means -0.04 to +0.01. One difference: 1 of 900 pulses of 10k cycles read 9,998 (a width off by 2 cycles, once), the same effect as the earlier 98: see the next section for the cause. Row `pru_capture_openpru_layout_runs_ok`.

## The short width reads: R5F access to shared RAM

**Expectation (written before the run).** The stamp in `cap.asm` is a software count (+2 per poll, +K per handler), so a cycle the RTU loses while its event store waits on shared RAM is not counted, and the next stamp reads early. The host read the done flag in shared RAM every 10 us during each capture. Predicted: short widths come and go with the host's reads; with no host access during the capture, none.

**Run.** One image, three ways for the host to wait in turn: sleep through the capture (no access), read the done flag every 10 us (the old host), read it back to back. 10 image loads of 30 runs, so 100 runs per way, 700 widths of 10 cycles or more checked per run (`logs/run-shortread-1.log` to `-10.log`).

**Result: matches.**

| Host while the capture runs | Widths off, of 70,000 |
|---|---|
| Sleeps through it | 0 |
| Reads every 10 us | 13, each 2 cycles short, scattered over rows and pulses |
| Reads back to back | 17, each 2 cycles short, all on the first pulse of the 50, 100 and 200 cycle rows |

No width read long. The single 9,998 above was the 10 us case. The open-pru host now sleeps through each capture, and the pad is set in `example.syscfg` instead of at run time. Rebuilt and run 3 loads of 3 runs (`logs/run-openpru-syscfg-1.log` to `-3.log`): 9 of 9 runs 10 of 10 rows, widths_off 0, control with the generator not started 0 events, period error -1 to +1, row means -0.02 to +0.01. The same three projectspecs, imported and built headless in CCS 21, ran once with the same result (`logs/run-openpru-ccs-build-1.log`). Rows `pru_capture_short_widths`, `pru_capture_openpru_layout_runs_ok` variant `openpru-layout-syscfg`.

Why the back-to-back case hits only first pulses is not known.

## R5F to PRU latency

**Expectation.** A command in shared RAM reaches PRU0 and the logged edge reaches the R5F within about 1 to 3 microseconds (R5F shared-RAM access over the interconnect is hundreds of nanoseconds each way).

**Method (no wire).** The R5F writes a command word at 0x10040, PRU0 (`lat.asm`) sets or clears the pad, RTU_PRU0 (`cap.asm`) logs the edge, and the R5F polls the log and reads its 800 MHz cycle counter. 3 loads, 100 rises and 100 falls each (`logs/run-lat-1.log` to `-3.log`, host `host_lat.c`).

**Result: faster than expected.** Rise 163 ns mean (160 to 172), fall 159 ns (156 to 161); 600 of 600 edges seen, none missed. One R5F read of a shared-RAM word costs 173 ns in a tight loop and a write 140 ns, so the round trip is about one read: this is an **upper bound with a resolution of one read**, not the PRU path time alone. The PRU0 loop, the pad and the RTU poll together fit inside the R5F's first read. Row `pru_r5f_cmd_to_edge_logged_ns`. To split the halves, the PRU would need to stamp the command with the IEP counter; not done.

## Not proven

Pad voltage and rise time (no instrument), the LaunchPad kit's loading of this pad, repeat rates above one pulse per 1k cycles, and the split of the latency between R5F and PRU (only the round trip was measured).

## Rerun it

1. Build (about 10 s): `am243x/pru-edgecap/build.sh`.
2. Load to RAM and read the console: the command in the "Ten-minute path" of `am243x/pru-edgecap/README.md`.
3. Expect four `ctl_*` lines with 0, 0, 2000, 0 events, then three runs with `rows_complete=10/10`.

Next: put a scope on the pad for its voltage and rise time, and have the PRU stamp the command with the IEP counter (the PRU's timer) to split the latency.
