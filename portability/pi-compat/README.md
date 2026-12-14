# Pi compatibility layer for the BeagleY-AI

Terms: [docs/vocab.md](../../docs/vocab.md) (BCM, HAT, RTC, DAC, EVM, NACK, debounce, main domain, device tree, libgpiod, IIO, hwmon, ENXIO, ETIMEDOUT, EINVAL, ERANGE, pull-up, jumper, epwm, configfs, MCU_SPI0). Errors and fixes: [beagley-ai/FAQ.md, Raspberry Pi libraries](../../beagley-ai/FAQ.md). Cause tags: Our mistake, Setup or handling, TI example default, Tool or docs, Chip limit, Third-party behavior, Unknown. Checked 2026-11-13 on a BeagleY-AI (AM67A) with BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33, Python 3.12.9, TI.GPIO 2.1.0, libgpiod 2.1.3, gpiozero 2.0.1, Adafruit Blinka 10.2.0. Results: `beagley-ai/bench/pi-compat/`, rows in `data/results/beagley-ai.csv`.

**What it is.** A small shim, the folder `shim/`, that goes first on `PYTHONPATH`. GPIO scripts run with no edit (`RPi.GPIO`, `gpiozero`, and Blinka's `board` / `digitalio`); `busio.I2C` opens, but no I2C device was read. The libraries are not changed; the shim fixes how they find the board and its pins.

```bash
pip3 install --target /root/compat/site gpiozero adafruit-blinka smbus2 spidev
scp -r portability/pi-compat/shim root@<board address>:/root/compat/
ssh root@<board address> 'PYTHONPATH=/root/compat/shim:/root/compat/site python3 your_pi_script.py'
```

## What the shim fixes

| Stock result | Cause | Shim |
|---|---|---|
| `RPi.GPIO` (TI.GPIO 2.1.0 ships the module) drives the wrong header line for BCM 7, 16, 22 and 24: 22 of 26 numbers right (`rpigpio-map-stock-2026-11-13.log`) | TI's pin table is for TI's EVM (evaluation board), not the BeagleY-AI. | `shim/RPi/GPIO/__init__.py` rebuilds the table from the kernel's line names `GPIO2` to `GPIO27` (`beagley_pins.py`): 26 of 26 |
| `gpiozero` stops with `PinUnknownPi` | it asks `/proc` for a Pi revision. | `shim/sitecustomize.py` answers revision c03111 (a Pi 4B) and selects the `rpigpio` factory |
| `gpiozero` `Button` raises `TypeError` in `gpio_function` | TI.GPIO 2.1.0 does not provide what gpiozero reads here; the shim's own comment says TI.GPIO calls its state dict as a function. No log of the error was saved, so this cause is unconfirmed. | the shim defines `gpio_function` (`shim/RPi/GPIO/__init__.py`) |
| `gpiozero` edge callbacks fail because TI.GPIO rejects a bouncetime of 0 | TI.GPIO rejects "no debounce" (debounce means ignoring contact bounce for a set time after an edge), per the shim's docstring in `shim/RPi/GPIO/__init__.py`. The exact error text was not saved, so the cause is unconfirmed. | the shim passes 1 ms |
| Blinka `import board` raises `Board not supported BEAGLEY_AI` | Blinka detects the board and has no file for it. | `shim/board.py` defines `D2` to `D27`, `SDA`, `SCL`, `MOSI`, `MISO`, `SCLK`, `CE0`, `CE1`, `TX`, `RX`, forces its AM625X chip support and points `busio.I2C` at `/dev/i2c-1` |

Not proven: whether the internal pull-up (a resistor inside the chip that holds an input high) set by `pull_up_down` in `GPIO.setup` takes effect. The edge-detect case sets `pull_up_down=GPIO.PUD_UP` and passes, which shows only that the call does not fail. One run did read an idle input: the gpiozero `Button read` case opens `Button(27)` with nothing attached and logs `idle value 0` (`library-suite-shim-2026-11-13.log`). `Button` uses a pull-up by default, and per gpiozero's documentation its value is 1 when pressed and 0 when the pin reads high, so 0 means the pin read high. That does not prove the pull-up works, because a floating pin (one connected to nothing) can also read high. A Pi script that relies on the pull-up should be tested with a pin held low by a switch and then released.

## Pass and fail, 13 library cases (`beagley-ai/bench/pi-compat/library_suite.py`, one process per case)

Logs: `library-suite-stock-2026-11-13.log` and `library-suite-shim-2026-11-13.log`.

| Case | Stock | With the shim | Reason when it fails |
|---|---|---|---|
| gpiozero LED output | fail | pass | stock: no Pi revision (Third-party behavior) |
| gpiozero Button read | fail | pass | same |
| gpiozero Button `when_pressed` | fail | pass | same |
| gpiozero PWMLED value (software PWM) | fail | pass | same |
| RPi.GPIO BOARD mode output and read | pass | pass | |
| RPi.GPIO edge detect | pass | pass | |
| Blinka `digitalio` output | fail | pass | stock: no board file (Third-party behavior) |
| Blinka `busio.I2C` opens | fail | pass | same |
| `/dev/i2c-1` NACK on an absent address returns ENXIO | fail | fail | the header I2C bus times out after 1,041 ms stock and 1,026 ms with the shim with `ETIMEDOUT` (errno 110) where a NACK (the device does not answer its address) is errno 6; nothing is attached to the header. One guess is that a bus with no pull-up reads as busy; it is untested, and a run with a breakout attached would settle it. Other buses were not saved in a log |
| `/dev/spidev0.0` exists | fail | fail | SPI is off in the stock device tree. `beagley-pi-spi0.dtso` below turns it on |
| PWM class in sysfs | pass | pass | the log shows 6 pwmchips; how many outputs they have and whether any reach the header was not saved. The case only checks that `/sys/class/pwm/pwmchip1` is a directory. The kernel config shows `PWM_SYSFS` not set, and nothing saved explains why the class is there anyway |
| `/sys/class/gpio` (legacy numbering) | fail | fail | the kernel has `CONFIG_GPIO_SYSFS` off; use libgpiod. |
| 1-Wire (`/sys/bus/w1`, DS18B20) | fail | fail | no w1-gpio driver in the kernel (`W1_MASTER_GPIO` not set). |

## Device-tree overlays

The kernel has no `CONFIG_OF_OVERLAY` and no configfs overlay interface. U-Boot applies overlays at boot from `name_overlays` in `/run/media/BOOT-mmcblk1p1/uEnv.txt` (the card's boot partition, now `ti/k3-am67a-beagley-ai-edgeai-apps.dtbo`). So an overlay is a file in `/boot/dtb/ti/` plus a word in that line, then a reboot. The cause is the image's kernel configuration. Configfs is a kernel interface that lets software create kernel objects from files.

`boards/beagley-ai/beagley-pi-spi0.dtso` turns on the SoC's MCU_SPI0 (the SPI controller in the MCU domain) on header pins 19, 21, 23 and 24 with a `spidev` child, which is what Pi software expects at `/dev/spidev0.0`. BeagleBoard's own `spi0-1cs` and `spi0-2cs` overlays use the bit-banged `spi-gpio` node and cannot work on this image: `CONFIG_SPI_GPIO` is not set. The overlay was compiled with `dtc -@` and merged with `fdtoverlay` as a check; no log of that was saved. It was booted on 2026-11-13, with `uEnv.txt` backed up as `uEnv.txt.bak` and `ti/beagley-pi-spi0.dtbo` added to `name_overlays`. The board came back on SSH and `/dev/spidev1.0` exists. The controller registers as SPI bus 1, so a Pi script that opens `/dev/spidev0.0` needs that path pointed at `spidev1.0`; this is not done. To undo the overlay, run `cp uEnv.txt.bak uEnv.txt` in the boot partition and reboot.

With no jumper, 9 transfers (0.1, 1 and 10 MHz) returned without error and every read-back byte was 0xFF (`beagley-ai/bench/pi-compat/spi-nojumper-2026-11-13.log`). Pad offsets come from the board's own `spi-gpio-pins` node, so the pad choice is a read of the vendor file, not a measurement.

## Kernel drivers a Pi HAT leans on (`kernel-config-2026-11-13.txt`)

Present (symbol set in the kernel configuration file): ds1307 and pcf8563 RTCs (real-time clock chips), wm8960 and tlv320aic3x audio codecs, mcp251xfd CAN, i2c-gpio, pwm-fan, ads1015, pca953x, lm75 and ina2xx hwmon, the IIO core, goodix and edt-ft5x06 touch, USB audio, gpio-keys, leds-gpio, i2c-dev, spidev (module), the gpio character device.
Absent: pcf8523 RTC, pcm5102a and pcm512x DACs (audio digital-to-analog converters, as on a HiFiBerry DAC HAT), mcp251x CAN, sc16is7xx UART, w1-gpio and w1-therm, gpio-ir, spi-gpio, sht4x, max6675, dht11, BMP280/BME280 IIO drivers, mcp3422, mcp320x, ads1115, ads7950, the SSD1307 and ST7735 and ILI9341 display drivers, hts221, sht3x, adxl345, mpu6050, vl53l0x, pca9685, mcp23s08, max31855, enc28j60, ads7846, uinput. Why the image leaves them out is not recorded. These are kernel drivers, so no overlay or Python shim supplies them; most userspace Pi libraries (Adafruit CircuitPython sensor and display drivers) talk to the bus through `i2c-dev` and `spidev` and do not need them. Building the missing modules needs the matching kernel source and is not started; whether the image carries it was not checked.

## What is tested

Each row says what was measured and what was not.

| Block | Measured | Not yet (reason) |
|---|---|---|
| GPIO toggle | 648,121 toggles per second on a main-domain line (a pin on the chip's main domain; gpiochip3 line 8, header pin 11), 614,049 on an MCU-domain line (gpiochip1 line 7, header pin 16), character device, C (`gpio-toggle-2026-11-13.log`; rows `gpio-cdev-v2-c-main-gpio1-line8` and `gpio-cdev-v2-c-mcu-gpio0-line7` in `data/results/beagley-ai.csv`) | edge latency, edge count at rate: need a jumper pin 11 to pin 13 |
| PWM sysfs | write and read-back semantics (`pwm-pwmchip1*-2026-11-13.log`): the period file accepts 1 ns and a duty above the period without error; the readback returns the value written, which says nothing about what the pin does (accuracy not measured); periods of 1 s and over return EINVAL or ERANGE | period and duty accuracy: the header pads are GPIO until an epwm overlay (a device-tree overlay that routes a PWM output to a pad) is loaded, and a capture needs a jumper (a wire between two header pins) |
| I2C throughput | none | header bus times out with nothing attached; needs a breakout |
| SPI throughput | none | loopback jumper pin 19 to pin 21 (overlay booted; transfers run, data match untested) |
| UART at speed | none | the header UART pads are GPIO in the stock tree; overlay and a jumper pin 8 to pin 10 |

## What is not tested yet, and how to finish it

To finish the GPIO edge, SPI and I2C tests you need three wires and one breakout:

1. Jumper header pin 11 (GPIO17) to pin 13 (GPIO27). This allows the edge latency and edge count tests.
2. Jumper pin 19 (MOSI, GPIO10) to pin 21 (MISO, GPIO9), then run `python3 spi_loopback.py` on the board. This checks that SPI data matches.
3. Connect one I2C breakout to pin 3 (SDA, GPIO2), pin 5 (SCL, GPIO3), pin 1 (3.3 V) and pin 6 (ground). This allows the I2C throughput test and shows whether the header bus still times out.
