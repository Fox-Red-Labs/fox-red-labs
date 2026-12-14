# LP-MSPM0G3519 files for the sound level meter

Cortex-M0+, 80 MHz from the PLL; the build uses the SDK's `sysctl_mclk_syspll` SysConfig (32 MHz: `gpio_toggle_output`). Timer header: `mspm0l1306/bench/common/bench_timer.h`. The SPI loopback image `bench/live.c` configures SPI1 and DMA in code on top of that same SysConfig, so no board file is kept here. Results: `data/results/mspm0g3519.csv`, tests `sound_level_*`.
