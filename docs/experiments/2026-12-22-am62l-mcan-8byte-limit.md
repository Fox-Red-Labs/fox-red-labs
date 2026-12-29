<!-- experiment
id: E383
board: TMDS62LEVM (AM62L evaluation module)
date: 2026-12-22
status: works
reached: verified
line: The 8-byte CAN FD limit on the AM62L's Linux is the Python sender, not the controller or the interrupts: the C sender cangen moves 19,871 8-byte frames/s in MCAN2 loopback (median of 3, 1.00 interrupt per frame), about 2.1 times the 9,415 of E381, and about 19,500 with candump receiving at the same time, while the Python test repeated at 8,985.
stop: A real two-node bus: needs two wires, a 120 ohm termination and a second CAN node.
page: none
-->
# Where does the AM62L's 8-byte CAN FD rate stop: interrupts, CPU or the Python socket path?

Terms: [vocab](../vocab.md) (CAN FD, MCAN, bit-rate switch, loopback). Code and logs: `am62l-evm/mcan/` (`mcan_limit.sh`, `logs/limit-2026-12-22.txt`). Follows [E381](2026-12-21-am62l-mcan-socketcan.md).

## Question

In E381, 8-byte frames with bit-rate switch reached 9,415 frames/s on MCAN2, 56 to 59 percent of the bus estimate, while 64-byte frames reached 93 percent. Is the limit the interrupt per frame, the CPU, or the Python socket path? One change is tested: the C sender `cangen` instead of Python, with and without a receiver.

## What is public

- E381's own numbers and logs (kernel 6.18.38-ti-kvm, TI's MCAN overlay applied for one boot, `can0` = MCAN2, 1 Mbit/s arbitration, 5 Mbit/s data, internal loopback).
- `cangen` and `candump` from can-utils are on the image (`am62l-evm/mcan/logs/probe.txt`).

## Expectation (what E381 predicted)

E381 expected 8-byte frames with bit-rate switch at about 60 us on the wire (16,000 frames/s) and measured 56 to 59 percent of that. It named the Linux path, "Python sockets, one TX queue of 10 frames, interrupt per frame", as the limit, and said so was an inference because no run separated the parts. So this page expects: if Python is the limit, `cangen` goes well above 9,415; if the interrupt per frame is the limit, `cangen` stays near 9,400 with about 1 interrupt per frame and a busy CPU. Not predicted: that the wire bound itself was too high (see the results).

## What happened (2026-12-22)

