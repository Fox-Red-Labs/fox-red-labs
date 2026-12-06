# TivaWare driver calls on the LP-MSPM0G3507

Short answer: a header and one C file answer TI's TivaWare Peripheral Driver Library calls (`SysCtl`, `GPIO`, `UART`, `Timer`, `Interrupt`, `SysTick`, `ADC`, `PWM` and `UARTprintf`) with MSPM0 DriverLib, so TI's own TivaWare examples for the EK-TM4C123GXL LaunchPad development kit build for the LP-MSPM0G3507 with no change to their source (8 examples, 2,051 lines, 0 lines changed). All eight built and ran on the board; none was exercised with a wire, a button press or a scope.

Terms: [vocab](../../../docs/vocab.md). Checked 2026-11-14: MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507. The calls a first project uses are listed in `data/porting/apis/tivaware.json`.

| File | What it is |
|---|---|
| `fr_tiva_mspm0.h`, `fr_tiva_mspm0.c` | TivaWare's constants and call names for GPIO, SysCtl, UART, Timer, Interrupt, SysTick, ADC (sequence 3) and PWM (generator 0), the port F and clock-gating register names a register-level lab uses, and `UARTprintf`; force-included by `build.sh` |
| `../mspm0_core/` | the tick, delay, pin table and UART0 set-up the other vendor shims also call |
| `include/` | header-name forwarders for the TivaWare include paths (`driverlib/gpio.h`, `driverlib/sysctl.h`, `inc/hw_memmap.h`, `utils/uartstdio.h` and the rest); each one includes `fr_tiva_mspm0.h` |
| `examples/` | TI's eight examples, copied from `timothybrown/TivaWare_GCC` (TivaWare C Series 2.1.1.71) at `681a586`; `upstream.json` holds each file's upstream path and git blob hash, and `build.sh` refuses a file that no longer matches |
| `build.sh` | build one example from the terminal: `OUT=$PWD/out ./build.sh hello` |
| `hw_all.sh`, `run_extra.sh`, `check_pins.sh`, `pwm_check.py` | run the examples on the board under the probe lock and check them (see below) |
| `logs/` | the run of each example, the build sizes and the pin timings |

## Pin map

| EK-TM4C123GXL | LP-MSPM0G3507 |
|---|---|
| PF1 red LED, PF2 blue LED, PF3 green LED | PB26, PB22, PB27 |
| PF4 SW1, PF0 SW2 | PA18 (S1, active high; the shim inverts the read so a press reads 0 as on the Tiva kit), PB21 (S2, active low) |
| UART0 PA0 RX, PA1 TX (virtual serial port) | UART0 PA11 RX, PA10 TX (the XDS110 backchannel) |
| PB6 M0PWM0 | PA12 (TIMG0 CC0) |
| PE7 AIN0 | PA27 (ADC0 channel 0) |
| PE1, PE2, PE3 (plain outputs in `interrupts`) | PB0, PB1, PB4 |
| Timer0, Timer1, PWM0 generator 0 | TIMG6, TIMG7, TIMG0 |

The processor stays at 32 MHz. `SysCtlClockSet` records the clock the Tiva code asked for (50 MHz, 20 MHz or 16 MHz in these examples), and `SysCtlClockGet`, `SysCtlDelay`, `TimerLoadSet`, `SysTickPeriodSet` and `PWMGenPeriodSet` scale to it, so delays and periods take the same wall-clock time. The processor is brought up before `main`, because Tiva examples never call a board set-up routine.

## Examples

Line counts are the files as upstream ships them; "changed lines" is the difference to upstream (the build checks the git blob hash). Sizes are in `logs/build-summary.txt`.

