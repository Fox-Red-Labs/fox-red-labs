# Light box wiring: LP-MSPM33C321A

The `--radio-stacked` rows below are wired and run at a front door (2026-11-29 and 2026-11-30); the other two builds' rows (the jumper layouts) were checked against files and a SysConfig run on 2026-11-28 and have not been wired. The last column says what each row was checked against. `build.sh` has three builds (see [README.md](README.md)): the recommended `--radio-stacked`, then `--no-audio` and the default build, which share the second table. Each row's pin names are what the pin file holds after the build script's patch for that build.

If you build the recommended way (`--radio-stacked`), only the first table matters; the later tables are for the two jumper builds. Terms: header 1 is J1 to J4 and header 2 is J5 to J8. The LaunchPad has two 40-pin BoosterPack headers. Header 1 (J1 to J4, pins 1 to 40) carries the Audio pack in the default build and is free in the other two. Header 2 (J5 to J8) is the second set; the board prints its pins as 41 to 80, which is header-2 pin number plus 40. J5 is pins 41 to 50, J6 is 51 to 60, J7 is 61 to 70, J8 is 71 to 80. This repo's arrival plan uses the same labels (`docs/arrivals/mspm33c321a.md`: "J5 pin 42 (PA24)", "J7 pin 64 (PB26)", "J8 pin 79 (PA8)"), and they match the board file below.

Sources used:

- **SysConfig**: `lightbox.syscfg` accepted by SysConfig 1.28.0 for this device and SDK 1.04.00.00 with no pin conflict, and generated the IOMUX function named in the row (the name is in the generated `ti_msp_dl_config.h`).
- **Board file**: `/Applications/ti/mspm33_sdk_1_04_00_00/source/ti/boards/.meta/LP_MSPM33C321A.syscfg.json`, which maps each header pin to its chip pin. The second header is its "BoosterPack Standard Header 2".
- **Silk**: the printed J-number and pin number, read from the board picture `docs/arrivals/img/source-mspm33c321a-slau969.png` (SLAU969 Figure 4-2) and cross-checked against the arrival plan's labels.
- **Radio pins**: `mspm0g5187/radio/README.md`, section "Wiring", for the BP-CC1407P-9-FE.

## Recommended since 2026-11-28: radio pack plugged on (`build.sh --radio-stacked`)

No BOOSTXL-AUDIO is fitted (`--radio-stacked` implies `--no-audio`), so header 1 (J1 to J4) is free. The BP-CC1407P-9-FE plugs straight onto header 2 (J5 to J8), its pin 1 (3V3) on J5 pin 41 (3V3): the pack has male and female headers and is made to stack (`mspm0g5187/radio/`, the pack's picture sheet). Its clock, data and chip-select pins (7, 15, 14, 18) are header 2's own SPI pins (PB18, PB17, PB19, PA29), from the board file. The two field connections move to header 1.

| Signal | Chip pin | LaunchPad header pin | Other end | Source |
|---|---|---|---|---|
| Radio clock, data in, data out, chip select | PB18, PB17, PB19, PA29 | J5 pin 47 (PB18), J6 pin 55 (PB17), J6 pin 54 (PB19), J6 pin 58 (PA29) | The pack's pins 7, 15, 14, 18, by plugging it on | Board file header 2 pins 7, 15, 14, 18; SysConfig (UC2) |
| Radio RESET_N | PB3, plain output | J8 pin 76 (PB3) | The pack's pin 36, by plugging it on | Board file header 2 pin 36; SysConfig (`RADIO_RST_PIN`, pin 3) |
| Radio SPI_INT | PA25, input with interrupt | J7 pin 63 (PA25) | The pack's pin 23, by plugging it on | Board file header 2 pin 23; SysConfig (`RADIO_INT_IRQ_PIN`, pin 25) |
| Pixel data | PB8, UC13_0 PICO | J2 pin 15 (PB8) | 220 to 470 ohm resistor, then the string's green data wire | Board file header 1 pin 15; SysConfig (`IOMUX_PINCM25_PF_UC13_0_PICO`) |
| Pixel ground | none | J2 pin 20 (GND) | The box's ground connector (supply minus, string white) | Board file header 1 pin 20 |
| Approach input (high = someone near) | PC16, plain input, pull-down on | J2 pin 11 (PC16) | Radar J2 pin 6 (DCA_LP_HOST_INTR_1), or a PIR sensor's output | Board file header 1 pin 11; SysConfig (`APPROACH_IN_PIN`, GPIOC pin 16) |
| Approach sensor ground | none | J3 pin 22 (GND) | Radar J2 pin 7 (GND), or the PIR's ground | Board file header 1 pin 22 |

Leave open: J1 pin 7 (PB31) and J2 pin 14 (PB14), which the pixel SPI claims as its clock and data-in. A PIR sensor that needs 5 V can take it from J3 pin 21 (5V).

The pixel data and ground land on the same labels the LP-MSPM0G3507 used for this string: J2 pin 15 (PB8) and J2 pin 20 (GND).

Unknown until it is tried: how the pack's other pins behave on header 2. Its DIO0 to DIO7 lines land on PB23, PB22, PB26, PB25, PA24, PA30, PC25 and others (read from the pack's silkscreen picture, not from a pin table), and this build leaves every one of those chip pins unconfigured. The jumper layout in the next section is the fallback: build without `--radio-stacked`.

