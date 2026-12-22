# Measure the AM2754's audio ports, HyperRAM, ECC and CAN FD

Five on-chip blocks of the AM2754 measured from RAM in 3 of 3 runs: McASP and AASRC, HyperRAM, ECC to ESM, CAN FD and the C7x matrix accelerator.

The page: [site/project-am2754-chip-measurements.html](../../site/project-am2754-chip-measurements.html). This file is its text. Terms: [vocabulary](../vocab.md).

<!-- generated from site/data/projects.json by tools/render_build_md.py; edit the data, not this file -->

## Where it stands

- **am275-evm**: Works. From RAM on R5F0-0 and C7x0, 3 of 3 runs each: McASP loopback passes in DMA mode and hangs in interrupt mode, a known SDK issue; HyperRAM reads at 70 MB/s from the R5F; an injected ECC error reaches the ESM handler 2.1 us after the access; two CAN FD controllers move 9,506 64-byte frames a second each at 8 Mbps with no error; our int8 matrix multiply on the C7x MMA reaches 287 GOPS at n = 256. Source: `data/results/am275-evm.csv`.