| Example (TI path under `examples/`) | Lines | Changed lines | Built | Ran | How checked | Log |
|---|---|---|---|---|---|---|
| `blinky` (boards/ek-tm4c123gxl/blinky) | 94 | 0 | yes | yes | register-level code; PB27 (PF3 green) timed over the debugger: 57 to 63 ms segments, the time of its 200,000-count loop | `logs/blinky.log`, `logs/blinky_pin.log` |
| `project0` (boards/ek-tm4c123gxl/project0) | 114 | 0 | yes | yes | PB26 (red) and PB22 (blue) alternate in 119 to 120 ms segments; the Tiva code asks for 2,000,000 delay counts at 50 MHz, which is 120 ms | `logs/project0.log` |
| `hello` (boards/ek-tm4c123gxl/hello) | 167 | 0 | yes | yes | `Hello, world!` read on the backchannel at 115,200 baud (three times in the capture: the harness resets the board twice); the blue LED blink was not timed | `logs/hello.log` |
| `interrupts` (boards/ek-tm4c123gxl/interrupts) | 549 | 0 | yes | yes | the example's own self-test prints `Interrupt Priority =: Pass  >: Pass  <: Pass` after the equal, decreasing and increasing priority runs; the active and pending words match the Tiva ordering | `logs/interrupts.log` |
| `timers` (boards/ek-tm4c123gxl/timers) | 262 | 0 | yes | yes | `T1` and `T2` flags toggle on the 1 s and 0.5 s timer interrupts, read on the console; the LEDs were not timed | `logs/timers.log` |
| `uart_echo` (boards/ek-tm4c123gxl/uart_echo) | 206 | 0 | yes | yes | `Enter text: ` printed, `abc123` typed over the backchannel, echoed back whole (receive interrupt, ring and handler path) | `logs/uart_echo.log` |
| `pwm_reload_interrupt` (peripherals/pwm/reload_interrupt) | 378 | 0 | yes | yes | banner on the console; TIMG0 `LOAD` 0xF9FF (the 64,000-tick period halved to the 32 MHz clock's tick count) and `CC0` read five times over the debugger: it steps as the reload interrupt widens the pulse; the PA12 pin was not measured | `logs/pwm_reload_interrupt.log`, `logs/pwm_registers.log` |
| `adc_single_ended` (peripherals/adc/single_ended) | 281 | 0 | yes | yes | banner and `AIN0 = 0` lines every 250 ms; PA27 had nothing wired, so the value is not checked against a voltage | `logs/adc_single_ended.log` |

All eight: 2,051 lines, 0 changed.

## What was not exercised

No wires are fitted to the board and nobody pressed a button during these runs. The RGB LED colours were not looked at: the LED rows are pin timing read over the debugger. Not exercised: the buttons (the S1 inversion and the pull settings are written but no run reads them), the PWM output pin (PA12) and its duty cycle against a scope, the ADC against a known voltage (PA27 floats, so the one reading of 0 says the conversion path runs, not that it is accurate), and every call in the table below that no example here uses.

## What differs from the Tiva kit

| Difference | What the shim does |
|---|---|
| MSPM0 has no bit-band alias | `HWREGBITW(&word, n)` on a RAM word works with a literal bit number; bit-banding a peripheral register does not |
| No software-trigger register on Cortex-M0+ | the three interrupts the `interrupts` example raises (`INT_GPIOA`, `INT_GPIOB`, `INT_GPIOC`) run on NVIC lines 0 to 2 (GROUP0, GROUP1, TIMG8), and `NVIC_SW_TRIG` is the NVIC set-pending register, so a write of `INT_x - 16` raises the line |
| No active-interrupt register on Cortex-M0+ | `NVIC_ACTIVE0` is a word the shim keeps for those three lines |
| Four priority levels, not eight | `IntPrioritySet` keeps the top two of the three Tiva priority bits |
| The UART FIFOs are 4 bytes deep, the Tiva ones 16 | `UARTCharPutNonBlocking` waits for room instead of dropping the byte; the receive FIFO is drained by UART0's interrupt into a 128-byte ring, and the Tiva handler runs from a second, lower-priority interrupt (UART3's vector) |
| Register-level port F code (`blinky`) | `GPIO_PORTF_DATA_R`, `_DIR_R`, `_DEN_R` and `_PUR_R` are plain variables; a 1 ms SysTick hook copies them to the mapped pins and reads inputs back, so a pin changes up to 1 ms after the write |
| `SysTickPeriodSet` | the 1 ms tick other shims use is replaced; SysTick counts down from at most 2^24 ticks, so periods longer than 0.52 s are cut to that |
| Timers are 16 bits behind a prescaler | `TimerLoadSet` picks the prescaler so a period up to about 4 s fits; the load value read back is the Tiva one |
| GPIO interrupts (`GPIOIntTypeSet`, `GPIOIntEnable`, `IntRegister` and the like), I2C, SSI, uDMA, other ADC sequencers, PWM generators 1 to 3, UART1 to 7, `UARTgets` echo details | not covered |

## What the shim does not cover

Only the calls in `fr_tiva_mspm0.h`. A call that is missing fails to link, so a gap shows up at build time. `data/porting/apis/tivaware.json` lists the calls a first project uses; GPIO interrupts, I2C master and SSI are listed there and not built here. Register-level code beyond port F and clock gating (`HWREG` on other addresses) is not mapped. Boards other than the LP-MSPM0G3507 need new pin lines in `fr_map` and in `../mspm0_core/fr_core.c`.

## Rebuild and run

```
OUT=$PWD/out ./build.sh <example>          # blinky project0 hello interrupts timers uart_echo pwm_reload_interrupt adc_single_ended
python3 tools/frl/frl.py backup --board mspm0g3507 --probe <probe serial>
python3 tools/frl/lock.py exec --serial <probe serial> -- portability/shim/tivaware_on_mspm0/hw_all.sh $PWD/out
```

`hw_all.sh` flashes one image per example with `../hw_run.py` (no erase-first write, no NONMAIN access), types the test line where an example reads the console, and checks the printed text. `check_pins.sh` times the LED pins over the debugger. `hw_run.py` reports FRL-E032 on some of these images; it accepts the flash only when `frl verify-image` says the flash holds exactly the image.