## Fallback: wires to add when the radio is on jumpers (`--no-audio` and the default build)

The Audio pack stays on header 1 only in the default build.

| Signal | Chip pin | LaunchPad header pin | Other end | Source |
|---|---|---|---|---|
| Radio SCLK (clock) | PB18, UC2 SCLK | J5 pin 47 (PB18) | Radio pin 7, SCLK | SysConfig (`IOMUX_PINCM44_PF_UC2_SCLK`); board file header 2 pin 7; silk; radio table |
| Radio PICO (data into the radio) | PB17, UC2 PICO | J6 pin 55 (PB17) | Radio pin 15, PICO | SysConfig (`IOMUX_PINCM43_PF_UC2_PICO`); board file header 2 pin 15; silk; radio table |
| Radio POCI (data out of the radio) | PB19, UC2 POCI | J6 pin 54 (PB19) | Radio pin 14, POCI | SysConfig (`IOMUX_PINCM45_PF_UC2_POCI`); board file header 2 pin 14; silk; radio table |
| Radio CS_N (chip select) | PA29, plain output | J6 pin 58 (PA29) | Radio pin 18, CS_N | SysConfig (`RADIO_CS_PIN`, GPIOA pin 29); board file header 2 pin 18, comment "SPI CS (Wireless)"; radio table |
| Radio RESET_N | PA28, plain output | J6 pin 57 (PA28) | Radio pin 36, RESET_N | SysConfig (`RADIO_RST_PIN`, GPIOA pin 28); board file header 2 pin 17; radio table |
| Radio SPI_INT ("I have data") | PA26, input with interrupt, falling edge | J6 pin 51 (PA26) | Radio pin 23, SPI_INT | SysConfig (`RADIO_INT_IRQ_PIN`, GPIOA pin 26); board file header 2 pin 11; radio table |
| Radio 3.3 V | none | J5 pin 41 (3V3) | Radio pin 1, 3V3 | Board file header 2 pin 1; silk |
| Radio ground | none | J6 pin 60 (GND) | Radio pin 20, GND | Board file header 2 pin 20; silk |
| Pixel data, to the string through the 330 ohm resistor | PB22, UC13_0 PICO | J7 pin 67 (PB22) | Resistor, then the string's data-in wire | SysConfig (`IOMUX_PINCM50_PF_UC13_0_PICO`); board file header 2 pin 27; silk |
| Pixel ground, to the string's 12 V supply ground | none | J7 pin 62 (GND) | Supply ground and string ground, one common point | Board file header 2 pin 22; silk |
| Approach input (high = someone near) | PC10, plain input, pull-down on | J5 pin 43 (PC10) | The radar board's approach output, or a PIR sensor's output pin. 3.3 V logic | SysConfig (`APPROACH_IN_PIN`, GPIOC pin 10); board file header 2 pin 3; silk |
| Approach sensor ground | none | the box's ground connector (or J6 pin 60 (GND)) | Radar or PIR ground | Board file header 2 pin 20; silk |

Pins the image configures but that need no wire:

| Chip pin | Header pin | Why |
|---|---|---|
| PB23, UC13_0 SCLK | J7 pin 68 (PB23) | The pixel SPI must claim a clock pin. Leave it open. The waveform is on PB22 |
| PB5, UC13_0 POCI | J8 pin 78 (PB5) | The pixel SPI claims a data-in pin. Leave it open, and do not wire an output to it |

Wire ends on the radio: pins 1 to 10 run down the left outer row, pins 11 to 20 run up the right outer row (20 at the top), pins 23 and 36 are in the inner rows (23 is the 3rd socket down the left inner row, 36 the 5th down the right inner row). Source: the radio README above.

