# Mbed programs on the LP-MSPM0G3507

Short answer: one header (`mbed.h`) and one C++ file answer the classic Mbed 2 and Mbed OS 5 and 6 bare-metal API with MSPM0 DriverLib, so 13 of Arm's own Mbed example programs (354 lines) build for the LP-MSPM0G3507 development kit with no change to their source, and all 13 ran on one board. Every `main.cpp` is checked against its upstream git blob hash at each build, so "0 lines changed" is tested, not claimed. The layer is 621 lines (315 header, 306 C++). No wire was fitted and nobody pressed a button, so button, analog and PWM-pin behavior is only partly shown; the table says which checks stand.

Terms: [vocab](../../../docs/vocab.md). Checked 2026-11-14: MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507 (probe <probe serial>).

| File | What it is |
|---|---|
| `mbed.h` | the Mbed classes, `Callback`, pin names, `ThisThread`, `wait`; force-included by `build.sh`, so a program's `#include "mbed.h"` finds it too |
| `mbed_on_mspm0.cpp` | the classes on DriverLib: GPIO, UART0, ADC0, TIMG PWM, SysTick time, TIMA0 for Ticker and Timeout |
| `../mspm0_core/` | the clock, delay, pin table and UART0 set-up shared with the NXP and Renesas shims (reused as is) |
| `examples/` | the 13 programs, copied from ARMmbed repositories (Apache-2.0); `upstream.json` holds repository, commit, path and git blob hash of each |
| `build.sh` | `OUT=$PWD/out ./build.sh blinky` or `./build.sh all`; stops when a program's blob hash differs from `upstream.json` |
| `hw_run.sh`, `bench/` | flash one program and run its check under the probe lock; `bench/pulse_pb21.py` drives the S2 pin from the debugger, `bench/dbg.py` reads registers |
| `logs/` | one log per program, plus `build-summary.txt` (code, data and RAM bytes) |

The PWM tables come from `ports/arduino-core-ti/mspm0/variants/lp_mspm0g3507/pin_tables.h`, included by path and not copied or edited.

## Programs

Lines are the upstream file's lines; changed lines are 0 for all of them (`build.sh` refuses otherwise). "Ran" means the program was flashed, read back (`frl verify-image` said the flash holds the image; `frl flash` itself printed FRL-E032 each time) and started. Serial checks are at 9600 baud, the Mbed default; the first line after a reset is garbled by the reset itself, as in the Arduino core's logs.

| Program (upstream path) | Lines | Changed | Built | Ran | How checked | Log |
|---|---|---|---|---|---|---|
| `mbed-os-example-blinky` `main.cpp` | 26 | 0 | yes | yes | LED1 (PA0) read through the debugger for 10 s: half periods 490 to 495 ms (500 ms set) | `logs/blinky.log` |
| `mbed-os-example-blinky-baremetal` `main.cpp` | 20 | 0 | yes | yes | LED1 half periods 494 to 495 ms; printed "This is the bare metal blinky example running on Mbed OS 6.17.0." (the version is the API level of `mbed.h`, not an OS release) | `logs/blinky_baremetal.log` |
| `DigitalOut_ex_1` | 27 | 0 | yes | yes | LED1 half periods 503 ms; serial shows "myled = 1" and "myled = 0" alternating | `logs/digitalout.log` |
| `DigitalIn_ex_1` | 27 | 0 | yes | partly | prints "mypin has value : 1" with S2 untouched. A low level was not shown: the debugger's pin drive gave inconsistent reads, so the read-low case is not proved | `logs/digitalin.log` |
| `InterruptIn_ex_1` | 38 | 0 | yes | yes | the debugger drove S2 (PB21) three times high and released it; the program printed "Count so far:" 1, 2, 3, then 4 (the release is a fourth rising edge) | `logs/interruptin.log` |
| `Ticker_Example` | 36 | 0 | yes | yes | LED2 (PB26) flips every 1973 to 1979 ms (2 s set); the 200 ms loop on LED1 runs beside it | `logs/ticker.log` |
| `Timeout_Example` | 36 | 0 | yes | yes | after a reset LED2 stays low 1972 ms, then changes once and stays; no second change in 10 s | `logs/timeout.log` |
| `Timer_HelloWorld` | 17 | 0 | yes | yes | prints "Hello World!" and "The time taken was 9 milliseconds" (13 characters at 9600 baud, queued into the UART FIFO) | `logs/timer.log` |
| `PwmOut_ex_1` | 19 | 0 | yes | partly | TIMG6 read through the debugger: load 65303, compare 32652 (4 s period, 50%), counter running at the expected 16326 Hz, pin mux set to TIMG6 output. The pin level was not observed (no camera frame, and the GPIO read does not see a pin routed to a timer) | `logs/pwmout.log` |
| `AnalogIn_ex_1` | 19 | 0 | yes | partly | the servo output on D3 (PB7, TIMG8) has a 20 ms period (load 63999) and a 1.14 ms pulse, so `position` read about 0.14. A0 (PA27) has nothing wired, so the number is a floating pin | `logs/analogin.log` |
| `BusOut_ex_1` | 18 | 0 | yes | yes | bit 0 (LED1) half periods 247 to 248 ms, bit 1 (LED2, PB26) 494 to 495 ms, as a binary counter at 250 ms steps | `logs/busout.log` |
| `BufferedSerial_echo` | 39 | 0 | yes | yes | sent "hello mbed" at 9600 baud after the flash; it came back | `logs/bufferedserial_echo.log` |
| `mbed-os-snippet-Serial_LEDControl` | 32 | 0 | yes | partly | the prompt printed and the four "u" sent came back. The upstream program reads up to `sizeof(c)` = 8 bytes into a 1-byte buffer and echoes 8 bytes, so the echo carries stray bytes and the PWM brightness was not read back (the debug connection resets the chip) | `logs/serial_ledcontrol.log` |