`mcan_limit.sh` on the board after `mcan_boot.sh`, `can0` set to `bitrate 1000000 dbitrate 5000000 fd on loopback on`, 20,000 frames per run, 3 runs per case. For each run it reads the wall time, the TX and RX packet deltas from `ip -s link`, the MCAN interrupt delta from `/proc/interrupts` (line `263: GICv3 151 Level can0`) and CPU busy time from `/proc/stat`. Cases: `py8` (E381's `cantest.py`, 8 B), `gen8` (`cangen can0 -g 0 -p 10 -n 20000 -L 8 -f -b`, no receiver), `gen8rx` (the same with `candump can0 > /dev/null` running), `py64` (control, 64 B).

Rate columns: for the Python cases the rate is `cantest.py`'s own (first send to last frame read back); for the C cases it is received frames over the script's wall time. In `gen8rx` the script sleeps 0.3 s before the sender and 0.5 s after it, and the logged wall time includes them; the corrected rate below subtracts those 0.8 s. CPU is busy seconds over both A53 cores; the log prints it "of 2x wall".

| Case | Run | Wall (s) | TX = RX | Interrupts | Per frame | CPU busy (s) | Frames/s |
|---|---:|---:|---:|---:|---:|---:|---:|
| py8 | 1 | 3.573 | 20,000 | 19,973 | 1.00 | 5.88 | 8,020 (script wall incl. Python start: 5,598) |
| py8 | 2 | 2.620 | 20,000 | 19,950 | 1.00 | 2.96 | 9,496 (7,633) |
| py8 | 3 | 2.742 | 20,000 | 19,963 | 1.00 | 3.12 | 8,985 (7,293) |
| gen8 | 1 | 1.017 | 20,000 | 19,993 | 1.00 | 1.33 | 19,674 |
| gen8 | 2 | 1.006 | 20,000 | 19,989 | 1.00 | 1.31 | 19,876 |
| gen8 | 3 | 1.006 | 20,000 | 19,992 | 1.00 | 1.30 | 19,871 |
| gen8rx | 1 | 1.831 | 20,000 | 19,994 | 1.00 | 1.84 | 19,399 corrected (logged 10,925) |
| gen8rx | 2 | 2,142.646 | 20,000 | 19,981 | 1.00 | 1.92 | excluded |
| gen8rx | 3 | 1.823 | 20,000 | 19,986 | 1.00 | 1.88 | 19,550 corrected (logged 10,970) |
| py64 | 1 | 4.652 | 19,933 | 19,930 | 1.00 | 4.27 | 6,266 |
| py64 | 2 | 3.731 | 19,942 | 19,939 | 1.00 | 4.37 | 6,199 |
| py64 | 3 | 3.774 | 19,883 | 19,882 | 1.00 | 4.37 | 6,104 |

**Excluded run.** `gen8rx` run 2 logged 2,142.646 s of wall time for 20,000 frames, but its CPU busy time was 1.92 s, the same as runs 1 and 3 (1.84 and 1.88 s), and TX, RX and interrupts match the other runs. The work took the usual time and the wall clock stepped. The run is left out of the rate; the log keeps it. The `gen8rx` rate rests on 2 runs, not 3.

Medians of the valid runs: `py8` 8,985 frames/s (maximum 9,496); `gen8` 19,871 (maximum 19,876); `gen8rx` 19,475 (maximum 19,550, from 2 runs); `py64` 6,199 (maximum 6,266). Final interface counters: RX packets = TX packets = 239,758, 0 errors, 0 dropped, bus-errors and bus-off 0. Lost frames: 0 in the Python runs; the C runs count TX and RX packets, which match in every run.

**Wire estimate.** E381's 8-byte figure was about 60 us a frame (16,000 frames/s). `cangen` reached 19,871 frames/s, which is 124 percent of that, so the 60 us figure was too long. Counting bits instead (calculation, not a measurement; stuff bits vary with the data): about 30 bit times at 1 Mbit/s (start to bit-rate switch, then the CRC delimiter, ACK, end of frame and intermission) plus about 95 to 100 bit times at 5 Mbit/s (status, length, 64 data bits, stuff count, 17-bit CRC and fixed stuff bits) is about 50 us, or about 20,000 frames/s. `gen8` measured 50.3 us a frame. The 64-byte estimate of 6,700 frames/s in E381 is not changed by this.

## Against the expectation

- Python was the limit: `cangen` ran at 19,871 frames/s against Python's 8,985 in the same boot, 2.2 times as fast. Held.
- Not the interrupt: 1.00 interrupts per frame in every case, including the fastest, so one interrupt per frame does not cap the rate at 9,400 (it allows 19,871).
- Not the controller or the bit timing: the C sender is within 1 percent of the bit-count bound of about 20,000 frames/s, and with `candump` receiving too the rate stays at about 19,500.
- CPU: Python used 2.96 and 3.12 s busy over 2.6 and 2.7 s of wall in runs 2 and 3, more than one core's worth for 20,000 frames; `cangen` needed 1.3 s busy for 20,000 frames and `gen8rx` 1.84 and 1.88 s. So the C path costs about 65 us of CPU a frame and Python about 150 us.
- E381's re-run: `py8` repeated at 8,985 median against 9,415, run 1 at 8,020 with 5.88 s of CPU busy, nearly double the other two, so a rate of 8,000 to 9,500 is the Python spread. The control `py64` repeated E381's 6,225 (6,199).
- The E381 expectation of "56 to 59 percent of the wire" was against a wire figure that was too high; against the bit-count bound the E381 8-byte rate was about 47 percent.

## Verdict

The 8-byte limit in E381 was the Python sender and its RX socket, not interrupts, CPU headroom of the chip or the MCAN controller: `cangen` reached 19,871 frames/s (about the bit-count bound of 20,000), with 1.00 interrupts per frame and 0 lost frames, and about 19,500 frames/s with a receiver. For a SocketCAN throughput claim on this board, use `cangen` and `candump`, not a Python loop; for 64-byte frames Python already sits at 93 percent and the choice does not matter.

## Limits

Internal loopback only: no transceiver, header or cable. One board, one boot, `can0` (MCAN2) only; MCAN0 and MCAN1 were not re-run. The 3 runs per case are 20,000 frames each; `gen8rx` has 2 valid runs. The `gen8` and `gen8rx` rates use the script's wall clock, which includes starting `cangen` (and `candump` plus the script's 0.8 s of sleeps, subtracted); the Python rates use `cantest.py`'s own timer. The `gen8rx` correction is arithmetic on the logged wall time. The `candump` output went to `/dev/null`, so the receiver did not format to a terminal. The wire bound is a bit count with the stuff bits estimated. The wall-clock step in `gen8rx` run 2 has no known cause; the other 11 runs show no step.

## Open for hands

A real two-node bus, as in E381.

Rows: `data/results/am62l-evm.csv` (`can_frames_per_s`, variants ending `-cangen`, `-cangen-rx`, `-py-rerun`). Logs: `am62l-evm/mcan/logs/limit-2026-12-22.txt`.
