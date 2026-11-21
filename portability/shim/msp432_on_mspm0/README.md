# MSP432 DriverLib code on the LP-MSPM0G3507

Short answer: a header and one C file answer the SimpleLink MSP432 DriverLib calls a first project uses (81 functions, each also as `MAP_` and `ROM_`) with MSPM0 DriverLib, so eight of TI's own MSP432P401R LaunchPad examples build for the LP-MSPM0G3507 with no change to their source (876 lines, 0 lines changed) and all eight run on the board. Three of them are checked only as far as a debugger can check them: no wire is fitted and no button can be pressed, so the buttons, the PWM pin and the ADC input are not exercised from outside the chip (the button path is driven by setting the pin's interrupt flag from the debugger).

Terms: [vocab](../../../docs/vocab.md). Checked 2026-11-14: MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507. The MSP432 is an older generation that TI no longer recommends for new work.

| File | What it is |
|---|---|
| `fr_msp432_mspm0.h`, `fr_msp432_mspm0.c` | the MSP432 types, constants and call names for GPIO, WDT_A, CS, PCM, Interrupt, SysTick, Timer_A (up mode, PWM), Timer32, UART (EUSCI_A0) and ADC14 (one channel), plus the MSPM0 vector handlers that call the MSP432 handler names |
| `include/driverlib.h`, `include/ti/devices/msp432p4xx/driverlib/driverlib.h` | both header names existing projects use, forwarding to the shim header |
| `../mspm0_core/` | the pin table and UART0 set-up shared with the other vendor shims |
| `examples/` | TI's eight examples from the SimpleLink MSP432P4 SDK, copied from a public GitHub mirror at `002fd48`; `upstream.json` holds each file's git blob hash (BSD-3-Clause, TI) |
| `check_upstream.py` | fails when any example differs from its recorded hash; `build.sh` runs it first |
| `build.sh` | build one example from the terminal: `OUT=$PWD/out ./build.sh gpio_toggle_output` |
| `logs/` | the run of each example and the build sizes |

Pin map (MSP432P401R LaunchPad kit pin to LP-MSPM0G3507 pin):

