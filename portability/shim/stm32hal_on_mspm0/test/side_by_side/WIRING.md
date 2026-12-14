# Side-by-side wiring: one SSD1306 OLED on I2C, on each board in turn

One 0.96 inch 128x64 SSD1306 I2C module (address 0x3C) goes on the NUCLEO-G071RB, then the same module on the LP-MSPM0G3507. Four wires each. Power both boards off USB; no other supply.

Build and run: `test/side_by_side/assemble.sh`, then `test/side_by_side/run_both.sh` (this folder). Both boards on USB, wired as below, before it flashes anything.

## NUCLEO-G071RB (ST)

| OLED module pin | Goes to | Signal |
|---|---|---|
| VCC | CN6 pin 4 (3V3) | 3.3 V |
| GND | CN6 pin 6 (GND) | ground (CN5 pin 7 is also GND) |
| SCL | CN5 pin 10 (D15, PB8) | I2C1_SCL |
| SDA | CN5 pin 9 (D14, PB9) | I2C1_SDA |

Console: nothing to wire. USART2 on PA2 and PA3 reaches the ST-Link's virtual COM port through the board's solder bridges SB16 and SB18, which are ON as shipped.

Source of the labels: ST UM2324 Rev 5 (STM32 Nucleo-64 boards MB1360), Table 12 "ARDUINO connector pinout": CN6 pin 4 3V3, pins 6 and 7 GND; CN5 pin 10 SCL/D15 = PB8 = I2C_1_SCL, pin 9 SDA/D14 = PB9 = I2C_1_SDA, pin 7 GND; Table 8 for SB16 and SB18. Read from the public PDF on 2026-12-10.

## LP-MSPM0G3507 (TI)

| OLED module pin | Goes to | Signal |
|---|---|---|
| VCC | J1 pin 1 (3V3) | 3.3 V |
| GND | J2 pin 20 (GND) | ground (J3 pin 22 is also GND) |
| SCL | J4 pin 37 (PA31) | I2C0 SCL (the port's I2C1) |
| SDA | J4 pin 38 (PA28) | I2C0 SDA (the port's I2C1) |

Console: nothing to wire. The port puts USART2 on UART0, PA10 (J4 pin 34) and PA11 (J4 pin 33), which the on-board XDS110 carries to the USB virtual COM port. Leave the jumpers J101 (all nine), J21 and J22 as shipped.

Where the pins come from: `frl port` chose PB8 -> PA31 and PB9 -> PA28, USART2 -> UART0 (its report, `PORT-REPORT.md`, "Pins mapped" table); the pin numbers and the 3V3 and GND positions come from the header table in `data/boardviz/mspm0g3507.json`, which `cubemx/afdb/mspm0g3507.json` reads for the report. I checked them against the silkscreen of TI's public board drawing in the LP-MSPM0G3507 user's guide (SLAU873E; the copy in `mspm0g3507/example-sweep/img/`): column J4 reads, top to bottom, PB4 (40), PB1, PA28 (38), PA31 (37), PB20; J1 top is 3V3 (pin 1); J2 top is GND (pin 20). The numbering is the BoosterPack one, 1 to 40 across J1, J2, J3 and J4.

## Pull-ups

I2C needs a pull-up resistor on each of SDA and SCL. The module's own are the ones to rely on: most 0.96 inch modules carry 4.7 k to 10 k resistors from SDA and SCL to VCC, which is right for 400 kHz on short wires (under 20 cm). The program also turns on the STM32's internal pull-up (about 40 k, too weak alone for 400 kHz); on the TI side the layer's own set-up of the pin decides, and was not read for this table. Neither UM2324's pin table nor the TI pin map lists a board pull-up on these pins.

Check before the first run, with the module wired to 3V3 and GND and the board unpowered: a meter from SDA to VCC and from SCL to VCC should read a few kilohms (4.7 k to 10 k). Open circuit means this module has none: put 4.7 k from each of SDA and SCL to 3V3. Use one module per board: two on one bus answer at the same address (0x3C).

## What the console should show

Wired: `SBS oled=present addr=0x3C`, four `SBS crc` lines, `SBS ms ...`, `SBS i2cerr=0`, `SBS 6 of 6`. Unwired: `SBS oled=absent` and `SBS 3 of 3`. Then a line `SBS alive N` every 5 seconds, and the screen counter advances once a second so a camera can photograph it.
