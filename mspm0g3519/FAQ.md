# TI LP-MSPM0G3519 LaunchPad on a Mac: errors and fixes

> **Not in this repository:** `ports/uart-update-g3519/host/software_por.py`. The steps on this page that use it will not run from a clone.

Terms: [docs/vocab.md](../docs/vocab.md). 1 kB = 1,024 bytes. Measured on the board, 2026-10-08.

## Connecting and flashing

### Can the MSPM0G3519 be flashed with OpenOCD from a Mac?

Yes. The xPack OpenOCD 0.12.0-7 build used elsewhere in this repo has no MSPM0G3519 in its part table, and prints `Unidentified PART[0x1508]/variant[0x16], unknown DeviceID[0xbba9]. Attempting to proceed as mspm0x.`, but then programs the board: a 600-byte blink took 0.6 s to program and verify (the first run after a UniFlash load took 20.6 s because OpenOCD's CRC check timed out before it fell back to a byte compare). Zephyr's `west flash` for this board uses the same OpenOCD and worked. If you see the "Unidentified PART" line, ignore it.

### DSLite says a firmware update is required for the XDS110 probe. What now?

A new board can ship with probe firmware 3.0.0.31, and UniFlash 9.6's command line stops with `A firmware update is required for the XDS110 probe` and error -264. Run `xdsdfu -e` to see the firmware. If it is below 3.0.0.43, from `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/` run `./xdsdfu -I <serial> -m`, then `./xdsdfu -I 00000000 -f firmware_3.0.0.43.bin -s <serial> -r`. The probe's serial number reads 00000000 only while the update runs. The update changes the probe, not the chip.

### UniFlash stops with `Error -260 ... An attempt to connect to the XDS110 failed` although `xdsdfu -e` lists the board. What now?

Run the command again, with nothing else using UniFlash's debug server: another program was using it at that moment (here, other boards being flashed in parallel). Run the command again; a retry loop of up to six tries, a few seconds apart, always got through.

### OpenOCD says `Unknown Device ID[0x0], cannot identify target` and `auto_probe failed`. What now?

OpenOCD could not read the chip's identity, so it refused to program: load any program with UniFlash (`dslite.sh --mode flash ...`), and it can read and program again. The same read returns zeros with UniFlash's `DSLite memory` too, so it comes from the chip's state after some programs have run, not from OpenOCD. It appeared after the timing image ran and intermittently between CoreMark runs.

### OpenOCD reads of RAM keep restarting my program on the MSPM0G3519. How do I read results from a running image?

Every OpenOCD connect through the on-board XDS110 resets this board, so a poll loop that opens OpenOCD each few seconds restarts the image each time and the counters never advance. DSLite's `memory` command (`DSLite memory -c <ccxml> -r 0x20200000,64 -s 8 -o out.bin`) reads RAM without a reset, so the program keeps running. It worked for a 95-second MP3 decode run polled every few seconds (2026-10-21). A DSLite flash starts the image by itself.

### DSLite says "Connection to MSPM0 core failed" after a Zephyr image was flashed to the G3519. What now?

Pulse nRST first, then flash: a running Zephyr image leaves the core hidden from the debugger, and DSLite then reports the connection failure. A running Zephyr image leaves the core hidden from the debugger (OpenOCD says "Could not find MEM-AP"). If you see this, pulse nRST first (`openocd ... -c init -c mspm0_board_reset -c shutdown`), then flash; `portability/zephyr-mspm0/flash.sh <image.hex>` does the pulse, a flash from a `.bin` padded to a multiple of 8 bytes, and a second pulse. DSLite also refuses a block whose length is not a multiple of 8 ("Length of block is 14860, but it should be divisible by 8"). `portability/zephyr-mspm0/README.md`, checked 2026-10-24.

### `frl.py run` stops with FRL-E021 (SysConfig) or FRL-E020 (openocd not found) on the G3519. What now?

FRL-E021 means the installed SysConfig is not the version this route was checked on (set `FRL_SYSCONFIG` to its folder and run again), and FRL-E020 means xPack OpenOCD is missing (unpack the xPack OpenOCD 0.12.0-7 tarball into your home folder as `xpack-openocd-0.12.0-7`). The G3519 blink route is validated with SysConfig 1.28.0 since 2026-11-08 (three frl runs with the pin-read check), as the LP-MSPM0L1306 and LP-MSPM0G5187 routes are; 1.26.3 is no longer installed. An older checkout that still lists 1.26.3 refuses 1.27 and 1.28 with FRL-E021: set `FRL_SYSCONFIG=/Applications/ti/sysconfig_1.28.0` for that run. FRL-E020 means xPack OpenOCD is missing: unpack it to `~/xpack-openocd-0.12.0-7` (the Seagate archive has the tarball).

### A new program never starts and the debugger shows it in `SYSCFG_DL_SYSCTL_CLK_init`. What do you do?

Run `python3 ports/uart-update-g3519/host/software_por.py --serial <probe serial>`, then start the program again. An earlier program switched the low-frequency clock to the 32 kHz crystal. A reset by the reset line or a debugger does not switch the internal low-frequency oscillator back on, so the clock set-up SysConfig generates waits for it for ever (CLKSTATUS at 0x400B0204 reads 0x22202650). The script sends a software power-on reset over SWD and writes no flash (with any debugger: write 3 to 0x400B0300, then 0xE4000001 to 0x400B0304); CLKSTATUS then reads 0x22202A10. A reset button press, a system reset and a bootloader reset do not clear it; unplugging the board does. On 2026-12-23 four CAN programs that had printed nothing passed unchanged after it (`mspm0g3519/bench/logs/recovery-2026-12-23/software-por.txt`); the state was first reproduced on 2026-12-14 (`ports/uart-update-g3519/logs/lfxt-repro.txt`). To make your own program immune, wait for either low-frequency clock (`ports/uart-update-g3519/common/clk_init.h`).

## TI examples and carried-over code

### TI's internal temperature example prints about 507 instead of room temperature. Is the chip broken?

No. On this board `adc12_internal_temp_sensor_mathacl` reads raw ADC codes of about 815 (the LP-MSPM0G3507 reads 811) but its own conversion gives 507, because the factory trim constant it uses is 1881 here against 795 there. The cause is unknown. Treat the raw code as a relative reading until TI explains it (checked 2026-10-08, SDK 2.11.00.07).

### A TI MSPM33 `gpio_toggle_output` carried to the G3519 stops with `GPIO_LEDS_USER_LED_2_PORT` undeclared. What now?

The MSPM33 example puts its three LEDs on three ports and names a port per LED. The G3519 LEDs are all on port B, so SysConfig writes a single `GPIO_LEDS_PORT`. Change the five lines that use `GPIO_LEDS_USER_LED_n_PORT` to `GPIO_LEDS_PORT` and assign the pins to PB22, PB26 and PB27 in the `.syscfg`. With that, all three pins toggle (checked over the probe 2026-10-24).

### A carried-over MSPM33 UART example waits forever on the G3519. What is wrong?

It expects a wire from TX to RX. Add `UART1.enableInternalLoopback = true;` to the `.syscfg` and keep the pins off PA10 to PA13 (the console and CAN header pins) by reserving them as inputs in the configuration (`python3 portability/everywhere/crossport_pair.py --reserve`). Then `rxPacket` reads `MSP!`. MSPM33 I2C (`DL_I2CC_` names) and HSADC examples do not build on the G3519 (`portability/everywhere/PORTING.md` section 7.2). Checked 2026-10-24.

### UART3 on PB12 and PB13 never finishes sending on the G3519: `STAT` reads 0x41 and BUSY never clears. What is wrong?

The receive pin floats low. With nothing wired to PB13 (UART3 RX) the pin reads low, the receiver sees a continuous break and fills its FIFO, and BUSY stays set although the TX FIFO is empty; the bytes do leave on PB12. `STAT` already reads 0x41 right after init, before any byte is sent. Put an internal pull-up on the RX pin (`bias-pull-up` on the pin node in Zephyr, or the pull-up option in the pin's IOMUX setting), or wait on TXFE instead of BUSY. With the pull-up `STAT` reads 0x44 and 200 bytes go out at 115,156 bit/s for 115,200 asked (Zephyr main, 9 of 9 passes; a DriverLib program with no Zephyr behaves the same). A pull-down does not help. Why the pin rests low was not found. Checked 2026-12-20 (`docs/research/forum-queue/evidence/2026-10-19-zephyr-114782/how.md`).

### TI's UART console example prints nothing on the G3519. What do I check?

 The example sends on PA10 and reads on PA11. Those two pins reach the probe's USB serial port only through jumpers J12 and J13 on the XDS side, and a wire on J4 PA10 to PA13 shares them. Take the wires off those pins, leave J12 and J13 on XDS, flash, and read the probe's first port (`/dev/cu.usbmodem<serial>1`) at 115200 8N1 with a capture that holds the port open. You should see `==== MSPM0 Console Test ====` and then `> Testing...0`, `1`, `2` about once a second. On the SDK's SysConfig 1.28.0 the build works but this repo's wrapper refuses it until `FRL_SYSCONFIG` points at it. Checked 2026-10-24.

### TI's `adc_singlechannel` FreeRTOS example for the G3519 prints only `Starting the adcsinglechannel example`. Is my build wrong?

 No. The SDK 2.11.00.07 example built unchanged for `LP_MSPM0G3519` and the F3 SDK's `adcsinglechannel` source built in the same project both print that one line and never a result; `adcValue0` stays 0 and the threads end (program counter in `vPortFree`, link register in `pthread_exit`). Cause not found. If you need an ADC reading under FreeRTOS on this board, use DriverLib calls as the three-ways app does. Checked 2026-10-25.

### An F3 TI Drivers example built in the G3519 project runs but its LED never lights. Why?

 The F3 sources call `GPIO_write(CONFIG_GPIO_LED_0, ...)` and rely on the board table to make PA0 an output. In the MSPM0 table for `i2c_controller` and `i2c_target`, PA0 is `GPIO_DO_NOT_CONFIG`, so the output enable stays 0. If you see this, call `GPIO_setConfig(CONFIG_GPIO_LED_0, GPIO_CFG_OUT_STD | GPIO_CFG_OUT_LOW)` before the first write, as TI's `gpio_interrupt` for this board does. The ten twins: `empty`, `uart2echo` and `uart2callback` run and show their behavior; six wait for hardware (a button, an I2C or SPI partner, a sensor); `adcsinglechannel` is silent (above). Checked 2026-10-25.

### A Renesas FSP example (I2C master) runs on the G3519 but the first transfer to the Waveshare touch controller fails or the read never ends. What is wrong?

 Two causes, both seen on 2026-10-25. The FT6336U holds the I2C bus busy for about 65 ms after its reset pin (PB11) goes high, so a transfer started right after boot completes late; hold PB11 low 5 ms, release it and wait 400 ms before the first transfer. And a controller read with the ACK bit set acknowledges the last byte, the slave keeps sending and the bus stays busy; leave the ACK bit off on reads. If you see the example print `Error in reading Device ID` followed by 65535 in every axis, the device on the bus is not the one the example was written for (`ports/renesas-ra-fsp/README.md`).

### An ADC on a timer event converts once and stops, or its DMA transfers never start, or they stop after the first buffer. What is wrong?

 Three settings, seen on 2026-10-25. In sequence mode the ADC clears its enable bit after one sequence; use repeat mode and set the last conversion in the sequence to wait for the next trigger (`ADC121.repeatMode = true; ADC121.adcMem7trig = "DL_ADC12_TRIGGER_MODE_TRIGGER_NEXT";` in SysConfig). A DMA channel on the ADC trigger sees nothing until the DMA sample count is 1 (`DL_ADC12_setDMASamplesCnt(ADC12_0_INST, 1)`). The ADC clears its DMA enable bit when a transfer finishes, so call `DL_ADC12_enableDMA` again each time you arm the channel. If you put two or more DMA channels on the one ADC trigger, expect them to miss triggers: here a four-channel setup captured half the samples on the first group and none on the second, cause not found; one channel on the trigger captured 99.9 percent of the samples (`ports/renesas-ra-fsp/README.md`).

### A Raspberry Pi Pico SDK example built for the G3519 stops at link with `symbol "puts" redefined`, or its stack is 256 B. What now?

Replace `fputs` as well as `printf`, `puts` and `putchar`, and put `-Wl,--stack_size=0x800` after the SysConfig linker file on the link line. TI Arm Clang's C library keeps `puts` and `fputs` in one object (`fputs.c.obj`), so a layer that replaces only `printf`, `puts` and `putchar` pulls that object in and the link fails; replace `fputs` too. The SysConfig `device_linker.cmd` sets `--stack_size=256`, and a `-Wl,--stack_size` placed before it on the link line is overridden; put `-Wl,--stack_size=0x800` after it to get the Pico SDK's 2 kB default. With both, `blink_simple`, `hello_world/serial`, `i2c/bus_scan`, `pwm/led_fade` and `adc/hello_adc` build and run with their `.c` files unchanged, and `bus_scan` finds only the touch controller at 0x38 (`ports/pico-sdk/README.md`, checked 2026-10-25).

### The portable ADC app on the G3519 reads 900 to 2,600 counts on PA25 with nothing connected. Which input is steady?

 On the G5187 the same floating PA25 reads a steady 1,450. On this board it swings in a repeating pattern, so something on the header or the stacked BoosterPack drives it. The app's ADC channel 11 is the internal temperature sensor and needs no wire: set `ADC121.adcMem0chansel = "DL_ADC12_INPUT_CHAN_11"` and `ADC121.disChan11 = true` in the `.syscfg`, with the 2.5 V internal reference. It reads 1,085 to 1,086 counts, steady. Checked 2026-10-25.

## Zephyr, Arduino and MicroPython

### Zephyr says this board has 256 kB of flash and 64 kB of RAM. Is that right?

The chip has 512 kB of flash and 128 kB of RAM in two banks. Zephyr 4.4.2's `lp_mspm0g3519` board describes the first bank only, so its build summary reads `FLASH: 256 KB` and `RAM: 64 KB`. A Zephyr application has half the memory the chip has.

### The Zephyr blinky builds and flashes, but the LED does not blink. What is wrong?

`west build -b lp_mspm0g3519 samples/basic/blinky` and `west flash` both finish without an error, and nothing blinks. Read the chip with OpenOCD and the program counter sits at `z_SysNmiOnReset`, the active exception is 2 (NMI) and `SYSCTL.NMIIIDX` reads 6, which TI's header names SRAMDED (SRAM double-error detect). A later run (2026-10-25) found the trigger: the NMI follows DSLite's start-after-flash path, and an nRST pulse after the flash (`mspm0_board_reset` in OpenOCD) starts the same image normally (`portability/arduino/zephyr/FAQ.md`). Why that path leaves the SRAM in error is not found (checked 2026-10-08, Zephyr 4.4.2, three builds). The larger benchmark app built for the same board did run. To get a first blink, use TI's SDK example (`gpio_toggle_output`) as in the [README](README.md).

### A Zephyr PWM, timer or other peripheral pin on the G3519 stays low although the peripheral runs. What is wrong?

 Zephyr's `lp_mspm0g3519` board includes the pin file shared with the MSPM0G1x0x and G3x0x chips, and many of its peripheral function numbers are different on the G351x. On PB27, `tima1_ccp1_pb27` selects function 6, which is COMP2.OUT on this chip, so the timer counts and the pin never moves; TIMA1.CCP1 is function 9. If you see this, define the pin group in your overlay from SysConfig's device data (`MSPM0G351X.json`), for example `pinmux = <MSP_PINMUX(58, MSPM0_PIN_FUNCTION_9)>;`. A script check found 136 of 443 entries that differ, including the board file's CAN-FD pins PA12 and PA13; UART0, SPI0, SPI1, I2C1 and the BoosterPack I2C2 pins (PC2, PC3) match (checked 2026-10-25).

### On Zephyr, `FALLING` after `RISING` on the same G3519 pin fires on both edges, and `analogWrite` is inverted. Why?

 Zephyr main's MSPM0 GPIO driver adds the new edge bits to the old ones and never clears them, and its PWM driver writes the pulse as the low time. If you see double interrupts, clear the pin's two bits in `POLARITY15_0` (pins 0 to 15) or `POLARITY31_16` before attaching. If you see inverted brightness, write `255 - value` until the driver is fixed. Checked 2026-10-25 on the board (`portability/arduino/zephyr/README.md`).

### On Arduino-on-Zephyr, `SPI.transfer(buf, n)` returns zeros on the G3519, and the SPI loopback bit does nothing. Why?

 ArduinoCore-zephyr `af5b8610f9be` runs `spi_write` and then a separate `spi_read`, so the buffer receives the second transfer's input: `transfer(buf, 16)` returned 0 of 16 correct, while 256 of 256 single-byte `transfer(byte)` calls and `transfer16(0xA55A)` came back equal. If you see this, call `SPI.transfer(byte)` in a loop. For a test without a wire, set the SPI block's loopback bit (`CTL1.LBM`) while the block is disabled: clear `ENABLE`, set `LBM`, set `ENABLE` again; set on a running block it has no effect. Checked 2026-10-25 (`portability/arduino/zephyr/README.md`).

### How fast is MicroPython on the G3519?

 1,112 pystones per second at 80 MHz on the full image, from `ports/micropython/tests/pystone_lowmem.py` (the Pystone 1.2 mix with list records and 2,000 loops; it is not the standard `pystone.py`, which needs classes and more heap). Three runs gave 1,111 to 1,114. Run it with `python3 ports/micropython/tools/paste_raw.py ports/micropython/tests/pystone_lowmem.py` using a Python with pyserial.

### Zephyr's comparator test stops with "Reached shared interrupt client limit". What now?

Build it with `-DCONFIG_SHARED_IRQ_MAX_NUM_CLIENTS=16`. `tests/drivers/comparator/gpio_loopback` from the open pull request 118623 (head 62f89ad9f on main 1f784729c) stops in `gen_isr_tables.py` with the default value and builds with 16; a smaller value was not tried. The test itself has not run: it needs a wire from PA14 to comparator 0 positive input 2. Logs: `ports/zephyr-mspm-open-prs/logs/build/comp-lp_mspm0g3519.txt`, `ports/zephyr-mspm-open-prs/logs/build/comp-shared16-lp_mspm0g3519.txt` (2026-12-14).

### `tools/preflight_image.py` says REFUSE for a Zephyr image on the G3519. What now?

Update your copy of the repo and run the check again. An older copy knows the SRAM only at 0x20200000, where TI's SDK links. Zephyr links at 0x20000000, which is the same 128 kB, so the older check refuses a good image with "outside this chip's flash and SRAM" and "stack pointer ... is outside this chip's SRAM". The current check accepts both addresses: two Zephyr test images (DMA `loop_transfer` and SPI `loopback.internal`) read `SAFE`, and a copy of one with a block moved to 0x30000000 still read `REFUSE` (checked 2026-12-23). Do not flash an image that reads `REFUSE`. If the output also says `pad before DSLite`, flash that image with OpenOCD, or pad it to a multiple of 8 bytes first: DSLite erases main flash and then refuses it.

## Speed and timing

### The same interrupt-latency program reads 31 on one build and 36 on another. Which is right?

Both are: report the range, or build with `IRQ_CFLAGS=-DHANDLER_ALIGN=8` to hold the handler on a multiple of 8, which read 31 at -O3 and -O2. The reading goes with the address where the linker starts the handler. On 2026-12-20 the build in `portability/irq-latency/` put it at 0xe6c at -O3 and 0xe7c at -O2, both 4 past a multiple of 8, and read 36; with the handler on a multiple of 8 the same two builds read 31, and -Os (0x938, a multiple of 8) read 29. Three loads of each image gave the same value. The October run read 31, 31 and 34; that image was not kept, and a rebuild with the SDK clock file as shipped puts those handlers at 0xe98, 0xea8 and 0x954, probably where they were in October. The address moved because `build_irq.sh` turns off the clock file's wait for the clock-good flags on this board, which makes the code before the handler shorter. A change that moves the handler may do the same; only this one was tested, on the G3519. TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, 80 MHz. Rows `irq_latency`: `bare`, `wait-off-bare`, `wait-off-bare-aligned`. [portability/irq-latency/README.md](../portability/irq-latency/README.md)

### The UART loopback fails at some speeds near 5 to 6 Mbaud. Is that normal?

On this board, with UART0 PA10 wired to PA11 and 2 kB of random bytes per speed, only 5.5 Mbaud (1,453 correct) and 6.0 Mbaud (1,921 correct) failed; 9,600 baud to 5.33 Mbaud and 6.4 to 10.67 Mbaud were clean, and 12 Mbaud sends nothing. The LP-MSPM0G3507 failed at different speeds (5.0 and 5.33 Mbaud as well) in the same test. Repeated twice with identical counts. If you need a speed in that range, test it on your wiring and choose a neighboring speed that passes.

### Can the MSPM0G3519 decode an MP3 in real time?

No, not with minimp3 in float. At 80 MHz it takes 9.84 times the audio length for a 128 kbps stereo clip and 7.38 for a 64 kbps mono clip, with every frame bit-exact against a Mac build; it would need about 787 MHz to keep up (`ports/minimp3/README.md`). A fixed-point decoder is the way to try it.

### A timer period measures about half a percent short on the host clock. Is the timer wrong?

 On this board 100 ms, 1 s, 1 ms and 2 ms periods from the 32 MHz oscillator measured 0.4 to 0.65 percent short against the Mac's clock, the same offset at every setting, so the counts are exact and the oscillator runs about 0.55 percent fast. If you see this, check your own board against a reference before relying on the period to better than 1 percent (2026-10-25).

### The sound level chain reads 100.0 dB(A). Is that 100 dB of sound?

No. The input was a stored synthetic stream, a 1 kHz sine at -20 dBFS made on a Mac, not a microphone. The calibration constant of 120 assumes a microphone of -26 dBFS at 94 dB SPL, and no calibrated source or reference meter was used. The number shows that the integer chain computes what the Mac build computes ([the experiment](../docs/experiments/2026-12-08-sound-level-meter-four-boards.md)).

### The sound level chain needs 103 % of the CPU at 32 MHz. Can the chip not do it?

Not with this build at this clock; at 80 MHz it takes 45.3 %. One run of the -O2 integer build at 32 MHz measured 103.2 % (row `sound_level_cpu_load`, `fixed-o2-32mhz`). -O3 and -Os were not tried at 32 MHz and were slower than -O2 at 80 MHz (46.4 % and 57.2 %).

## The Digital Lab page and the 3.5 inch display

### The Digital Lab page on the G3519 says "The fade did not check out" for the Breathing LED demo. Is the board at fault?

 On 2026-11-08 the page in Chrome 156 wrote the demo and read it back, then its own check reported duty 0 to 100 percent with a largest step of 8 and the pin lit 90 percent of the readings at 80 to 100 percent duty. The same run passed the other seven demos it could check. Cause not found. Treat the demo as unproven on this board, and use the Blink demos or the thermometer to confirm the page works (`mspm0g3519/bench/data/dlab-2026-11-08/EVIDENCE.md`).

### 2048 on the Waveshare 3.5 inch panel draws but does not respond to a swipe. What now?

 The touch chip talks on four wires of its own: TP_SDA to J1 pin 10 (PC3), TP_SCL to J1 pin 9 (PC2), TP_INT to J2 pin 11 (PB14) and TP_RST to J2 pin 12 (PB11). A swipe that does nothing while the screen draws means one of those four is loose or on the wrong pin; the screen's SPI wires are fine. Reseat them against the wiring table on the arcade project page.

### The Waveshare 3.5 inch panel stays dark after the 2048 image is flashed. What now?

 Power comes in on the panel's VCC pin from J1 pin 1 (3V3), with GND on J2 pin 20. The panel's own 3V3 pin stays empty: with VCC on that pin instead, the backlight never comes on. Check the two power wires first, then LCD_BL on J4 pin 38 (PC4), which the program drives high to light the backlight.

## Ported STM32 projects (`frl.py port`)

Facts as on Bring your STM32 project, 2026-12-09.

### What is a stand-in in the port report?

A call that compiles and does nothing or returns an error. It is a gap in the layer, not in your code. The report lists each one as "stand-in" with the first line that uses it; the small application had 6 of 36. If your program depends on one, treat that feature as not ported.

### The port report says "missing" for a call, or the build says a function is undeclared. What now?

The layer has no function with that name. It is a gap in the layer, not in your code. The topic page "Pick the chip" says whether the TI part has the block at all.

### Can I port a compiled `.hex` or `.bin` from the STM32?

No. The image is fixed to ST's addresses and memory map, so the port starts from source.

### The ported application prints `ERROR,SENSOR_INIT` on the console. Is the port broken?

No log shows the port causing it. The small application (a BME280 temperature logger) prints `ERROR,SENSOR_INIT` when no BME280 is wired, because its sensor setup fails; the 2026-12-09 run printed 1 line in each of 3 runs. With a sensor wired, check the I2C pins in the report's pin table.

### How far do other public STM32 projects get through `frl port`?

Of 19 public projects, 4 reached a linked image and 15 stopped at the compile check (host builds on 2026-12-11, nothing flashed; `frl port <project> --to <board> --try-suggested --patch-context 0`, `logs/2026-12-11/round3/SUMMARY.md`). `canal` linked as fetched; `modbus`, `gpstrk` and `stick` linked with the suggested patch. Most of the 15 stop on direct register code for a peripheral with no like-for-like register on the chip. Three stop in part on ST's USB device and USB PD libraries, which the build leaves out. No single cause holds back more than a few projects.

### A ported project prints through a software UART and the console stays empty. What does `--pin PB9=PA10` do?

The pin step cannot tell that a GPIO is a software UART's transmit line, so the text leaves on PB9 and the probe never sees it. `--pin PB9=PA10` moves that GPIO to PA10, the probe's serial input on the LP-MSPM0G3519 and LP-MSPM0G5187. The GPS tracker (`cepa/aegir-gps-tracker`) printed `main: GPS Tracker v5` this way in 3 of 3 runs at 9600 baud on the LP-MSPM0G3519 (`port/logs/2026-12-09/`).

### ST's USB libraries are not built in the port. Why?

ST's license allows use only with ST parts. The port does not build them.

## ST HAL code on the G3519 (the stm32hal_on_mspm0 layer)

Details, logs and numbers: `portability/shim/stm32hal_on_mspm0/PERIPHERALS-mspm0g3519.md` and `FLASH-AND-BOOT.md`. Checked 2026-12-08.

### An ST flash example (`FLASH_EraseProgram`) stops or erases itself on the G3519. What now?

 ST's example erases from page 4 to `FLASH_BASE + FLASH_SIZE - 1`, which here includes the program itself, and ST's `FLASH_SIZE` name is not defined by the layer unless you build for this chip. If you see this, build it with `-DFLASH_BASE=0x60000u -DFLASH_SIZE=0x10000u` so the example works on a free window; ST's erase, program and compare of 0x61000 to 0x6FFFF then pass with no line changed (3 logs, `logs/mspm0g3519/st_flash_eraseprogram-run1.log` to `-run3.log` in the layer folder).

### An ST program that erases "page 5" erases only half what it should. Why?

 An ST page is 2 kB on the STM32G0 and a sector is 1 kB here. If you see this, use `FLASH_PAGE_SIZE` (1,024) in every address and count, or erase two pages for each ST page; a literal 2048 or a literal 0x0800xxxx address does not work (`HAL_ERROR`).

### The program freezes after it programs a flash doubleword a second time. Why?

 The flash controller programs a doubleword that is not erased without complaint, and the next read of that word ends the program in the default handler (the flash double-error NMI is the likely cause; its index was not read). ST sets its programming-error flag instead. If you see this, erase the sector first and program each doubleword once; the layer's `HAL_FLASH_Program` now refuses with `HAL_ERROR`. An EEPROM-emulation scheme that rewrites a status word must give each state its own doubleword (`logs/mspm0g3519/flash_program_over_data_hang-run1.log` in the layer folder).

### A bootloader jumps to my application, but the application's interrupts never run. Why?

 The jump keeps `PRIMASK` as the bootloader left it, and ST-style bootloaders often call `__disable_irq()` first. If you see this, call `__enable_irq()` after setting `SCB->VTOR` and the stack pointer, just before the jump, with every NVIC line and SysTick already off: the application then counts SysTick from 0 at 1,005 ticks a second (`boot_primask-run1.log` before, `boot_app-run1.log` after).

### The ROM bootloader (BSL) does not answer after `fr_jump_to_bsl()`. What do I check?

 The BSL's packet CRC-32 has no final inversion (start 0xFFFFFFFF, polynomial 0xEDB88320, raw result), so a library CRC-32 such as zlib's is wrong by `xor 0xFFFFFFFF` and the BSL stays silent. If you see this, use the raw CRC: the connection packet is `80 01 00 12 3a 61 44 de`; it answered `00` in 3 of 3 logs at 9,600 baud on PA10 and PA11 through the backchannel (J12 and J13 on XDS) (`bsl_connect-run1.log` to `-run3.log`; the wrong-CRC control is `bsl_connect-badcrc-run1.log`). The chip is then in the ROM bootloader; a reset or a new flash brings the application back.

### ST's `IWDG_Reset` example stalls right after it starts. Why?

It measures the LSI clock by capturing it on a timer (TIM16 channel 1 with `HAL_TIMEx_TISelection(TIM_TIM16_TI1_LSI)`) and waits in `main` for two capture interrupts. No MSPM0 timer can take LFCLK as a capture input, so the interrupts never came (the debugger showed `uwCaptureNumber` 0 and the program counter in `main`). The layer now counts LFCLK against SYSOSC with the frequency counter when that selection is made and hands the callback two capture values, so ST's arithmetic gets the measured clock (about 32 kHz). The scripted button press also calls ST's `EXTI4_15_IRQHandler`, which faults on purpose; the watchdog then resets the chip, the reset-cause flag reads `RCC_FLAG_IWDGRST`, and the example lights its LED for 4 s as ST describes (`logs/mspm0g3519/st_iwdg_reset-postfix-run1.log` to `-run3.log`). The press is only passed to that handler while the watchdog runs: a fault during the 4 s LED delay, before the watchdog is armed, ended the program for good.

### Pins PB28 to PB31 do nothing in `HAL_GPIO_Init`. Why?

The layer used the LP-MSPM0G3507 pin table for this chip, which has no pins there. Fixed 2026-12-08: the G3519 table is used, and PB28 to PB31 set their output-enable bits (`logs/mspm0g3519/selftest_gfix-postfix-run1.log`, row G8).

### `HAL_FLASHEx_Erase`, `HAL_FLASH_Program` or `fr_app_valid` refuses an address. Is it the chip?

It is the bounds check. Every target refuses what is outside its physical main flash (here 0x0 to 0x80000) and SRAM (0x20200000 to 0x20220000), including page numbers whose byte address wraps past 2^32: `HAL_FLASH_GetError` is 5 (2 for a misaligned address) and nothing is touched (`logs/mspm0g3519/flash_g3519-postfix-run1.log`, row F6). Use `FLASH_BASE`, `FLASH_SIZE` and `FLASH_PAGE_SIZE`, not ST's 0x08000000 addresses.

### SPI at 64 MHz runs 58 percent too fast, or I2C and UART timing is off, after ST's clock set-up. Why?

 After ST's clock calls the layer runs the chip at the clock ST asked for (64 MHz through the PLL), and SPI1 on this chip is clocked from MCLK while UART, I2C and the ADC use ULPCLK (half of MCLK above 32 MHz). If you see this, use the layer's SPI divider (it follows MCLK); measured 4k bytes in 36 ms at ST's 1 Mbit/s setting (`selftest_clock-run1.log` to `-run3.log`), against 20 ms before the fix (`selftest_clock-spibug-run1.log`).

### ST's DAC calls return `HAL_ERROR` on the G3519. What now?

 The layer's DAC body was guarded by a test for a name that the chip's device header defines as a pointer, not a macro, so it never compiled in and the calls returned `HAL_ERROR`. If you see this, use the layer from 2026-12-08 or later: `HAL_DAC_*` drive DAC0 on PA15 (J3 pin 30), and the chip's ADC1 channel 0 reads that pad, so 7 codes read within 11 counts of the code with no wire (`dac_g3519-run1.log` to `-run3.log`).

### ST's I2C1 on the G3519 reads low when I press S2. Why?

 I2C1 SDA is PB3, and PB3 is the S2 button to ground (J4 pin 40). If you see this, leave S2 alone while the bus is in use, or move the layer's I2C pins.

### A FreeRTOS ST project built for the G3519 prints nothing and the port report says "Will not work as written"

 Without a pin map the layer had one UART and one handle slot for every ST UART. The report line reads: `Will not work as written: the project opens USART1 and USART2, and the layer has one UART for all of them on this board. The last one initialised owns it; an interrupt or DMA transfer on the other never completes.` The same line appears for I2C1 and I2C2. The CawFOC motor controller built that way printed in 0 of 3 runs, and one halt 3 s after reset found the CPU in the project's logger waiting for `BUSY_TX` to clear. If you see this, port with the current `frl port`: it writes `st_pinmap.h` with a route per ST UART, I2C and SPI instance, so USART1 is UART0 and USART2 is UART1. The same program then printed its boot line in 3 of 3 runs. Sources: `portability/shim/stm32hal_on_mspm0/port/logs/2026-12-09/medium/PORT-REPORT.md` and `medium-instances/`, rows `cawfoc-0d00ac3060da` and `cawfoc-0d00ac3060da-routes` in `data/results/mspm0g3519.csv`. Checked 2026-12-09.

### An ST project's boot line never appears although it prints, because it prints `__FILE__`

 The project's logger copies `__FILE__` into a 128-byte buffer. The port's build used the full path of the project folder, so the line lost its line end and the capture, which then kept whole lines only, showed nothing. No error is printed. If you see an empty capture from a logger like this, build with `-fmacro-prefix-map=<project folder>/=` so `__FILE__` reads `Core/Src/main.c`; `frl port` now does this, and `capture.py` keeps a last line with no line end. Sources: `portability/shim/stm32hal_on_mspm0/port/frl_port.py` (the line that maps the project folder away) and `portability/shim/stm32hal_on_mspm0/QUESTIONS.md`. Checked 2026-12-09.

### `frl port` stops with `no member named 'CR1' in 'SPI_Regs'` on an SD-card driver

 ST's FatFs SPI driver switches the card's clock with `MODIFY_REG(hspi.Instance->CR1, SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_8)`, and the layer's SPI block had no `CR1`. The tracker `cepa/aegir-gps-tracker` stopped at the check with 4 errors on two lines (332 and 362 of `user_diskio_spi.c`, from `FCLK_SLOW()` and `FCLK_FAST()`), each reading `no member named 'CR1' in 'SPI_Regs'`. If you see this, use the layer from 2026-12-09: the line now sets the SPI bit rate (10 of 10 checks in 3 runs on three boards, `test/spi_cr1_check.c`). Other direct register writes still stop at the compiler: `portability/shim/stm32hal_on_mspm0/REGISTERS.md`. Source: `portability/shim/stm32hal_on_mspm0/port/logs/2026-12-09/large/PORT-REPORT.md`. Checked 2026-12-09.

### The build warns `call to undeclared function 'timegm'`, then the link says `unresolved symbols remain`

 TI Arm Clang's headers do not declare `timegm`, and its C library for the Cortex-M0+ does not hold it (`tiarmnm` on the 5.1.1.LTS `lib/armv6m-ti-none-eabi/c/libc.a` lists `gmtime` and no `timegm`; checked 2026-12-13). The tracker's NMEA parser (`minmea.c:669`) calls it, and the port report lists it among the calls with no declaration. The compiler and linker text in the heading is what that situation gives; it was not saved in a log. If you see this, use the layer from 2026-12-09: `stm32_hal_compat.c` has a weak `timegm` that counts from the same start as the library's `gmtime` (3 checks pass on 3 boards, `test/spi_cr1_check.c`), and a `timegm` your project defines wins. Checked 2026-12-09.

### Why did the clock drop from 84 MHz or 168 MHz to 80 MHz in the port report?

The report shows the clock the project asked for and the clock the chip gives. The LP-MSPM0G3519 runs 80 MHz at most, so an 84 MHz project runs 1.05 times slower in code that counts CPU cycles and a 168 MHz project 2.1 times slower. The medium application (FreeRTOS motor controller) asked for 168 MHz and got 80 MHz.

### The build stops at a direct register write other than `CR1`. What now?

 An MSPM0 block has no member with ST's register name. If you see this, rewrite the line with a TI driver call. `REGISTERS.md` in the layer folder lists each register; only the SPI speed change through `CR1` has run on a board, and the rest build only.

### `frl port` stops with `no member named 'sTimerxRegs' in 'HRTIM_TypeDef'`. What now?

 The project writes ST's high-resolution timer registers directly, and an MSPM0 timer has no member with that name. If you see this, rewrite each such line with a TI driver call that sets the timer's period or compare value. Seen on 2026-12-11 in a public STM32G4 buck converter project built for `mspm0g3519` on the host: 12 of 15 files compiled unchanged, and four of the six lines left for a person were this error. No image was built, so nothing ran on a board.

### `frl port` stops with `no member named 'sTimerxRegs' in 'HRTIM_TypeDef'`. What now?

 The project writes ST's high-resolution timer registers directly, and an MSPM0 timer has no member with that name. If you see this, rewrite each such line with a TI driver call that sets the timer's period or compare value. Seen on 2026-12-11 in a public STM32G4 buck converter project built for `mspm0g3519` on the host: 12 of 15 files compiled unchanged, and four of the six lines left for a person were this error. No image was built, so nothing ran on a board.

### Does a FreeRTOS STM32 project build for the G3519?

Yes. `frl port` builds a FreeRTOS project for `mspm0g3507` and `mspm0g3519` only, and the large application ran on the G3519. CubeMX writes the CMSIS-RTOS wrapper into the project and the build uses it; the layer adds none.

### The link says `unresolved symbols remain` for `strnlen`, `strlcpy` or `strtok_r`

 TI Arm Clang 5.1.1.LTS's `libc.a` has `strnlen_s` and none of the three; `<string.h>` maps `strnlen` to `strnlen_s` only when `__STDC_WANT_LIB_EXT1__` is 1 (`tiarmnm` check of 2026-12-13: `strnlen_s` present, no `strnlen`). In C the compiler gives a warning and the link then fails; in C++ the call is an error. The compiler and linker text, including `unresolved symbols remain` in the heading, was not saved in a log. If you see this, use the layer from 2026-12-11, which declares the three in `stm32_hal_compat.h` with weak bodies in `stm32_hal_extra.c` (a body of your own wins). `itoa` and `utoa` are not covered: define them in your project. Source: `portability/shim/stm32hal_on_mspm0/port/README.md` ("C library names"). Checked 2026-12-11.

### What does `configUSE_NEWLIB_REENTRANT 1` do to a FreeRTOS project on the G3519?

 CubeMX writes `configUSE_NEWLIB_REENTRANT 1` into `FreeRTOSConfig.h`, and FreeRTOS then gives each task a newlib `struct _reent`. TI's C library is not newlib, so the kernel has no `<reent.h>` to include. The port supplies a one-word stand-in, `portability/shim/st_middleware/freertos/reent.h`, so the kernel builds. The cost is that per-task `errno` and `strtok` state are lost. The tracker runs with it (its `sdTask` line printed in 3 of 3 runs). No log kept the compiler's message for the missing header. Checked 2026-12-09.

### An ST GPIO that the pin step moved to port C does nothing on the G3519

 An older layer's GPIO calls reached ports A and B only, so a pin the pin step put on port C was set up by nothing, and no error was printed. If you see an output that never moves after a port, use the current `frl port`: the layer's `HAL_GPIO_Init`, `DeInit`, `WritePin`, `ReadPin` and `TogglePin`, `HAL_Init` (port power) and the GPIO interrupt vector now reach port C in a build with a pin map, and the pin step may place GPIOs there. Host build only: no board has run a port C pin from the layer yet, and `LL_GPIO_*` calls are not routed through the pin map. Source: `portability/shim/stm32hal_on_mspm0/QUESTIONS.md`. Checked 2026-12-13.

### The patched Modbus project stops at `core_cmFunc.h` not found

 ST's CMSIS-RTOS v1 header includes `core_cmFunc.h`, a CMSIS 4 file that sits in the project's own `Drivers/CMSIS` folder, which the port's build leaves out. The Modbus node (built for the LP-MSPM0G3507) stopped on this one error after its suggested patch. If you see it, use the current `frl port`: it writes a forwarder of that name into `pins/` that includes the SDK's `cmsis_compiler.h`, and the image then links (23.3 kB of flash). Source: `portability/shim/stm32hal_on_mspm0/port/logs/2026-12-11/after-patch/SUMMARY.md`. Checked 2026-12-11.

## LVGL

### The LVGL demo prints `stack_free=0` on the LP-MSPM0G3519. Is the stack overrun?

Probably yes: the linker script gave it 256 bytes. The G3519's SysConfig `device_linker.cmd` sets `--stack_size=256`, and the LVGL demo needs about 3.9 kB. `lvgl-g3507/build.sh` now rewrites whatever stack size the script holds to 6 kB (`STACK=6144`), and with that the logs show `stack_free=2200`. The first G3519 build kept the 256 bytes and printed `stack_free=0`. That log was not saved. `mspm0g3507/lvgl-g3507/README.md`, "On the LP-MSPM0G3519".

### My serial log starts with the old firmware's lines. Is the new image broken?

No: cut the log at the banner. The serial capture keeps everything the previous firmware printed before the reset, and the new image's first line is `LVGL on LP-MSPM0G3519: starting`. `mspm0g3519/bench/lvgl/summarize.py` drops everything before the last such banner and skips `t=1s` and `t=2s` (the start-up redraw).

### Does a bigger LVGL draw buffer speed up the demo on the LP-MSPM0G3519?

At 32 MHz yes, at 80 MHz no. With a 40-row draw buffer (25 kB) the 32 MHz build went from 7 to 11.8 refreshes a second on average; at 80 MHz with 40 MHz SPI the CPU dropped from 59% to 43% busy but the rate stayed at 15 to 19 a second, and why was not found. One run each, warm-up lines excluded. Page: [mspm0g3507/lvgl-g3507](../mspm0g3507/lvgl-g3507/README.md).

### LVGL's RAM-framebuffer start-up hangs in `SYSCFG_DL_SYSCTL_CLK_init`. What now?

Set `SYSCTL.validateClkStatus = false` in the `.syscfg` file; the image then starts and ran 200 of 200 frames. An earlier program had left the 32 kHz crystal on as the low-frequency clock; the question "A new program never starts and the debugger shows it in `SYSCFG_DL_SYSCTL_CLK_init`" above has the cure that leaves the `.syscfg` file alone. `ports/lvgl-mspm0/board/lvgl_ram.syscfg`, `ports/lvgl-mspm0/logs/clock-fit-summary.txt`.

### My timing windows of 7 s and 324 s disagree on the clock. Which do I trust?

A window of minutes; do not trust a 7 s one. Three 7 s windows gave Mac time 1.009 to 1.010 times board time; a 324 s window gave a ratio of 0.9978 (0.2 percent) and a line-fit slope of 0.99676 (0.32 percent) (`ports/lvgl-mspm0/logs/runs-summary.txt`, `ports/lvgl-mspm0/logs/clock-fit-summary.txt`).

## littlefs on the internal flash

### Does littlefs survive a reset in the middle of a write on the LP-MSPM0G3519's flash?

Yes, in the 200 resets tried. littlefs v2.11.3 on 0x70000 to 0x7FFFF mounted without a format every time: 100 resets 0 to 500 ms into the write loop and 100 double resets 3 to 60 ms apart during boot, each boot printing a `CHK formatted=0 ...` line with the counter, the 4 kB file and `boot.log` whole (`ports/littlefs/logs/powerloss.log`: `RESULT all: 200 of 200 clean, 0 hangs`). 238 of 300 random halts were inside a block erase or program call (`ports/littlefs/logs/coverage.log`). The reset is a pulse on nRST, not a supply drop, so a brown-out is untested. Page: [littlefs on the G3519](../docs/experiments/2026-11-14-littlefs-g3519.md).

### Why does boot.log skip a number after a reset on the LP-MSPM0G3519?

The reset cut a boot off after it wrote its boot counter and before it appended its log line. The next boot then prints `READY boot=` one higher than the last `boot.log` line, shown as `gaps=` rising in the `CHK` line: `boot=267 ctr=1075 blob=1075 log=241 gaps=25 last=266` (`ports/littlefs/logs/powerloss.log`, line 196, run 194). The counter and the log are two files, so littlefs does not change them together; the file system was whole each time. The program has to accept a skipped number.

### `OpenOCD telnet port did not open` from `host/powerloss.py`. What now?

The script's OpenOCD never listened on port 4444. `telnet_port 4444` was set after `init` in the first version; it now comes before `init` (`ports/littlefs/host/powerloss.py`, line 31). Another OpenOCD holding the probe gives the same message: stop that one by its process id and run the script again.

### How do I restart a reset test without reading the old boot's serial text as the new one?

Keep only the lines after the last `LFS v2.11.3 MSPM0G3519 flash 0x70000 64x1kB` banner and wait at least 120 ms after the reset before accepting a `READY` line. A reset that cuts a boot short leaves its lines in the serial pipe, and a stale `READY boot=...` from that boot was read as the new boot's. `read_boot(min_wait=0.12)` in `ports/littlefs/host/powerloss.py` does both.

### The console prints `NMI idx=` and stops. What is it?

The firmware's NMI handler (`ports/littlefs/app/main.c`, line 23) prints the NMI index register and waits for a reset. It never ran in 200 resets (`powerloss.log`: 0 hangs), so the suspected cause is not shown. Reset the board; the next boot mounts and prints `CHK`.

## Zephyr DMA

### Zephyr says "this platform do not support the dma channel" or "ERROR: unfinished transfer" on the LP-MSPM0G3519. What now?

Use the Zephyr tree with patches 0011 and 0012 from `portability/zephyr-drivers/patches/`. Three driver faults, each with its own message:
- `this platform do not support the dma channel` on every `dma_request_channel()`: the driver never set `dma_context` (`magic`, `dma_channels`, `atomic`). Patch 0011 fixes it.
- `ERROR: unfinished transfer` on any copy of more than one byte: memory-to-memory ran in single-transfer mode, so one element moved per trigger. Patch 0012 switches memory-to-memory to block mode.
- Half-word and word copies still wrong after that: the destination width was shifted twice and stayed at one byte. Patch 0012 passes the unshifted value.

With both patches `dma_mspm0` passes 13 of 13 on this board and the stock `chan_blen_transfer` 4 of 4. Evidence and register readings: [the DMA experiment page](../docs/experiments/2026-11-13-zephyr-mspm0-dma-and-boards.md).

### Zephyr's DMA test passes only 6 of 13 on the LP-MSPM0G3519. What now?

Apply patch 0012. Before it, `dma_mspm0` passed 6 and failed 7 on this board. The six that passed stop at configuration or copy one byte. Every longer copy failed, and the cases after a timeout found their channel still busy because the driver had no `chan_release`. Patch 0012 adds `chan_release` (it stops the channel) and the block-mode fix, and the test then passes 13 of 13. Details: [section 5 of the DMA experiment](../docs/experiments/2026-11-13-zephyr-mspm0-dma-and-boards.md#5-why-copies-of-more-than-one-byte-failed-2026-11-13).

### An ST FreeRTOS project with `configUSE_PORT_OPTIMISED_TASK_SELECTION 1` does not link on the G3519

 CubeMX writes that setting for a Cortex-M3 or M4 project, and the kernel then asks its port for `portRECORD_READY_PRIORITY`, `portRESET_READY_PRIORITY` and `portGET_HIGHEST_PRIORITY`. The Cortex-M0+ port in TI's SDK has none, because the core has no CLZ instruction, so the project's own `FreeRTOSConfig.h` did not link. The linker text was not saved in a log. If you see this, use the layer from 2026-12-09: `fr_rtos_port.h` defines the three with the compiler's count-leading-zeros routine (up to 32 priorities). Sources: `portability/shim/st_middleware/freertos/fr_rtos_port.h`, `portability/shim/stm32hal_on_mspm0/port/README.md`. Checked 2026-12-09.

### An ST project's `printf` text goes nowhere on the G3519 because the program defines its own `_write`

 The tracker sends stdout to a software UART through its own `_write`. The layer did not call it, and the compiler turns constant `printf` lines into `puts` and `putchar`, which the layer did not have; the library's own versions went to the debugger. No error is printed and the text does not reach a serial port; no log kept a message. If you see this, use the layer from 2026-12-09: it calls the program's `_write` first, then ST's `__io_putchar`, then the console UART, and it has `puts` and `putchar`. Sources: `portability/shim/stm32hal_on_mspm0/QUESTIONS.md`, `portability/shim/stm32hal_on_mspm0/port/README.md`. Checked 2026-12-09.

### An ST UART overrun check never fires: `__HAL_UART_GET_FLAG` always reads 0

 The port report named `__HAL_UART_GET_FLAG` as "accepted with no effect" in the tracker's modem driver (`atmodem.c:15`), and `__HAL_UART_CLEAR_OREFLAG` cleared nothing, so an overrun guard built on them could not trigger. The compiler prints nothing. If you see this, use the layer from 2026-12-11: the macros read and clear the chip's UART flags, and the report counts 0 touches that compile and do nothing. This was checked as a build only; no board run exercised an overrun. Sources: `portability/shim/stm32hal_on_mspm0/port/logs/2026-12-09/large/PORT-REPORT.md`, `portability/shim/stm32hal_on_mspm0/port/README.md` ("The gaps, ranked"). Checked 2026-12-11.

### A C++ interrupt handler such as `TIM7_IRQHandler` is never called on the G3519

 A `.cpp` file that defines a handler without `extern "C"` gets a mangled C++ name, which the start-up code does not look up, so the weak C version stays in force and the new function never runs. The build gives no error; no log kept a message. `frl port` lists such a name in its report. If you see a handler that never runs in a C++ file, put `extern "C"` on its definition. The HAL callbacks the layer's header declares keep C linkage and are not affected. No C++ application has run on a board. Source: `portability/shim/stm32hal_on_mspm0/port/README.md` ("C++ sources"). Checked 2026-12-11.

### Including `<strings.h>` in a C++ file stops on `index` and `rindex`

 TI Arm Clang 5.1.1.LTS's `<strings.h>` has inline `index` and `rindex` that give two errors under `-std=gnu++14`, because `strchr` returns `const char *` in C++. The error text was not saved in a log. The layer cannot change this: a project that includes `<strings.h>` in a `.cpp` file stops on TI's header. If you see this, drop the include or use `strchr` and `strrchr` in the C++ file. `strcasecmp` and `strncasecmp` are declared by the layer's `stm32_hal_compat.h`, so the include is not needed for them. Source: `portability/shim/stm32hal_on_mspm0/port/README.md` ("C library names"). Checked 2026-12-11.

### SysConfig accepts a timer channel with only a complementary output but also claims a main-output pad

 The pin step of the ST layer enables a complementary-only channel in the generated SysConfig script, and SysConfig accepts it. SysConfig then also claims a main-output pad for that channel (it picked PA10), and no property turns that off. The generated comment in the script says so. Check which pad SysConfig picked before you wire the board. The same holds on the LP-MSPM0G3507. Source: `portability/shim/stm32hal_on_mspm0/port/README.md` ("Open", item 2). Not saved: no log holds the SysConfig output.

## TinyGo

### How long does a goroutine switch take under TinyGo on this board?

7.92 us (253 cycles) at 32 MHz and a channel round trip of 39.5 us, identical in 3 runs. The PLL is not started, so these are 32 MHz figures. (`ports/tinygo-mspm0/logs/proof-run3.txt`)

### A 1 ms `time.Sleep` returns 1.029 ms later under TinyGo. Why?

The SysTick tick is 1 ms and the 29 us extra has no measured cause. Do not rely on sleeps shorter than 5 ms for timing. (`ports/tinygo-mspm0/logs/proof-run3.txt`)

### The TinyGo board clock runs 0.71 percent fast against the Mac. Why?

The line fit of 330 one-second ticks gave 1.00707 board seconds per Mac second. The cause is suspected to be the 32 MHz oscillator and was not measured; if you need wall-clock time, scale by 1/1.00707. (`ports/tinygo-mspm0/logs/summary.txt`)

### `tinygo flash` has no flash method for this board

 Write the ELF with `frl flash` instead. (`ports/tinygo-mspm0/README.md`, "Limits")

## Low power

### The G3519 enters STOP or STANDBY, then faults or never wakes. Why?

Keep the stack and your variables in the first 64 kB of RAM (0x20200000 to 0x2020FFFF). The upper 64 kB loses its contents in STANDBY, and in STOP too unless you call `DL_SYSCTL_setSRAMBank1PowerLevelInSTOP(DL_SYSCTL_SRAM_BANK1_POWER_LEVEL_STOP_MODE_RETAIN)` first (data sheet SLASFA2C, section 8.10). The SDK's TI Arm Clang linker file already puts the stack in the first bank. A linker file that lists one 128 kB block puts the stack at the top, in the part that is lost: Embassy's G3519 example did that, and the chip hit a HardFault on the first wake, 0 of 20 pulses seen. With the RAM length cut to 64 kB it woke 20 of 20 in STOP0 and STANDBY0 (833 µs pulses). With 128 kB and the setting above it woke 20 of 20 in STOP0 and STOP2, and still 0 of 20 in STANDBY0 (3 runs each, one board, 2026-12-31, `docs/research/forum-queue/evidence/2026-12-31-embassy-7513/how.md`).

### A timer stops counting after the chip wakes from STOP or STANDBY. Why?

Set the timer up again after each wake, or use TIMG0 or TIMG8, which keep running. TIMG6, TIMG7 and TIMG12 sit in power domain PD1, and the data sheet (SLASFA2C, Table 8-1) lists them as OFF in STOP and STANDBY with no configuration kept. On this board TIMG12 woke with its clock select, clock enable and load registers at 0 and its enable bit clear; its power enable register still read 1, so check the control register and not that one. Zephyr's proposed TIMG12 system timer (pull request 122127, 2026-12-31) stopped at the first deep sleep in 9 of 9 runs. With the timer set up again on wake, none of 9 runs stopped (6 still failed on a 6 ms sleep that ran long, as they do with SysTick) (`docs/research/forum-queue/evidence/2026-12-31-zephyr-122127/how.md`).

### A short pulse on a pin does not wake the chip from STOP or STANDBY. Why?

Turn on GPIO fast wake for the pin: `DL_GPIO_enableFastWakePins(GPIOA, <pin>)`. In STOP2 and STANDBY0 the pins are sampled at 32 kHz, so a pulse shorter than about 31 µs can fall between two samples, and in STANDBY1 the GPIO block has no clock at all (TI's MSPM0 reference manuals, GPIO chapter). Without fast wake, this board (stack in the first 64 kB of RAM) missed 271 of 720 falling edges on PA11 across STOP0, STOP2, STANDBY0 and STANDBY1: about three quarters of the 8.7 µs pulses in STOP2 and STANDBY0, and every pulse up to 30 ms in STANDBY1. With fast wake on, 0 of 720 were missed. One board, 2026-12-31, Rust firmware (Embassy) (`docs/research/forum-queue/evidence/2026-12-31-embassy-7513/how.md`).

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-23. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- A running program leaves the factory region unreadable (all zeros) in a low-power state (`tools/frl/target.py`, 2026-10-24)
- frl flash refused with DEVICEID 0x00000000 while a low-power program was running; a retry after the program reset worked (`mspm0g3519/FAQ.md`, `mspm0g3519/AGENTS.md`, 2026-12-08)
- OpenOCD program failed with "auto_probe failed" while a watchdog image reset the chip every few seconds (`mspm0g3519/FAQ.md`, `mspm0g3519/AGENTS.md`, 2026-12-08)
- After a program asked for the ROM bootloader (a reset at the bootloader-entry level), every image flashed with the probe stayed silent: OpenOCD's reset run does not leave the bootloader (`docs/experiments/2026-12-11-mspm0-bsl-host-mac-linux.md`, `tools/bsl/logs/mspm0g3519/bsl-flash-run1.jsonl`, 2026-12-11)
- After the comparison timing image (a build whose clock set-up waits in SYSCFG_DL_SYSCTL_CLK_init) was loaded with DSLite, the program never left the clock wait, a later flash failed three times, and the probe read DEVICEID 0x00000000; frl identify and frl restore refused with FRL-E005. The DSLite restore then wrote and verified the backup, but after a hub-port power cycle the debug port stopped answering (DSLite: DAP Connection Error; OpenOCD: xds110 error -615) until the reset line was held through the probe for one DSLite connect (`docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20)
- After each set of timing images ran (FFT, then interrupt latency, 2026-12-20) the probe read DEVICEID 0x00000000 again and frl identify refused with FRL-E005; after the interrupt-latency set, frl restore ended with "Programming Failed" (FRL-E099) three times, each after a reconnect (`docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20)
- State "32 kHz crystal latched on": 32 kHz crystal latched on as the low-frequency clock: after any program switched LFCLK to the crystal (`DL_SYSCTL_setLFCLKSourceLFXT`), a reset by the reset line or a debugger leaves the internal low-frequency oscillator off, and every later image whose SysConfig clock set-up waits for it stops in `SYSCFG_DL_SYSCTL_CLK_init` (CLKSTATUS 0x400B0204 reads 0x22202650: LFXTGOOD set, LFOSCGOOD clear). Seen 2026-12-14 (reproduced), 2026-12-20, 2026-12-22 and 2026-12-23 (four CAN tasks of the regression bench silent). The board answers the debugger throughout (`ports/uart-update-g3519/logs/lfxt-repro.txt`, `mspm0g3519/bench/logs/recovery-2026-12-23/software-por.txt`, `docs/research/bench-postmortem-2026-12-23.md`, 2026-12-23)
- After a Zephyr image that erases and writes its storage partition at every start (pull request 91500 flash test, 2026-12-31) ran and passed, frl restore ended with "Programming Failed" (FRL-E099, OpenOCD: Unknown Device ID[0x0], auto_probe failed), a second frl restore refused with FRL-E005 (DEVICEID 0x00000000), and a read of 0x41C40004 with the core halted gave 0; frl backup in between still read main flash twice, identical (`ports/zephyr-mspm0-flash-driver/logs/g3519/restore.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3519/recovery/ladder.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3519/restore-proof.txt`, 2026-12-31)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

**State: 32 kHz crystal latched on**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Software power-on reset over SWD: `python3 ports/uart-update-g3519/host/software_por.py --serial <probe serial>` (SYSCTL RESETLEVEL 0x400B0300 = 3, RESETCMD 0x400B0304 = 0xE4000001; writes no flash) (2 of 2: 2026-12-14 and 2026-12-23 (CLKSTATUS 0x22202650 to 0x22202A10; the four CAN tasks then passed unchanged). Needs pyserial. A reset-line reset, a system reset and BOOTRST do not clear it) | remote | proven | `ports/uart-update-g3519/logs/software-por.txt`, `mspm0g3519/bench/logs/recovery-2026-12-23/software-por.txt`, 2026-12-23 |

**State: not tied to one state**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| OpenOCD reset halt, read, reset run (writes nothing) (the program runs again afterwards) | remote | proven | `tools/frl/target.py`, 2026-10-24 |
| DSLite -e -f -v restore of the saved image (OpenOCD could not probe the resetting chip) (restored the program, read back) | remote | proven | `mspm0g3519/FAQ.md`, 2026-12-08 |
| The bootloader's start application command: python3 tools/bsl/mspm0_bsl.py --port /dev/cu.usbmodem<probe serial>1 start (9,600 baud on the kit's USB serial port) (the start command at the end of each flash started the program, which answered on its console, in 3 of 3 runs; an NRST pulse or power cycle is the documented alternative, not tried) | remote | proven | `tools/bsl/logs/mspm0g3519/bsl-flash-run1.jsonl`, 2026-12-11 |
| Hold nRST through the probe, one DSLite connect while held, release: xds110reset -s <probe serial> -a assert, 2 s, DSLite memory read of 16 words (its "Connection to MSPM0 core failed" is expected), xds110reset -a deassert; tools/recovery/mspm0_reconnect.sh does it when the plain connect fails (OpenOCD read DPIDR 0x6BA02477 while held and after release (access ports: memory port AP0, power port AP4); DSLite then read main flash twice, equal to the backup, and frl identify passed; nothing written) | remote | proven | `docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20 |
| tools/recovery/mspm0_reconnect.sh mspm0g3519 <probe serial> (nothing written; the core is left halted at its reset vector), then the DSLite -e -f -v restore of the backup, then two DSLite memory reads compared with the backup (worked where frl restore had failed three times with Programming Failed; read back equal twice and frl identify passed) | remote | proven | `docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20 |
| `tools/recovery/mspm0_reconnect.sh mspm0g3519 <probe serial> <backup folder>` (reset line held through the probe for one DSLite connect, then the ladder writes main flash from the backup and reads it back) (1 of 1 on 2026-12-31: main flash read back equal to the backup (sha256 2d9d9140) and frl identify answered again. Slow: 512 kB written in 738 s at the ladder's 100 kHz SWD clock, so allow 15 minutes and never stop it. OpenOCD's checksum step printed a mismatch and its byte compare then verified all 512 kB) | remote | proven | `ports/zephyr-mspm0-flash-driver/logs/g3519/recovery/ladder.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3519/restore-proof.txt`, 2026-12-31 |

Do not: uhubctl power cycle of the kit's hub port (5 s) after the DSLite restore (the probe came back on USB, but the debug port then refused both DSLite (DAP Connection Error) and OpenOCD (-615); a reset pulse (xds110reset toggle) did not change that; `docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20).

Restore: DSLite: dslite.sh --mode flash -e -f -v backup-flash.bin,0x0, then read back and compare. If the debug port stops answering afterwards, run tools/recovery/mspm0_reconnect.sh mspm0g3519 <probe serial>; do not cycle the hub port. Regions: main flash. (`mspm0g3519/AGENTS.md`)

<!-- recovery:end -->
