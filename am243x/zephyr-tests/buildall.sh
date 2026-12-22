#!/bin/bash
# Build the eleven tests. Output names are the ids used in run.py and in data/results/am243x.csv.
H=$(cd "$(dirname "$0")" && pwd)
while read S O; do $H/build.sh $S $O; done <<'L'
tests/drivers/uart/uart_basic_api uart
tests/drivers/counter/counter_basic_api counter
tests/drivers/spi/spi_loopback spi_loopback
tests/kernel/timer/timer_api timer
tests/kernel/threads/thread_apis threads
tests/drivers/gpio/gpio_basic_api gpio
tests/drivers/i2c/i2c_api i2c
tests/drivers/pwm/pwm_api pwm
tests/drivers/adc/adc_api adc
tests/drivers/can/api can
tests/drivers/dma/loop_transfer dma
L
