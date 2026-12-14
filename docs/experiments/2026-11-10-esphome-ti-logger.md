<!-- experiment
id: E319
board: LP-EM-CC2755P10
date: 2026-11-10
status: works
reached: verified
line: `logger:` in an ESPHome YAML on the cc27xx and cc23xx platforms writes ESPHome's log to the LaunchPad kit's backchannel UART at 115200 baud, and `esphome logs` shows it. The first build printed nothing because ESPHome's log level reaches the compiler as a build flag the platform did not pass on; with the flag passed, the whole boot log, component dumps and sensor lines arrive. The log strings' flash cost was not measured separately (no logger-off build was saved).
stop: none
-->
# Can ESPHome's logger and `esphome logs` work on the Zigbee platforms?

**Short answer.** Yes. With `logger:` in the YAML, the cc27xx platform (LP-EM-CC2755P10) and the cc23xx platform (LP-EM-CC2340R5) print ESPHome's log on the probe's first serial port at 115200 baud (`/dev/cu.usbmodem<probe serial>1`), and `esphome logs <yaml> --device <port>` reads it with no extra step. The boot lines, every component's `dump_config`, the Zigbee signals and each sensor update arrive, for example `[I][logger:036]: Log initialized` and `[D][zigbee.sensor:020]: Set attribute endpoint: 4, present_value 19.437500`. Build and flash the image first with `esphome compile` and `esphome upload` (the [platform README](../../ports/esphome-ti/README.md) has the steps). On the CC2755P10, ESPHome's stack-trace decoding printed "no compatible analyzer found for target platform cc27xx" (observed, not saved; the CC2340R5 wording was not checked; harmless, see [the FAQ entry](../../cc2755p10/FAQ.md)).

Terms: [vocab](../vocab.md). Short glosses: `dump_config` is the method every ESPHome component has that prints its settings at boot. `pre_setup` is the logger's first start-up call, before the other components. `write_msg_` is the logger's one output function; each log line passes through it. `hardware_uart` is the logger option that picks which UART ESPHome writes to. UART2 is TI's serial-port driver. The CC2755P10 backchannel pins are DIO1 (chip TX) and DIO2 (chip RX); on the CC2340R5 they are DIO20 (chip TX) and DIO22 (chip RX), from the pin tables in the [platform README](../../ports/esphome-ti/README.md). The platforms are in [ports/esphome-ti](../../ports/esphome-ti/README.md); the first proof was [E192](2026-10-13-esphome-cc27xx-platform.md), which had no logger.

**Question.** Can `esphome logs` read a TI LaunchPad running the cc27xx or cc23xx platform, as it does for other ESPHome boards?

**Minimal setup.** In the YAML, add `logger:` (on the CC2340R5 also `tx_buffer_size: 256`):

```yaml
logger:
  level: DEBUG
  tx_buffer_size: 256   # CC2340R5 only: 36 kB of RAM
```

Then read it with `esphome logs frl-cc23xx.yaml --device /dev/cu.usbmodem<probe serial>1` (115200 baud; use the YAML you built, such as `frl-cc27xx.yaml`).

**What was expected, written down before the build.** ESPHome's own Zephyr logger needs Zephyr's UART API, so the platform would need a replacement `write_msg_` on TI's UART2 driver, as the cc35xx platform already had for the Wi-Fi board. The UART instance has to be a SysConfig entry on the backchannel pins (DIO1 and DIO2 on the CC2755P10). Expected cost: a few kB of flash. Expected trouble: the logger's schema asks the platform which UARTs it has and raises `NotImplementedError` for a platform outside ESPHome's tree.

**What was tried.**

1. Copied ESPHome's logger sources into the build with the Zephyr branch switched off, and added `shim/logger_f3.cpp` (UART2 open in `pre_setup`, `write_msg_` through a mutex because two tasks log). `periph.py` adds the UART2 instance to the Zigbee SysConfig file when the YAML has `logger:`.
2. First flash: only a debug line written straight to the UART appeared; ESPHome's own lines did not. A register read showed a counter added to `write_msg_` at 0: nothing reached it (observed, not saved). Cause, our mistake: ESPHome sets the log level (`ESPHOME_LOG_LEVEL`) as a compiler flag, not in `defines.h`, so every `ESP_LOG` call was compiled out because our platform did not pass the flag. The platform now passes ESPHome's `-D` build flags to TI Arm Clang.
3. Second flash: the full log. `esphome logs` worked on the first try.

**How far it got.** The CC2755P10 log was seen on 2026-11-10. For the CC2340R5 the results row records a build with the logger that was flashed on the same date; the log read from it is observed, not saved. No console capture of either is saved.

| Step | Result | Cause tag | What fixed it |
|---|---|---|---|
| `logger:` with a default `hardware_uart` | `NotImplementedError` in ESPHome's `uart_selection` ([FAQ](../../cc2755p10/FAQ.md)) | Third-party behavior | ESPHome's hook has no answer for a platform outside its tree; ours now refuses a `hardware_uart:` choice and logs to the backchannel UART |
| Log lines after the first flash | None, only a direct UART write ([FAQ](../../cc2755p10/FAQ.md)) | Our mistake | Pass ESPHome's build flags to the compiler |
| Log on the CC2755P10, 2026-11-10 | Boot, dump and sensor lines (observed, not saved; the size of the first 40 s was not kept) | | |
| Log on the CC2340R5 | The same, with `tx_buffer_size: 256` (observed, not saved) | | |
| CC2340R5 without `tx_buffer_size: 256` | Not tried ([FAQ](../../cc2340r5/FAQ.md)) | Unknown | |
| A larger Zigbee role on the CC2340R5 with the logger | Not built | Unknown | |

**The line.** None reached. Sizes from the results rows (kB = 1,024 bytes): the CC2755P10 build with logger, GPIO switches, die temperature and saved settings used 275.3 kB of flash (linker map). The logger's own flash cost was not measured, since no logger-off build was saved. On the CC2340R5 end device with the logger, I2C, PWM and settings, 34.3 of 36.0 kB of static RAM was used, leaving 1.7 kB free at link time. Separately, the FreeRTOS heap showed 1.4 kB free and 1.38 kB lowest ever over four boots (the row records this; the individual boot readings are not saved).

**What this does not establish.** Two tasks write to one buffer, so a rare interleaved line is possible; none was seen in about 100 kB of log (observed, not saved). Baud rates other than 115200 were not tried. Only macOS was used (an Intel Mac, macOS 15.7, with ESPHome 2026.9.1; see the platform README). A CC2340R5 image of the larger role with the logger was not built.

**Effort.** About 1 hour 15 minutes, of which 25 minutes went to the missing log level flag (observed, not saved).

**Verdict.** Good. One new shim file and one SysConfig entry; the cost was the compile flag that hid every log call.
