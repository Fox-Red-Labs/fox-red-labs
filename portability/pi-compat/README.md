# Pi compatibility layer for the BeagleY-AI

Terms: [docs/vocab.md](../../docs/vocab.md). Checked 2026-11-13 on a BeagleY-AI (AM67A) with BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33, Python 3.12.9, TI.GPIO 2.1.0, libgpiod 2.1.3, gpiozero 2.0.1, Adafruit Blinka 10.2.0. Results: `beagley-ai/bench/pi-compat/`, rows in `data/results/beagley-ai.csv`.

**What it is.** A folder of three small Python files, `shim/`, that goes first on `PYTHONPATH`. Raspberry Pi scripts then run with no edit: `RPi.GPIO`, `gpiozero` and Blinka's `board` / `digitalio` / `busio`. The libraries are not changed; the shim fixes how they find the board and its pins.

```bash
pip3 install --target /root/compat/site gpiozero adafruit-blinka smbus2 spidev
scp -r portability/pi-compat/shim root@<board address>:/root/compat/
ssh root@<board address> 'PYTHONPATH=/root/compat/shim:/root/compat/site python3 your_pi_script.py'
```

## What the shim fixes

| Stock result | Cause | Shim |
|---|---|---|
| `RPi.GPIO` (TI.GPIO 2.1.0 ships the module) drives the wrong header line for BCM 7, 16, 22 and 24: 22 of 26 numbers right | TI's pin table is the EVM's, not the BeagleY-AI's | `shim/RPi/GPIO/__init__.py` rebuilds the table from the kernel's line names `GPIO2` to `GPIO27` (`beagley_pins.py`): 26 of 26 |
| `gpiozero` stops with `PinUnknownPi` | it asks `/proc` for a Pi revision | `shim/sitecustomize.py` answers revision c03111 (a Pi 4B) and selects the `rpigpio` factory |
| `gpiozero` `Button` raises `TypeError` in `gpio_function` | TI.GPIO calls its own state dict as a function | the shim defines `gpio_function` |
| `gpiozero` edge callbacks raise `bouncetime must be an integer greater than 0` | TI.GPIO rejects "no debounce" | the shim passes 1 ms |
| Blinka `import board` raises `Board not supported BEAGLEY_AI` | Blinka detects the board and has no file for it | `shim/board.py` defines `D2` to `D27`, `SDA`, `SCL`, `MOSI`, `MISO`, `SCLK`, `CE0`, `CE1`, `TX`, `RX`, forces its AM625X chip support and points `busio.I2C` at `/dev/i2c-1` |

Not fixed by the shim: TI.GPIO ignores `pull_up_down` in `GPIO.setup` (a warning, the input floats), so a Pi script that relies on the internal pull-up needs an external one.

## Pass and fail, 13 library cases (`beagley-ai/bench/pi-compat/library_suite.py`, one process per case)

| Case | Stock | With the shim | Reason when it fails |
|---|---|---|---|
| gpiozero LED output | fail | pass | stock: no Pi revision |
| gpiozero Button read | fail | pass | same |
| gpiozero Button `when_pressed` | fail | pass | same |
| gpiozero PWMLED value (software PWM) | fail | pass | same |
| RPi.GPIO BOARD mode output and read | pass | pass | |
| RPi.GPIO edge detect | pass | pass | |
| Blinka `digitalio` output | fail | pass | stock: no board file |
| Blinka `busio.I2C` opens | fail | pass | same |
| `/dev/i2c-1` NACK on an absent address returns ENXIO | fail | fail | the header I2C bus times out after 1.03 s with `ETIMEDOUT` (errno 110); buses 2 to 4 answer a NACK in 28 ms. Nothing is attached to the header. A bus with no pull-up reads as busy; confirm with a breakout attached (ask below) |
| `/dev/spidev0.0` exists | fail | fail | SPI is disabled in the stock device tree; `beagley-pi-spi0.dtso` below |
| PWM class in sysfs | pass | pass | 6 chips, 9 outputs, none routed to the header by default |
| `/sys/class/gpio` (legacy numbering) | fail | fail | the kernel has no `CONFIG_GPIO_SYSFS`; use gpiod |
| 1-Wire (`/sys/bus/w1`, DS18B20) | fail | fail | no w1-gpio driver in the kernel |

## Device-tree overlays

