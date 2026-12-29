# Does the TMDS62LEVM (AM62L) bring up MCAN on its stock Linux image, and how many CAN FD frames a second does it move in loopback?

Not out of the box, but with TI's own overlay it does: the stock SD image has the MCAN driver as modules and a ready `k3-am62l3-evm-mcan.dtbo`, and with that applied for one boot all three controllers move CAN FD frames in internal loopback with no lost frame. At 1 Mbit/s arbitration and 5 Mbit/s data, 64-byte frames with bit-rate switch run at about 6,100 frames/s, 8-byte frames at about 9,300 and 64-byte frames with no bit-rate switch at about 1,511. Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md). **MCAN** is the chip's CAN FD controller; **BRS** is the bit-rate switch (the data phase runs faster than arbitration); **loopback** is the controller's internal mode, with no transceiver and no wire. Rates are frames a second, from the first send to the last frame read back.

## The board

| Part | Fact | Read from |
|---|---|---|
| Board | TMDS62LEVM (AM62L), SD-card image, Linux 6.18.38-ti-kvm | `logs/probe.txt` |
| Driver | `CONFIG_CAN_M_CAN_PLATFORM=m`; `m_can_platform`, `m_can`, `can_dev`, `can_raw` load | `logs/probe.txt` |
| Device tree on the stock image | no CAN node; no `can0` | `logs/probe.txt` |
| TI overlay on the card | `/boot/dtb/ti/k3-am62l3-evm-mcan.dtbo`: enables MCAN0, MCAN1, MCAN2, three `ti,tcan1042` phys with `max-bitrate` 5,000,000, disables `uart1`, holds the `UART1_FET_SEL` GPIO low on the i2c1 expander | `logs/k3-am62l3-evm-mcan.dtbo` |
| Interfaces after the overlay | MCAN0 (`20701000.can`) is `main_mcan0`, MCAN1 (`20711000.can`) is `main_mcan1`, MCAN2 (`20721000.can`) is `can0`; clock 80 MHz | `logs/after-overlay.txt`, `mcan_runs.sh` |
| Tools on the image | `cangen`, `candump`, `cansend`, `ip`, Python 3 with `AF_CAN` | `logs/probe.txt` |
| Pins | MCAN2 pads are the UART0 CTS and RTS pads, not the console TX and RX | `logs/k3-am62l3-evm-mcan.dtbo` |

## Ten-minute path

Bench steps, with the board on Linux and `ssh root@<board>` working.

1. Mac: `bash am62l-evm/mcan/mcan_boot.sh` (under the bench probe lock). It reads the command line, kernel and root partition from the running Linux, reboots into U-Boot, loads TI's overlay and applies it with `fdt apply`, and boots. The card's boot files are not changed; the next plain reboot is stock again. You should see three `m_can device registered` lines and `can0`, `can1`, `can2` in `logs/after-overlay.txt` (udev renames two of them).
2. Mac: copy `cantest.py` to `/root/` on the board, then `bash am62l-evm/mcan/mcan_runs.sh`. It sets each interface to `bitrate 1000000 dbitrate 5000000 fd on loopback on`, runs 3 times 20,000 frames of 8 B BRS, 64 B BRS and 64 B no BRS, reads the interface counters, and tries 8 Mbit/s data once. About 4 minutes per interface (the no-BRS cases take 12.4 s each).
3. One test by hand: `python3 /root/cantest.py can0 64 20000 brs` prints one JSON line with `sent`, `received`, `lost`, `frames_per_s`.

## One-command build

Nothing to build. `mcan_boot.sh` then `mcan_runs.sh` is the whole job; `IFACES="can0" bash mcan_runs.sh` runs one interface. It does not run a real two-node bus.

## What was measured

Median of 3 runs of about 20,000 frames each, internal loopback, 1 Mbit/s arbitration, 5 Mbit/s data, FD. The maximum of the 3 is `value_hi` in `data/results/am62l-evm.csv`. Lost frames were 0 in all 27 cells.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| 8 B, BRS, MCAN2 (`can0`) | 9,415 frames/s (max 9,494) | 2.1 to 2.2 s per run | measured | `can_frames_per_s`, `loopback-fd-8b-1m-5m` |
| 64 B, BRS, MCAN2 (`can0`) | 6,225 frames/s (max 6,340) | 3.1 to 3.3 s per run | measured | `can_frames_per_s`, `loopback-fd-64b-1m-5m` |
| 64 B, no BRS, MCAN2 (`can0`) | 1,511 frames/s (max 1,512) | 12.4 s per run | measured | `can_frames_per_s`, `loopback-fd-64b-1m-nobrs` |
| The same three on MCAN0 (`main_mcan0`) | 9,318, 6,093, 1,511 | as above | measured | same rows, variant ending `-mcan0` |
| The same three on MCAN1 (`main_mcan1`) | 9,033, 6,055, 1,512 | as above | measured | same rows, variant ending `-mcan1` |
| Lost frames | 0 of about 20,000 in each of 27 cells | | measured | `logs/cantest-*.txt` |
| Interface counters | RX packets = TX packets, 0 errors, 0 dropped, bus-errors and bus-off 0 | per interface, after the final runs | measured | `logs/cantest-*.txt` |
| 8 B, BRS, MCAN2, C sender `cangen` (E383) | 19,871 frames/s (max 19,876); about 19,500 with `candump` receiving | 1.00 interrupts per frame; Python's 8 B rate repeated at 8,985 | measured | `can_frames_per_s`, variants `-cangen`, `-cangen-rx`, `-py-rerun` |
| 8 Mbit/s data | refused by the kernel (transceiver limit 5 Mbit/s) | all three interfaces | measured | `can_frames_per_s`, `loopback-fd-1m-8m` |

## If you see this

- `Error: CAN data bitrate 8000000 bps surpasses transceiver capabilities of 5000000 bps.` The overlay's phy node says 5 Mbit/s; use `dbitrate 5000000` or less.
- `ip link show type can` prints nothing on the stock image: there is no CAN node. Apply the overlay (step 1).
- Your own throughput test reports a few "lost" frames while `ip -s link` shows RX = TX: the test is dropping them, not the hardware. See the FAQ.

More in [FAQ.md](FAQ.md).

## Not done

A real two-node bus. It needs two wires and a 120 ohm termination from an MCAN header to a second CAN node (the LP-AM13E230 or another), and hands at the bench. Loopback never drives a transceiver, so nothing here says what the TCAN1042 phys do on a wire.

## Where these facts come from

Checked 2026-12-21. TMDS62LEVM, SD-card image with Linux 6.18.38-ti-kvm, Python 3 on the image, driver `m_can_platform`. Mac side `mcan_boot.sh` and `mcan_runs.sh` over ssh. Data: `data/results/am62l-evm.csv` (`can_frames_per_s`), experiment `docs/experiments/2026-12-21-am62l-mcan-socketcan.md`, notes for assistants in [AGENTS.md](AGENTS.md), errors in [FAQ.md](FAQ.md), board notes in `../AGENTS.md`. The overlay is TI's, copied from the card to `logs/k3-am62l3-evm-mcan.dtbo` (`dtc -I dtb -O dts` reads it).
