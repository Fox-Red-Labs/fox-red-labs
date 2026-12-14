# LP-AM13E230 files for the sound level meter

Cortex-M33 with FPU on prototype silicon. The clock (32, 100 or 200 MHz), flash wait states and cache are set in `bench/main.c` and read back from the chip into the `bi` struct, which `bench/run.py` checks before it writes a row. SysConfig and linker file come from the SDK's CoreMark example. No board-specific file is kept here. Results: `data/results/am13e230.csv`.