| MSP432 pin | Use | MSPM0 pin |
|---|---|---|
| P1.0 | red LED | PA0 (LED1) |
| P1.1, P1.4 | buttons S1, S2 | PA18, PB21 |
| P1.2, P1.3 | UART receive, transmit | PA11, PA10 (the probe's serial port) |
| P2.0, P2.1, P2.2 | RGB LED | PB26, PB27, PB22 |
| P2.4 | Timer_A0 output 1 (PWM) | PA12 (TIMG0 channel 0) |
| P5.5 | ADC input A0 | PA27 (ADC0 channel 0) |

S1 reads high when pressed on this board and S2 reads low, while the MSP432 examples treat both as active low with a pull-up. The shim flips the level, the pull and the edge for S1 so the example logic is unchanged.

| Example | Lines | Changed | Built | Ran | How checked | Log |
|---|---|---|---|---|---|---|
| `gpio_toggle_output` | 80 | 0 | yes, 2,752 B code | yes | LED1 pin timed by the debugger: toggles every 1 to 3 ms (the loop is CPU-bound, so it runs about ten times faster than at 3 MHz) | `logs/gpio_toggle_output.log` |
| `systick_interrupt_gpio_blink` | 90 | 0 | yes, 3,592 B | yes | LED1 timed: 489 to 495 ms per half period; the program expects 0.5 s (1,500,000 ticks of 3 MHz). Timing runs about 1% short in the sampler on every example | `logs/systick_interrupt_gpio_blink.log` |
| `timer_a_upmode_gpio_toggle` | 101 | 0 | yes, 4,400 B | yes | LED1 timed: 247 to 248 ms per half period; the program expects 0.25 s | `logs/timer_a_upmode_gpio_toggle.log` |
| `uart_pc_echo_12mhz_brclk` | 125 | 0 | yes, 3,480 B | yes | sent "hello, msp432" to the serial port at 9600 baud, got it back; nothing came back at 115200, as the example's divider says 9600 | `logs/uart_pc_echo_12mhz_brclk.log` |
| `gpio_input_interrupt` | 100 | 0 | yes, 4,392 B | yes, button not pressed | the debugger set the PA18 pin interrupt flag; the vector, the shim and `PORT1_IRQHandler` ran and LED1 toggled once and the flag cleared. The program waits in `PCM_gotoLPM3`, which runs as SLEEP0 | `logs/gpio_input_interrupt.log` |
| `timer32_periodic_mode_led_toggle` | 112 | 0 | yes, 6,640 B | yes, button not pressed | same flag trick: LED1 high 0.4 s after, low about 2 s after; the one-second length is read from the timer, not timed to the millisecond | `logs/timer32_periodic_mode_led_toggle.log` |
| `timer_a_pwm_mode` | 129 | 0 | yes, 5,176 B | yes, pin not read | timer registers read through the debugger: counting, period register 31,999, compare 28,800 (32,000 minus the 3,200 duty). The pin level is not visible to the debugger and no wire is fitted; polarity follows TI's MSPM0 PWM example | `logs/timer_a_pwm_mode.log` |
| `adc14_single_conversion_repeat` | 139 | 0 | yes, 3,344 B | yes, input floating | the ADC result register changed between two reads and the interrupt re-triggers each conversion; the pin is not wired, so the value is noise and no accuracy is claimed | `logs/adc14_single_conversion_repeat.log` |

Total 876 lines, 0 changed. Build sizes: `logs/build-summary.txt`.

## What the clock is

The chip runs at 32 MHz (the SysConfig default) whatever the program asks for. `CS_` calls are accepted and recorded in a small model of the MSP432 clock tree (DCO, REFO, MCLK, SMCLK, ACLK, dividers); `CS_getMCLK()` and the others report that model, not the real clock. Every time and rate the program works out from it is converted: a SysTick period of 1,500,000 counts becomes 16,000,000 core clocks, Timer_A and Timer32 tick rates are matched with the nearest MSPM0 divider (Timer_A within about 0.2%), and the UART baud rate is computed from the example's divider values. `PCM_setPowerState`, `FlashCtl_setWaitState` and the FPU calls are accepted and do nothing.

## What the shim does not cover

- Only the calls in the header exist. SPI, I2C, DMA, RTC, WDT interval mode, AES, CRC, comparators, flash programming and the other Timer_A modes (continuous, up-down, capture) are not written; a program that uses them fails to link.
- Low-power modes: `PCM_gotoLPM0` and `PCM_gotoLPM3` both wait in SLEEP0. LPM3.5, LPM4.5 and any deeper state are not entered, so a wake-up from them is not modelled.
- The ADC is 12 bits, shifted up two bits so a 14-bit program's scale holds; one channel (A0), supply reference, one memory register, single-conversion trigger.
- Timer_A is up mode and PWM on Timer_A0 output 1 and up mode on Timer_A1; Timer32 is one instance. Timer32 counts at 32 MHz divided by 1 to 8 with the count scaled, since that timer has no prescaler.
- Loops that wait by counting (as `gpio_toggle_output` does) are not slowed to the MSP432's speed; they run about ten times faster.
- UART: EUSCI_A0 only; MSB-first mode and clock sources other than SMCLK and ACLK are not handled; the baud rate is rounded by the MSPM0 divider.
- Interrupt handler names reached: `PORT1_IRQHandler` to `PORT6_IRQHandler`, `TA0_0_IRQHandler`, `TA1_0_IRQHandler`, `T32_INT1_IRQHandler`, `EUSCIA0_IRQHandler`, `ADC14_IRQHandler`, and `SysTick_Handler` directly. `TA0_N` and `TA1_N` handlers are never called. Interrupt priorities are not modelled.
- Not exercised: the S1 and S2 buttons, the RGB LED pins, the PWM output pin, a real ADC voltage. 

## How to rebuild

```
OUT=$PWD/out ./build.sh gpio_toggle_output     # also: gpio_input_interrupt systick_interrupt_gpio_blink timer_a_upmode_gpio_toggle
                                               # timer32_periodic_mode_led_toggle uart_pc_echo_12mhz_brclk timer_a_pwm_mode adc14_single_conversion_repeat
```

For your own lab code: put the `.c` in `examples/`, include `<ti/devices/msp432p4xx/driverlib/driverlib.h>` as before, and run `build.sh <name>`. Flash and check as for the other shims: `../hw_run.py <image> <log>` under the probe lock after `tools/preflight_image.py mspm0g3507 <image>`.
