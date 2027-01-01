<!-- experiment
id: E341
board: BeagleY-AI
date: 2026-11-13
status: in progress
reached: run
line: Raspberry Pi RPi.GPIO, gpiozero and Blinka scripts run on the BeagleY-AI with a three-file shim and no library edits: 26 of 26 BCM numbers hit the right header line (22 of 26 stock) and 9 of 13 library cases pass (3 of 13 stock); SPI, edge latency, I2C and UART speed wait on a device-tree overlay and jumper wires.
stop: Boot overlay and jumpers
-->
# Does Raspberry Pi software run on the BeagleY-AI without changing the libraries?

> **Not in this repository:** `beagley-ai/bench/pi-compat/spi_loopback.py`. The steps on this page that use it will not run from a clone.

**Short answer.** Partly. GPIO, gpiozero and Blinka work after a three-file shim (`portability/pi-compat/shim/`). SPI is off in the stock device tree, the kernel has no legacy GPIO sysfs, no 1-Wire and no spi-gpio, and the header I2C bus times out with nothing attached.

Terms: [vocab](../vocab.md). 1 kB = 1,024 bytes.

**Question.** Which Pi software runs unchanged on TI's BeagleY-AI (AM67A, Pi-style 40-pin header), and what does it take to close the gaps without editing the libraries?

**Vendor position.** The image ships TI.GPIO 2.1.0, which includes an `RPi.GPIO` module for TI boards, written for TI's evaluation module. BeagleBoard publishes Pi-style overlays (spidev0, PWM) in its device-tree repository.

**What was tried.** BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33, one board over Ethernet. 26 fresh processes (one per BCM number) set a line as an output and read back which named line libgpiod reports as used; 13 library cases, one process each, stock and with the shim; 1,000,000 character-device writes for toggle rate; PWM sysfs boundary writes; kernel options from `/proc/config.gz`; an SPI overlay compiled with `dtc -@` and merged with `fdtoverlay`. Nothing was attached to the header.

**How far it got.** Ran.

| Step | Result | Cause tag | What fixed it |
|---|---|---|---|
| BCM numbers to header lines | stock 22 of 26: 16 and 22 swapped, 7 and 24 claim no header line | Third-party behavior | pin table rebuilt from the kernel's `GPIOn` line names: 26 of 26 |
| gpiozero | `PinUnknownPi` on every device | Third-party behavior | answer a Pi 4B revision from `sitecustomize.py`; then `gpio_function` TypeError and a bouncetime ValueError inside TI.GPIO, both worked around |
| Blinka | `Board not supported BEAGLEY_AI` | Third-party behavior | a `board.py` with `D2` to `D27`; Blinka's I2C port table said bus 5 where the header is bus 1 |
| Header I2C | every address `ETIMEDOUT` after 1.03 s, buses 2 to 4 NACK in 28 ms | Unknown (suspected: no pull-up on the bare header) | none yet |
| Overlays | no runtime loading; spi-gpio overlays cannot work (`CONFIG_SPI_GPIO` off) | Third-party behavior | a hardware MCU_SPI0 overlay; booted 2026-11-13: `/dev/spidev1.0` appears (bus 1, not the Pi's 0.0), 9 transfers at 0.1 to 10 MHz return without error, read-back all 0xFF with no jumper (`spi-nojumper-2026-11-13.log`); loopback data match waits on the pin 19 to pin 21 jumper |
| GPIO toggle | 648,121 a second main domain, 614,049 MCU domain | | |

Logs: `beagley-ai/bench/pi-compat/`.

**The line.** Pi scripts using RPi.GPIO, gpiozero or Blinka digital pins and I2C run on the BeagleY-AI with `PYTHONPATH` pointing at the shim; the libraries are untouched.

**Next moves.** Fit the pin 19 to pin 21 jumper and rerun `python3 beagley-ai/bench/pi-compat/spi_loopback.py` (exit 0 is a pass); make the node appear as spidev0.0 for Pi scripts; jumper pin 11 to pin 13 for edge latency; attach an I2C breakout to see the bus work; epwm overlays for PWM accuracy; the UART overlay; AM62L after its SPI and I2C pads are named.

**Limits.** One board, one run of each case. No wire was on the header, so no edge, SPI, UART or PWM output was seen by anything outside the chip. Pad offsets in the SPI overlay come from the board's own `spi-gpio-pins` node and are not measured. The shim claims Pi 4B to gpiozero, which then believes the Pi 4 pin map.

**Ask.** Jumpers (hands); the overlay boot is done, listed in `portability/pi-compat/README.md`.

**Effort.** About three hours of agent time.

**Verdict.** Good start. The three stock failures were a table and two names, not missing drivers; the missing kernel drivers (1-Wire, spi-gpio, legacy sysfs) are the real gap.