The kernel has no `CONFIG_OF_OVERLAY` and no configfs overlay interface. U-Boot applies overlays at boot from `name_overlays` in `/run/media/BOOT-mmcblk1p1/uEnv.txt` (the card's boot partition, now `ti/k3-am67a-beagley-ai-edgeai-apps.dtbo`). So an overlay is a file in `/boot/dtb/ti/` plus a word in that line, then a reboot.

`boards/beagley-ai/beagley-pi-spi0.dtso` turns on the SoC's MCU_SPI0 on header pins 19, 21, 23 and 24 with a `spidev` child, which is what Pi software expects at `/dev/spidev0.0`. BeagleBoard's own `spi0-1cs` and `spi0-2cs` overlays use the bit-banged `spi-gpio` node and cannot work on this image: `CONFIG_SPI_GPIO` is not set. The overlay compiles with `dtc -@` and merges into the board's base tree with `fdtoverlay` (checked on the board); booted 2026-11-13 (uEnv.txt backed up as `uEnv.txt.bak`): the board came back on SSH and `/dev/spidev1.0` exists; the controller registers as SPI bus 1, so Pi scripts that open `/dev/spidev0.0` need that path pointed at spidev1.0 (not done). With no jumper, 9 transfers (0.1, 1, 10 MHz) returned without error and every read-back byte was 0xFF (`beagley-ai/bench/pi-compat/spi-nojumper-2026-11-13.log`). Pad offsets come from the board's own `spi-gpio-pins` node, so the pad choice is a read of the vendor file, not a measurement.

## Kernel drivers a Pi HAT leans on (`kernel-config-2026-11-13.txt`)

Present (symbol set in `/proc/config.gz`): ds1307 and pcf8563 RTCs, wm8960 and tlv320aic3x audio codecs, mcp251xfd CAN, i2c-gpio, pwm-fan, ads1015, pca953x, lm75 and ina2xx hwmon, the IIO core, goodix and edt-ft5x06 touch, USB audio, gpio-keys, leds-gpio, i2c-dev, spidev (module), the gpio character device.
Absent: pcf8523 RTC, pcm5102a and pcm512x DACs (HiFiBerry DAC), mcp251x CAN, sc16is7xx UART, w1-gpio and w1-therm, gpio-ir, spi-gpio, sht4x, max6675, dht11, BMP280/BME280 IIO drivers, mcp3422, mcp320x, ads1115, ads7950, the SSD1307 and ST7735 and ILI9341 display drivers, hts221, sht3x, adxl345, mpu6050, vl53l0x, pca9685, mcp23s08, max31855, enc28j60, ads7846, uinput. These are kernel modules, so no overlay or Python shim supplies them; most userspace Pi libraries (Adafruit CircuitPython sensor and display drivers) talk to the bus through `i2c-dev` and `spidev` and do not need them. Building the missing modules needs the matching kernel source (`/lib/modules/6.12.33-g336b1a0a004d/build` is present) and is not started.

## Building blocks (driver quality standard, classes normal and boundaries)

| Block | Measured | Not yet (reason) |
|---|---|---|
| GPIO toggle | 648,121 toggles per second on a main-domain line, 614,049 on an MCU-domain line, character device, C (`gpio-toggle-2026-11-13.log`) | edge latency, edge count at rate: need a jumper pin 11 to pin 13 |
| PWM sysfs | write and read-back semantics (`pwm-pwmchip1*-2026-11-13.log`): the period file accepts 1 ns and a duty above the period without error; readback returns the request, not what the counter does; periods of 1 s and over return EINVAL or ERANGE | period and duty accuracy: the header pads are GPIO until an epwm overlay is loaded, and a capture needs a jumper |
| I2C throughput | none | header bus times out with nothing attached; needs a breakout |
| SPI throughput | none | loopback jumper pin 19 to pin 21 (overlay booted; transfers run, data match untested) |
| UART at speed | none | the header UART pads are GPIO in the stock tree; overlay and a jumper pin 8 to pin 10 |

## Asks (decision and hands)

1. Done 2026-11-13: `ti/beagley-pi-spi0.dtbo` is in `name_overlays` in `uEnv.txt` (backup `uEnv.txt.bak` beside it); rollback is `cp uEnv.txt.bak uEnv.txt`.
2. NEEDS YOU: jumper header pin 11 (GPIO17) to pin 13 (GPIO27), and pin 19 (MOSI, GPIO10) to pin 21 (MISO, GPIO9), then `python3 spi_loopback.py` on the board. One I2C breakout on pin 3 (SDA, GPIO2), pin 5 (SCL, GPIO3), pin 1 (3.3 V) and pin 6 (ground).
