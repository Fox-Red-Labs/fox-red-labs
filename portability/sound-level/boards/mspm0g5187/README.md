# LP-MSPM0G5187 files for the sound level meter

Cortex-M0+, 80 MHz from the PLL, same SysConfig source as the G3519 for the timing image. `mic.syscfg` configures the onboard microphone's I2S input and DMA for `bench/mic.c`, with the I2S block copied from TI's `device_uac_microphone_i2s` example (it also carries the alarm listener's NPU, UART and button settings, which the sound level image does not use). Results: `data/results/mspm0g5187.csv`.
