# How is the `uart:` bus built for the TI platforms, and why this way?

**Answer.** ESPHome has no way to add a UART backend from outside, so the platform patches ESPHome's own `uart/__init__.py` in memory when ESPHome imports it. The patch applies only to the exact file of ESPHome 2026.9.1 and refuses any other file with an error that names the versions. The bus itself is a C++ class on TI's UART2 driver. Status: builds; not run on a board. The page for the result is [README.md](README.md).

Terms: [vocab](../../docs/vocab.md). A **ring buffer** is a block of RAM the driver fills with received bytes while the program is busy. A **FIFO** is the chip's own 8-byte receive buffer in front of that ring. An **import finder** is a Python hook that runs when ESPHome loads a module. The **anchor** is the one line of ESPHome's file that the patch replaces.

## What ESPHome 2026.9.1 offers

ESPHome picks the UART class in `esphome/components/uart/__init__.py`, in `_uart_declare_type`: an if-chain over ESP8266, ESP32, RP2, LibreTiny and host that ends in `raise NotImplementedError`. The same file's `CONFIG_SCHEMA` holds that function by reference. On the C++ side a backend is a `UARTComponent` subclass (`uart_component.h`) with the pure virtuals `write_array`, `peek_byte`, `read_array`, `available` and `flush`, plus `check_logger_conflict`. The package has no `register_uart`, backend table or entry point, so ESPHome 2026.9.1 has no hook for another backend.

## The patch

`components/cc27xx/uart_ti.py` does this:

1. The platform calls `install_hook()` when it is imported, before ESPHome first imports `uart`. That puts an import finder first on `sys.meta_path`.
2. When ESPHome imports `esphome.components.uart`, the finder reads ESPHome's `__init__.py`, skips the cached `.pyc`, and compiles the patched text in memory. No file in ESPHome's folder is edited.
3. The patch (about 35 lines) replaces the last line of `_uart_declare_type` so a TI target returns `TiUartComponent` instead of raising, and appends the class declaration, a wrapper around `to_code` that adds the `#include` of the TI header once, and a final-validate step that runs the pin check.
4. The schema, `uart.write`, `debug:`, `UARTDevice` and the packet transport of ESPHome's uart component are used unchanged.

**When it refuses.** `patch_uart_source()` raises `PatchError` unless the file is byte for byte ESPHome 2026.9.1's `uart/__init__.py` (SHA-256 `0ae7b6d9277aa5b1829f90b0da42682f09b9a8e2056a116fc00b02b45005c621`). The message names the ESPHome version found, the version expected (2026.9.1) and what to do: install 2026.9.1, or check the new file against the patch and update the two constants in `uart_ti.py`. After the hash passes it also refuses if the anchor does not occur exactly once, if the file has no module-level `async def to_code`, or if it already defines `FINAL_VALIDATE_SCHEMA`. The host tests accept the real 2026.9.1 file, refuse a copy with one byte changed far from the anchor, refuse a file without the anchor, and refuse a changed file through the import hook (`logs/test-run1.txt`). How the `esphome` command prints the error on screen was not run; the host test calls the loader directly.

**Other platforms in the same process.** The finder applies once a TI platform has loaded, but every added line runs only when the target platform is `cc27xx` or `cc23xx`: the new branch comes after every upstream branch, the `to_code` wrapper passes through, and the final-validate step returns the config unchanged. A host test confirms an `nrf52` target still gets `NotImplementedError`. A TI YAML with no `uart:` never imports the module, so it is neither patched nor refused.

The platform already makes this kind of workaround for the logger and for `cv.only_on` (`platform_factory.py`).

## Alternatives that were rejected

All six are reasoned, not tried: none was built.

| Alternative | Why not (reasoned, not tried) |
|---|---|
| An external component named `uart` that replaces ESPHome's | ESPHome copies only the files of the component folder that wins, so the replacement would need copies of `uart.cpp`, `uart_component.cpp`, the debugger and the automation headers: a fork of ESPHome's GPL code that drifts with each release |
| An external `uart` that imports ESPHome's from another path and re-exports it | `CONFIG_SCHEMA` is built at import and holds `_uart_declare_type` by reference, so replacing the function afterwards changes nothing; the module has to be rebuilt anyway |
| Patching `cv.GenerateID`'s type function after import | Voluptuous compiles the schema when it is constructed, so a late patch would not be seen |
| Declaring the TI platform as `host` or `esp32` to reach an existing branch | Pulls in `uart_component_host.cpp` or ESP-IDF code that does not build on TI |
| Waiting for ESPHome to add a TI backend | ESPHome has no TI platform; the lab's platforms are out of tree |
| A separate `ti_uart:` component with its own schema | Every component that takes `uart_id`, the radar's included, expects ESPHome's `UARTComponent` id type and `uart.UART_DEVICE_SCHEMA`, so a second bus type would not plug in |

## The Python side

`plan()` reads each `uart:` block and checks it against the board's pin table (`ports/esphome-ti/components/cc27xx/pindata.json`). The UART peripheral is picked from the pins: a TX pin must carry `UARTnTXD` and the RX pin `UARTnRXD` for the same `n`. The logger's UART0 is reserved, one peripheral serves one bus, baud is 1200 to 921,600 and the RX ring is 16 bytes to 4 kB. Pins that the table lists as SPI flash lines (DIO3 and DIO4 on the CC2755P10) are refused and are not offered in the message; the SWD and crystal pads are refused by the platform's own pin check. `final_validate()` runs these checks at `esphome config` time, with the YAML line. `syscfg()` writes one `UART2` instance per bus (`CONFIG_FRL_UART2_BUS_n`, non-blocking mode, ring sizes, the two pins). `header()` writes `FRL_UART_BUSES`, a table keyed by the DIO numbers of `tx_pin` and `rx_pin`, so the C++ finds its instance without a build-order assumption. Pins are fixed at build time in SysConfig, as for I2C and ADC in this platform, so `DIO21`, `21` and `P0.21` all work.

`rx_buffer_size` sets the RX ring. The TX ring is fixed at 128 bytes. `rx_full_threshold`, `rx_timeout`, `flush_timeout` and `flow_control_pin` are ESP32-only keys in ESPHome; this component does not support them.

## The C++ side

`TiUartComponent` (`uart_f3.cpp`, `uart_component_ti.h`) opens the instance in `setup()` in UART2's non-blocking mode, with a callback for the events overrun, framing, parity, break, transmit begin and transmit finish, and turns the receiver on in `setup()`. The callback only counts and sets a flag; `loop()` logs the counts at most once a second.

- `write_array()` copies into the 128-byte TX ring and waits 1 ms at a time while TI's driver answers "no room" (`UART2_STATUS_EAGAIN`), up to the time the bytes need at the line rate plus 50 ms. It then drops the rest and logs how many. Any other status from `UART2_write` stops the write at once, counts an error, drops the rest and logs the status.
- `read_array()` follows ESPHome's other backends: it waits up to 100 ms for the requested bytes (`check_read_timeout_`) and returns false without consuming anything when they do not arrive.
- `peek_byte()` holds one byte aside, because UART2 has no peek.
- `flush()` waits for the driver's "transmit finished" event for at most 136 frame times plus 20 ms.
- `debug:` hooks are called as in ESPHome's own backends.

The host tests run this class against a fake of TI's UART2 driver that the lab wrote, so they test this code's logic and not TI's driver.