Ten of the thirteen ran on the build before one change: PwmOut's compare value was flipped to match what the register readback showed (the output goes high at zero and low at the compare match, so the high time is the compare value). `PwmOut_ex_1`, `AnalogIn_ex_1` and the LED-control program were rerun on the final build; the other ten do not use PwmOut and the rest of the code did not change.

## Pin names

Pin names are numbers `32 * port + bit`; every board name is also a macro that expands to itself, because Mbed programs test `#ifdef LED1`.

| Mbed name | Pin | Where |
|---|---|---|
| `LED1` | PA0 | LED1, red, active high |
| `LED2`, `LED_RED`, `PTB18` | PB26 | RGB LED red |
| `LED3`, `LED_GREEN`, `PTB19` | PB27 | RGB LED green |
| `LED4`, `LED_BLUE`, `PTD1` | PB22 | RGB LED blue |
| `BUTTON1`, `USER_BUTTON`, `SW2` | PB21 | S2, to ground; the layer's default mode for this pin is pull-up (the board has none) |
| `SW3` | PA18 | S1, active high with the board's pull-down |
| `USBTX`, `USBRX` | PA10, PA11 | UART0 through the probe's serial port (`/dev/cu.usbmodem...1`) |
| `A0` to `A5`, `p15` to `p20` | PA27, PA26, PA25 (J1 pin 2), PA24, PB25, PB24 (J1 pin 6) | ADC0 channels 0 to 5 |
| `D0`, `D1` | PA9 (J1 pin 3), PA8 (J1 pin 4) | UART1 position |
| `D2`, `D3`, `D4` | PB0 (J2 pin 12), PB7 (J2 pin 14), PB8 (J2 pin 15) | D3 has a timer output |
| `D5`, `D6`, `D7` | PB16 (J2 pin 11), PB17 (J2 pin 18), PB12 (J2 pin 19) | D5 has a timer output |
| `D8`, `D9`, `D10`, `D11` | PB4 (J4 pin 40), PB1 (J4 pin 39), PB13 (J4 pin 35), PB20 (J4 pin 36) | |
| `D12`, `D13`, `D14`, `D15` | PB9 (J1 pin 7), PB6, PB3 (J1 pin 10), PB2 (J1 pin 9) | PB3 and PB2 are the I2C pair |
| `p5` to `p10` | PB8, PB7, PB9, PB6, PA8, PA9 | the classic SPI and serial positions |
| `p11` to `p14`, `p21` to `p23`, `p27`, `p28`, `p30` | PB0, PB1, PB4, PB13; PB16, PB7, PB6; PB2, PB3; PB20 | |

