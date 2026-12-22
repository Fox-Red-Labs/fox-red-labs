# How fast an edge can the LP-AM243's PRU log, with no wire?

An RTU_PRU core logs every edge on a pad with a 5 ns cycle stamp while PRU0 drives that pad. Pulses of 20 ns are all caught, and widths of 100 ns and up read back exactly, in 9 runs (3 image loads of 3 runs).

Terms: [vocab](../../docs/vocab.md), [FAQ](../FAQ.md). 1 cycle = 5 ns at the PRU's 200 MHz.

## The board

| Part | Fact |
|---|---|
| Chip | AM2434, PRU_ICSSG0: PRU0 (12 kB code) drives, RTU_PRU0 (8 kB code) captures. They share the slice's pins (TI TRM SPRUIM2K section 6.4) |
| Pad | PRG0_PRU0_GPO16, mux mode 0, input buffer on, pull off. Nothing is wired to it |
| Console | XDS110 port 1, 115200 |

## Ten-minute path

1. Build (about 10 s): `am243x/pru-edgecap/build.sh`
2. Load to RAM and read the console (bench): `FRL_PROBE=<probe serial> python3 am243x/tools/ram_capture.py <out>/frl_edgecap.out run.log --until "FRL_EC END"`
3. You should see four `ctl_*` lines (events 0, 0, 2000, 0) and three runs with 10 of 10 rows complete.

## One-command build

`am243x/pru-edgecap/build.sh` builds `gen.asm` (PRU0), `cap.asm` (RTU_PRU0) and the R5F host. It does not write flash.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Shortest pulse caught | 20 ns (4 cycles), 900 of 900 | 9 runs | measured | `data/results/am243x.csv` `pru_capture_detect_ns` |
| Shortest width logged exactly | 100 ns (20 cycles) | 9 runs, 900 pulses per width | measured | `pru_capture_exact_ns` |
| Handler floor | 50 ns | pulses under 10 cycles | measured | `pru_capture_floor_ns` |
| R5F command to edge logged | 163 ns rise, 159 ns fall (upper bound, one shared-RAM read of resolution) | 3 loads of 100 + 100 edges, `GEN=lat HOSTC=host_lat.c build.sh` | measured | `pru_r5f_cmd_to_edge_logged_ns` |
| Period error | mean 0.0 cycle, range -1 to +1 (one poll step each side) | 9000 intervals, after the K+1 fix in the falling handler | measured | `pru_capture_period_err_cyc` (variant `-kplus1`) |

Limits: the pad was not seen with a scope or a logic analyzer, only through the chip's own input buffer, so a pad rise time and the board's loading are not measured. The fastest repeat rate was not tested.

## If you see this

- If you see 0 events: the pad must be in mux mode 0 with its input buffer on. In GPIO mode (7) or with the buffer off, the capture sees nothing (control runs).
- If the generator stops after two rows and the pin stays high: the status words overlapped the pulse table. Keep them above 0x10100.
- If a time stamp drifts: the handler adds 8 cycles to the running count (`K` in `cap.asm`); a different store sequence needs a new K. The falling handler has one more instruction (`qba lo`), so it adds K+1; with plain K every period reads 1 cycle short.

## Where these facts come from

Checked 2026-12-20: MCU+ SDK 12.01.00.33, ti-cgt-pru 2.3.3, CCStudio 21.0.1, the LaunchPad kit's XDS110 probe. Logs in `logs/`, rows in `data/results/am243x.csv`, write-up `docs/experiments/2026-12-20-am243-pru-edgecap.md`.
