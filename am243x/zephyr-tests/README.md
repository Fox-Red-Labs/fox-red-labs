# Which upstream Zephyr driver tests run on the LP-AM243's R5F core?

Of 12 upstream suites tried on `lp_am243/am2434/r5f0_0` from Zephyr main (0b2eef3fa, 2026-12-19), kernel timer, kernel threads, spi_loopback, gpio_api_1pin and pwm_api pass 3 of 3 from RAM; uart, counter, gpio_basic_api, i2c and adc fail or hang in each run; CAN and DMA have no node or driver.

Terms: [vocab](../../docs/vocab.md), [FAQ](../FAQ.md). 1 kB = 1,024 bytes.

## The board

| What | Value | Read from |
|---|---|---|
| Chip and core | AM2434, Cortex-R5F core 0 of cluster 0, 800 MHz | `am243x/AGENTS.md` |
| Console | UART0 on the XDS110's first serial port, 115200 | `run.py` |
| Load | RAM only through `am243x/tools/ram_run.js`; `AM243X_BARE=1` starts through a stub that sets the MPU and caches (Zephyr's `lp_am243` image sets neither) | `ram_run.js` header |
| Not on this board | an I2C sensor, an ADC input wired to anything, a pin-to-pin loopback wire | overlays below |

## Ten-minute path

1. Terminal, in this folder: build the eleven (needs the Zephyr checkout and the cross toolchain named in `build.sh`; about 25 minutes the first time).

   ```bash
   am243x/zephyr-tests/buildall.sh
   ```

   You should see `BUILD OK` for 9 names and `BUILD FAIL` for `can` and `dma`; the 12th (`gpio_1pin`) and the latency test are built by hand, below.
2. Terminal: run any of them three times under the probe lock (`FRL_PROBE` is the XDS110 serial).

   ```bash
   FRL_PROBE=<serial> python3 tools/frl/lock.py exec --serial <serial> -- python3 am243x/zephyr-tests/run.py <logdir> timer threads
   ```

   You should see `timer run1 PASS` and a `SUMMARY ... passed 3/3` line.

## One-command build

`buildall.sh` builds eleven; `build.sh <test path> <name>` builds one and picks up `overlays/<name>.overlay` and `.conf`. The other two are `build.sh tests/drivers/gpio/gpio_api_1pin gpio_1pin` and `build.sh tests/benchmarks/latency_measure latency`.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| kernel timer_api | 3 of 3 pass | RAM, 800 MHz | measured | `data/results/am243x.csv` `upstream-test-kernel-timer_api` |
| kernel thread_apis | 3 of 3 pass | RAM | measured | `upstream-test-kernel-thread_apis` |
| spi_loopback | 3 of 3 pass, 83 cases | upstream overlay, McSPI internal loopback | measured | `upstream-test-spi_loopback` |
| gpio_api_1pin | 3 of 3 pass | overlay, red LED pad as output and input | measured | `upstream-test-gpio_api_1pin` |
| pwm_api | 3 of 3 pass | overlay, EPWM0, TISCI clock | measured | `upstream-test-pwm_api` |
| uart_basic_api | 6 of 7 cases, 3 runs | `uart_poll_out` returns in 1 us, test wants 60 | measured | `upstream-test-uart_basic_api` |
| counter_basic_api | 0 cases, 3 runs | no counter device on the board | measured | `upstream-test-counter_basic_api` |
| gpio_basic_api | 3 of 4 suites, 3 runs | one pad, no wire; `gpio_port` needs two pins | measured | `upstream-test-gpio_basic_api` |
| i2c_api | 0 of 2, 3 runs | no GY-271 on the LaunchPad | measured | `upstream-test-i2c_api` |
| adc_api | bus abort at first register write, 3 runs | pinctrl, then power domain added | measured | `upstream-test-adc_api` |
| can, dma | no node, no driver | tree reading | measured | `upstream-test-can_api`, `upstream-test-dma_loop_transfer` |
| thread switch (k_yield) | 0.496 to 0.520 us | `latency_measure`, 41 ns tick | measured | `rtos_task_switch` `zephyr-yield` |

## If you see this

- If you see `Please send characters to serial console` and the log stops, the test waits for a typed byte: `run.py` sends one; a hand-run console must type one.
- If you see `E: Fail to configure pinctrl` or `... device is not ready` for pwm or adc, the driver needs a default pinctrl state; the overlays here name one.
- If you see `Synchronous External Abort @ 0x28001040`, the ADC block is not powered: no overlay fixes it (see the experiment page).

More in [`../FAQ.md`](../FAQ.md).

## Where these facts come from

Mac, macOS 25.5, x86_64; Zephyr main 0b2eef3fa in a worktree on the Seagate disk; Zephyr SDK GCC 14.3.0 cross toolchain; CMSIS v5 module; CCStudio 21.0.1 scripting; checked 2026-12-20. Logs: `am243x/bench/zephyr-upstream-tests/2026-12-20/`. Write-up: `docs/experiments/2026-12-20-am243-zephyr-driver-tests.md`. Data: `data/results/am243x.csv`.
