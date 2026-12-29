<!-- experiment
id: E381
board: TMDS62LEVM (AM62L evaluation module)
date: 2026-12-21
status: works
reached: verified
line: The stock AM62L image has the MCAN driver but no CAN device-tree node; with TI's own overlay applied for one boot, all three MCAN controllers move CAN FD frames in internal loopback at 1 Mbit/s arbitration and 5 Mbit/s data with 0 lost frames in 27 of 27 cells (3 runs of about 20,000 frames each): on MCAN2 6,225 frames/s for 64-byte frames with bit-rate switch, 9,415 for 8-byte, 1,511 for 64-byte without. 8 Mbit/s data is refused by the kernel at the overlay's 5 Mbit/s transceiver limit.
stop: A real two-node bus: needs two wires, a 120 ohm termination and a second CAN node.
page: none
-->
# Does the AM62L EVM's stock Linux bring up MCAN, and how many CAN FD frames a second does it move in loopback?

Terms: [vocab](../vocab.md) (CAN FD, MCAN, bit-rate switch, loopback). Code and logs: `am62l-evm/mcan/`.

## Question

Nobody had shown MCAN on this chip in this repo. Does the SD image bring up a CAN interface, and at 1 Mbit/s arbitration and 5 Mbit/s data in controller internal loopback (no wires, no transceiver), how many CAN FD frames a second does SocketCAN move, with how many lost?

## What is public

- TI's Linux image for the AM62L: kernel 6.18.38-ti-kvm, `CONFIG_CAN_M_CAN_PLATFORM=m`, and the overlay `/boot/dtb/ti/k3-am62l3-evm-mcan.dtbo` on the card.
- User guide SPRUJG8B (block diagram): three MCAN headers; MCAN1 and MCAN2 go through CAN transceivers and share pads with UART1 and UART0 CTS/RTS.

## Expectation (before any run, 2026-12-20)

Frame time at 1 Mbit/s arbitration, 5 Mbit/s data: 64 B with BRS about 150 us (6,700 frames/s), 8 B about 60 us (16,000), 64 B without BRS about 600 us (1,600). Measured rates at 70 to 100 percent of those; zero lost frames with a 4 MB receive buffer; Python and `AF_CAN` present; whether `can0` exists on the stock image 50/50.

## What happened (2026-12-21)

**Probe.** `logs/probe.txt`: the modules `m_can_platform`, `m_can`, `can_dev`, `can_raw` load with no error, `find /proc/device-tree` finds no CAN node, there is no CAN interface, `cangen`, `candump`, `cansend` and Python `AF_CAN` are present, and TI's MCAN overlay is on the card. Read with `dtc -I dtb -O dts` (`logs/k3-am62l3-evm-mcan.dtbo`) it enables MCAN0, MCAN1 and MCAN2, adds three `ti,tcan1042` phys with `max-bitrate` 5,000,000, disables `uart1` and holds the `UART1_FET_SEL` GPIO low on the i2c1 expander. MCAN2's pads are UART0 CTS and RTS, not the console pins.

**Overlay for one boot.** `mcan_boot.sh` applies it in U-Boot with `fdt apply`; the card's boot files are untouched. Three `m_can device registered` lines, clock 80 MHz. udev renames two: MCAN0 (`20701000.can`) is `main_mcan0`, MCAN1 (`20711000.can`) is `main_mcan1`, MCAN2 (`20721000.can`) stays `can0`.

**Runs.** `mcan_runs.sh`: per interface `bitrate 1000000 dbitrate 5000000 fd on loopback on`, 3 runs of 8 B BRS, 64 B BRS and 64 B no BRS, about 20,000 frames each. Frames a second, median of 3 (maximum in brackets); lost 0 in all 27 cells:

| Frame | MCAN2 (`can0`) | MCAN0 (`main_mcan0`) | MCAN1 (`main_mcan1`) | Expected |
|---|---:|---:|---:|---:|
| 8 B, BRS | 9,415 (9,494) | 9,318 (9,324) | 9,033 (9,075) | 16,000 |
| 64 B, BRS | 6,225 (6,340) | 6,093 (6,205) | 6,055 (6,167) | 6,700 |
| 64 B, no BRS | 1,511 (1,512) | 1,511 (1,513) | 1,512 (1,513) | 1,600 |

Interface counters after the final runs: RX packets = TX packets on all three, 0 errors, 0 dropped, bus-errors and bus-off 0. Each frame reaches the RX socket twice (the driver's echo and the loopback copy), so `dup` equals `received`.

**8 Mbit/s data.** `ip link set ... dbitrate 8000000` fails: `Error: CAN data bitrate 8000000 bps surpasses transceiver capabilities of 5000000 bps.` The limit is the overlay's phy `max-bitrate`. Not tried with another overlay.

## Against the expectation

- 64 B with BRS: 90 to 93 percent of 6,700. Held.
- 64 B without BRS: 94 percent of 1,600 (a frame takes 662 us, which also fits 1 Mbit/s arbitration). Held.
- 8 B with BRS: 56 to 59 percent of 16,000. Missed the 70 to 100 percent band. About 106 us a frame against about 60 us on the wire, while an R5F polling the AM275's MCAN reaches 19,351 8-byte frames a second at the same bit rates (E379), so the wire is not the limit: the Linux path (Python sockets, one TX queue of 10 frames, interrupt per frame) is. This is an inference; no run separated the parts.
- Zero lost frames: held in the final pass, after the test was fixed (below). The receive buffer was never the limit: `net.core.rmem_max` was already 4,194,304 (`logs/cantest-can0-rmem.txt`).
- Python and `AF_CAN` present: held.
- `can0` on the stock image: 50/50, and the answer is no. One boot with TI's overlay gives all three controllers.
- The job's pass line asked for `dup == 0`; echo makes `dup` equal `received` for every cell, so that condition cannot hold on any SocketCAN loopback.

## The test that lost frames

Two earlier passes (`logs/cantest-*-v1-sleepbug.txt`, `logs/cantest-*-v2-shortdrain.txt`) showed 0 to 12 lost frames in the 64 B cells while the interface counters showed every frame received. Both were bugs in `cantest.py`, not the hardware:

- v1, the original: when `send()` raised `ENOBUFS` it slept without reading the RX socket, which overflowed.
- v2: the final drain stopped waiting after the first frame, so about ten frames still queued counted as lost.

The fixed version reads the RX socket while waiting on `ENOBUFS` and keeps draining until 50 ms pass with nothing. Its three passes are the results above. The v1 and v2 rates are not results. Anyone writing a SocketCAN throughput test should compare the test's count with `ip -s link` before blaming the controller.

## Limits

Internal loopback only: no transceiver, header or cable, so the TCAN1042 phys and the connectors are untested. One board, one image, a Python sender (the 8 B rate is probably its limit, not the controller's). 8 Mbit/s is not shown to work or fail on the controller, only refused by the kernel at the phy limit. Interface counters accumulate over all passes in one boot, including the two discarded ones.

## Open for hands

A real two-node bus: two wires and a 120 ohm termination from an MCAN header to a second CAN node (the LP-AM13E230 or another).

Rows: `data/results/am62l-evm.csv` (`can_frames_per_s`). Logs: `am62l-evm/mcan/logs/`.