The radio needs a common ground with the LaunchPad and nothing else; its 3.3 V comes from J5 pin 41. The radar board and the 12 V supply are separate supplies: tie their grounds to the LaunchPad ground, never their power to it.

## Pins the Audio pack uses on header 1, and the pins the image uses there

Do not put a jumper wire into any of these.

| BoosterPack pin | Chip pin | Used by | Source |
|---|---|---|---|
| 1 | 3V3 | Pack power | `data/boosterpacks.json` (SLAU670A) |
| 21 | 5V | Pack power (pad only) | same |
| 20, 22 | GND | Pack ground | same |
| 7 | PB31 | DAC8311 SCLK, driven by the image | `lightbox.syscfg`; `halloween.syscfg`; board file header 1 pin 7 |
| 12 | PB29 | DAC8311 SYNC (chip select), driven by the image | same, header 1 pin 12 |
| 15 | PB8 | DAC8311 DIN, driven by the image | same, header 1 pin 15 |
| 13 | PB28 | Amplifier shutdown line, driven by the image | same, header 1 pin 13 |
| 5 | PA21 | Microphone power on the pack. **Never drive.** Not used by this image | See the trap below |
| 6 | PA22 | Microphone output. Not used by this image | `data/boosterpacks.json` |
| 19, 30 | PB9, PC2 | Alternate audio paths of the pack (PWM audio, the board's own DAC); not in the default setting | `data/boosterpacks.json` |
| 26, 31, 38, 39 | PB27, PC22, PC18, PC29 | Alternate resistor positions on the pack (alternates for 6, 5, 13, 19) | same; board file header 1 |
| 40 | PC17 | Not on the pack. Button S2 (through J4) steps the mode | `docs/arrivals/mspm33c321a.md`; `lightbox.syscfg` |
| 2 | PA18 | Not on the pack. Button S1 (through J3, the bootloader-invoke line) plays the next song | same |
| 33, 34 | PA11, PA10 | Not on the pack. The backchannel serial port (console) | `lightbox.syscfg`; board file |

Pack pins 8 to 11, 14, 16 to 18, 23 to 25, 27 to 29 and 32 to 37 are not connected to the pack's header (`data/boosterpacks.json`), so nothing on the pack uses them. They are still under the pack.

## The traps

- **BoosterPack pin 5 and PA21: never drive.** On this LaunchPad pin 5 is not wired to the chip (resistor R21 is not fitted) and PA21 is the VREF- pin, tied to ground through R10. The image never configures PA21. Source: `portability/boosterpacks/audio/halloween/README.md`, section "Microphone", and `halloween.syscfg`.
- **The pack's microphone is not used.** The Jack-o'-Lantern Jukebox listens with it; the light box does not. No wire from pin 8 to pin 5 is needed or wanted.
- **PB30 (BoosterPack pin 8)** is left unconfigured for the same reason.
- **Shunts on the board:** the RGB LED shunts (J7 to J9: PA2, PC26, PC27) and the red LED shunt J6 (PA0) put LEDs on header-2 pins J6 pin 53 (PA2), J8 pins 71 and 72 (PC27, PC26) and J5 pin 50 (PA0). The wires above avoid all four. Source: `docs/arrivals/mspm33c321a.md`, step 1, and the board file.
- **Pin 56 on J6 is NRST.** Do not use it as a signal.

## Does the Audio pack leave these pins reachable?

Yes for every wire above, because none of them is on header 1. The Audio pack sits on header 1 (J1 to J4) and covers it; header 2 (J5 to J8) is at the other end of the board, beside the mikroBUS socket, and the pack does not reach it. That is why the jumper builds put everything new on header 2.

Settled by the door build (`--radio-stacked`): header 2's pins are fitted on this unit and the plugged-on pack runs on them (radio SPI, reset and interrupt), the pixel data on J2 pin 15 (PB8) drives a 12 V string with no level shifter, and J2 pin 11 (PC16) read a radar trip.

Still unknown:

1. Whether the Audio pack has pass-through sockets on top (`data/boosterpacks.json` says "Not stated in SLAU670A"). The door build does not use the Audio pack.
2. Whether any header-2 pin used here has an on-board load beyond the four shunted LED pins. The LaunchPad schematic was not read; only the board file and the picture were. The radio runs on PB17, PB18 and PB19 without a fault, which is all that is known.
3. The radar board's output level: the box reads J2 pin 6 as high on a trip, but no meter reading of 3.3 V was taken. A PIR sensor with a 3.3 V output would fit the same input (not tried).