The header pin numbers come from the hobby-build pin tables in this repository (`portability/hobby/gen_boards.py`) and the Arduino core's README; names without a header pin above are pin names only. A pin that is not on the LQFP-64 package becomes `NC` and every call on it does nothing.

## What the layer covers

| API | Covered |
|---|---|
| `DigitalOut`, `DigitalIn` (`PullNone`, `PullUp`, `PullDown`), `DigitalInOut`, `BusOut` | read, write, `is_connected`, `mode`, assignment and `int` conversion |
| `InterruptIn` | `rise`, `fall` (function, `callback(obj, &method)`, or the older `rise(obj, &method)`), `mode`, `read`; one interrupt per pin |
| `AnalogIn` | `read`, `read_u16`, `read_voltage`, float conversion; ADC0, 12 bit, VDD reference |
| `PwmOut` | `period`, `period_ms`, `period_us`, `write`, `pulsewidth`, `pulsewidth_ms`, `pulsewidth_us`, `read`; pins on the same timer share one period, and a period up to about 4 s works |
| `Ticker`, `Timeout` | `attach` with seconds as a float or as chrono microseconds, `attach_us`, `detach`; callbacks run in the TIMA0 interrupt at 1 MHz resolution |
| `Timer` | `start`, `stop`, `reset`, `read`, `read_ms`, `read_us`, `elapsed_time` |
| `wait`, `wait_ms`, `wait_us`, `ThisThread::sleep_for` (milliseconds or chrono), `thread_sleep_for` | sleep with `WFI` between SysTick ticks |
| `Serial`, `RawSerial`, `BufferedSerial`, `UnbufferedSerial` | `baud`, `set_baud`, `format`, `set_format`, `printf`, `putc`, `getc`, `puts`, `readable`, `writable`, `read`, `write`, `attach` for receive; all four share UART0 with a 256-byte receive buffer; `printf` to stdout goes to the same port |
| `Callback`, `callback()` | functions, lambdas and member functions that fit three words |

## What it does not cover

- RTOS: `Thread`, `Mutex`, `Semaphore`, `Queue`, `Mail`, `EventFlags`, `EventQueue`, `Kernel`. `ThisThread::sleep_for` is a plain sleep.
- Peripherals not written: `SPI`, `I2C`, `CAN`, `AnalogOut`, `BusIn`, `BusInOut`, `PortIn`, `PortOut`, `Watchdog`, `QSPI`, `USB*`, low-power timers (`LowPowerTicker`, `LowPowerTimeout`).
- Networking, file systems and block devices, `mbed_override_console` and `FileHandle`, sleep management, the Mbed `error()` and `MBED_ASSERT` macros.
- `PinMode::OpenDrain`; `PwmOut` is one period per timer; `InterruptIn` has no debounce; the ADC does one conversion per `read`.
- Not Mbed OS: the version macros report the API level of the header (6.17.0).

## What was not exercised

- No wire was fitted. `AnalogIn` read a floating pin; no PWM or Ticker output pin was observed except the LED pins; PwmOut's pin level was not seen.
- Nobody pressed a button. `InterruptIn` ran on edges the debugger drove onto PB21; `DigitalIn` read the unpressed state only.
- The 13 programs are the small ones; none uses a thread, a mutex or a network.
- `BufferedSerial` and `Serial` were checked at 9600 baud only.
- The Arduino core's `analogWrite` sets the compare value to the period minus the duty, which, with the output action read back here (high at zero, low at the match), would invert its duty; that core was not edited or tested for it.
- The board's earlier image was not backed up and was not restored.

## Rebuild

```
cd portability/shim/mbed_on_mspm0
OUT=$PWD/out ./build.sh all                 # or one name: ./build.sh interruptin
python3 tools/frl/lock.py exec --serial <probe serial> -- portability/shim/mbed_on_mspm0/hw_run.sh $PWD/out <name>   # from the repository root
```

`hw_run.sh` flashes with `frl.py flash`, confirms with `frl.py verify-image`, and runs the program's check. It never erases the chip or touches NONMAIN. The debug connection resets the chip, so a register read shows the start-up state.
