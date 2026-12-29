# Measure CAN FD on the AM62L EVM's stock Linux

Three CAN FD controllers on the AM62L EVM measured in loopback: 6,225 64-byte frames a second, none lost.

The page: [site/project-am62l-can-fd-socketcan.html](../../site/project-am62l-can-fd-socketcan.html). This file is its text. Terms: [vocabulary](../vocab.md).

<!-- generated from site/data/projects.json by tools/render_build_md.py; edit the data, not this file -->

## Where it stands

- **am62l**: Works. Stock image has the MCAN driver but no CAN node; TI's own overlay applied for one boot gives three controllers. In internal loopback at 1 Mbit/s and 5 Mbit/s data they lose 0 frames in 27 of 27 cells (3 runs of about 20,000 frames): 6,225 frames a second at 64 bytes with bit-rate switch on MCAN2, 9,415 at 8 bytes. No transceiver or second node was used. Source: `data/results/am62l-evm.csv`.
