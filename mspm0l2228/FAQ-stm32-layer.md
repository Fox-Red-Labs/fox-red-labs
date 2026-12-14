# LP-MSPM0L2228: STM32 HAL layer, low power, RTC and LCD

Terms: [docs/vocab.md](../docs/vocab.md). Measured 2026-12-08 on one board. Back to [FAQ.md](FAQ.md).

The layer's pages: `portability/shim/stm32hal_on_mspm0/LOW-POWER.md`, `PERIPHERALS-mspm0l2228.md`, `METERING.md`. Logs are in `portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/` (file names below are in that folder).

### The RTC date is still there after a reset and after I flashed a new image. Is that a bug?

No. RTC_A and the eight scratchpad words sit in the battery-backed domain, and neither a debugger reset, a software reset nor a flash clears them. A test that starts from "the RTC is blank" must clear them or read the reset cause first (`lp-selftest-run1.log`). A program that depends on the old 2000-01-01 start should check `__HAL_RTC_GET_FLAG(&hrtc, RTC_FLAG_INITS)`, which reads 0 until the program sets a time or a date.

### `printf("%u")` and `%08x` print nothing on this build.

TI Arm Clang's small C library printed the format with no digits for `%u` and `%08x`, while `%d` and `%x` worked. Use `%d` and `%x`; `lp-probe-run1.log` shows the blanks and `lp-selftest-run1.log` the fixed lines. The layer's own `BSP` trace uses `%u`, so its tick numbers print blank here.

### The reset cause reads 0 the second time.

The chip's reset-cause register clears when read. The layer reads it once at start-up (`fr_pwr_reset_cause()`); a program that reads `DL_SYSCTL_getResetCause()` itself after that sees 0. Values seen: 0x1a debugger reset, 0x1d `NVIC_SystemReset`, 0xd the layer's boot reset after STANDBY (`lp-selftest-run1.log`).

### The RTC one-second interrupt arrives before the seconds register changes.

Reading the time inside the 1 Hz prescaler interrupt gave the old second, so an alarm for the new second fired one second late (the first version of T4 took 4.0 s for a 3 s alarm). The layer waits for the register to change before it compares (`lp-selftest-dev4.log` against `lp-selftest-dev6.log`). A calendar write also needs a read-back before the next read.

### The time-stamp event fires but no cause bit is set.

The interrupt flag rises a few 32.768 kHz cycles before the cause bit (`TSSTAT`), so a handler that reads the cause at once sees 0 (`tamp_dbg`, same fix in `lp-selftest-dev6.log`). The layer waits up to about 1 ms for the bit. Only tamper I/O 0 (PA7, J3 pin 5) and 1 are bonded on this package: a scan of all 16 saw events on those two (`lp-probe3-run1.log`). The time-stamp source mask in `TSCTL` persists across resets, so old settings stay on until written.

### STOP wakes at once.

The 1 ms SysTick pending flag ended every WFI with interrupts masked. Stopped the tick during STOP and STANDBY, as the core clock stops there anyway (`lp-selftest-dev1.log` against `dev3`).

### STANDBY resumes after the call instead of restarting.

On this chip STANDBY keeps RAM and continues. ST's STANDBY restarts the program. The layer resets the chip on wake and keeps `PWR_FLAG_SB` in the scratchpad (`lp-selftest-run1.log`, T10).

### SHUTDOWN is not run.

The SDK's example wakes it only from a pin, and no pin can be driven without hands, so no image was flashed.

### A sleeping image locks the debugger out.

Not seen here. The layer holds the first low-power entry until the program has run 3 s (`FR_LP_BOOT_GUARD_MS`) and every test image wakes by itself within seconds. A flash takes 30 s or more on a loaded Mac, so a log window under 60 s can miss the first lines (`st_rtc_alarm-run1.log` shows the previous image's tail).

### `HAL_LCD_Init` does not set the duty or the pins.

ST's `Duty`, `Bias`, `Prescaler` and `VoltageSource` are accepted and not applied: SysConfig sets them in `boards/mspm0l2228/lcd.syscfg` (1/4 duty, four COM lines on PB24 to PB27, crystal clock). Build with that file; the glass was not looked at, only the controller's memory was read back (`lcd-selftest-run1.log`).


### The clock self-test's SPI row fails at 0.80 Mbit/s.

ST's 64 MHz / 64 asks for 1 Mbit/s; the divider register holds the right value (15, so 1 Mbit/s on the wire) but 4 kB took 40 ms, 0.80 Mbit/s over the whole transfer. The same row passes on the G5187. Not chased (`selftest-clock-run1.log` to `-run3.log`, C10).

### ST's PWR_STANDBY shows only one cycle in a log.

A flash and verify takes 30 s or more here, then the example waits 5 s before it sleeps, so an 80 s capture ends after one STANDBY and wake (`st_pwr_standby-run1.log`). Capture 120 s or more to see the second cycle.
