# SPDX-License-Identifier: MIT
"""A `uart:` bus for the TI F3 ESPHome platforms (cc27xx, cc23xx), on TI's UART2 driver.

ESPHome 2026.9.1 picks the UART class inside `esphome/components/uart/__init__.py` (`_uart_declare_type`) with an
if-chain over the chip families it knows and raises NotImplementedError for any other target. ESPHome has no
registration hook for another backend. This module supplies one without editing ESPHome's files on disk. It patches
ESPHome's module in memory at import time, and only when that file is byte for byte the 2026.9.1 file (EXPECTED_UART_SHA256);
any other file raises PatchError:

  * `install_hook()` puts an import finder in front of `esphome.components.uart`. The finder loads ESPHome's own
    uart/__init__.py unchanged except for `patch_uart_source()`: a TI branch in `_uart_declare_type`, the class name
    `TiUartComponent`, one `#include` added to the generated code, and a final-validate step for the pins.
    Every other part of ESPHome's uart component (schema, uart.write, debug:, UARTDevice, packet transport) is used as is.
  * `plan()` checks the YAML's uart blocks against the board's pin table and TI's driver limits, and picks the UART
    peripheral from the pins. `syscfg()` and `header()` turn the plan into SysConfig text and a C header, the same way
    periph.py does for I2C, ADC and PWM.

Everything here runs on the host with no TI tool (tests/test_uart_ti.py).
"""

from __future__ import annotations

import importlib.abc
import hashlib
import importlib.machinery
import logging
import re
import sys

_LOGGER = logging.getLogger(__name__)

TI_PLATFORMS = ("cc27xx", "cc23xx")
UART_MODULE = "esphome.components.uart"
MARK = "# FRL-TI-UART-PATCH"

# TI's UART2 SysConfig takes ring buffers of at least 16 bytes (UART2LPF3.syscfg.js validate()).
MIN_RING_BYTES = 16
# ESPHome's default rx_buffer_size is 256. The chips have 36 kB (CC2340R5) and 128 kB (CC2755P10) of RAM; refuse more
# than 4 kB for one ring so a typing slip does not eat the heap.
MAX_RING_BYTES = 4096
TX_RING_BYTES = 128
# TI's own SysConfig baud list ends at 921600; the driver takes any value the clock divider can make, but nothing above
# the list has been checked against TI's documents here, so it is refused rather than guessed.
MAX_BAUD = 921600
MIN_BAUD = 1200
# The LaunchPad kit's XDS110 backchannel (the logger) is UART0 on both boards.
LOGGER_UART = 0


class UartPlanError(ValueError):
    pass


def _signals(pins: dict, dio: int) -> list[str]:
    return pins[dio]["signals"]


def _peripherals(pins: dict, dio: int, kind: str) -> list[int]:
    """UART numbers whose TXD (or RXD) signal this DIO can carry."""
    out = []
    for s in _signals(pins, dio):
        m = re.fullmatch(rf"UART(\d)({kind})", s)
        if m:
            out.append(int(m.group(1)))
    return sorted(out)


def _flash_line(pins: dict, dio: int) -> str | None:
    """The board's note when this DIO is an SPI flash line (from the platform's pin table), else None."""
    for use in pins[dio].get("use", []):
        if "SPI flash" in use:
            return use
    return None


def _valid_pins(pins: dict, kind: str) -> str:
    rows = {}
    for dio in sorted(pins):
        if _flash_line(pins, dio):
            continue  # not offered: plan() refuses these
        for n in _peripherals(pins, dio, kind):
            rows.setdefault(n, []).append(f"DIO{dio}")
    return "; ".join(f"UART{n}: {', '.join(v)}" for n, v in sorted(rows.items()))


def _uart_count(pins: dict) -> int:
    return len({n for d in pins for k in ("TXD", "RXD") for n in _peripherals(pins, d, k)})


def uart_for_pins(pins: dict, tx: int | None, rx: int | None) -> int:
    """The UART peripheral that can carry both pins. Raises UartPlanError with the pins that would work."""
    cands: set[int] | None = None
    if tx is not None:
        if tx not in pins:
            raise UartPlanError(f"tx_pin DIO{tx} does not exist on this chip")
        t = set(_peripherals(pins, tx, "TXD"))
        if not t:
            raise UartPlanError(f"tx_pin DIO{tx} cannot carry a UART TXD signal here; TXD pins: {_valid_pins(pins, 'TXD')}")
        cands = t
    if rx is not None:
        if rx not in pins:
            raise UartPlanError(f"rx_pin DIO{rx} does not exist on this chip")
        r = set(_peripherals(pins, rx, "RXD"))
        if not r:
            raise UartPlanError(f"rx_pin DIO{rx} cannot carry a UART RXD signal here; RXD pins: {_valid_pins(pins, 'RXD')}")
        cands = r if cands is None else cands & r
    if not cands:
        raise UartPlanError(
            f"tx_pin DIO{tx} and rx_pin DIO{rx} belong to different UART peripherals; "
            f"TXD pins: {_valid_pins(pins, 'TXD')}. RXD pins: {_valid_pins(pins, 'RXD')}"
        )
    return min(cands)


def plan(buses: list[dict], pins: dict, logger_on: bool) -> list[dict]:
    """buses: [{tx, rx, baud, rx_buffer_size, data_bits, stop_bits, parity}] (pins as DIO numbers or None).
    Returns the same list with `uart` (peripheral number), `rx_ring`, `tx_ring`, `direction` and `index` added."""
    out = []
    used_uarts: dict[int, int] = {}
    used_pins: dict[int, int] = {}
    for i, b in enumerate(buses):
        tx, rx = b.get("tx"), b.get("rx")
        if tx is None and rx is None:
            raise UartPlanError(f"uart #{i}: give tx_pin, rx_pin or both (a `port:` is for the host platform only)")
        baud = int(b["baud"])
        if not MIN_BAUD <= baud <= MAX_BAUD:
            raise UartPlanError(f"uart #{i}: baud_rate {baud} is outside {MIN_BAUD} to {MAX_BAUD} (TI's UART2 SysConfig list ends at {MAX_BAUD})")
        ring = int(b.get("rx_buffer_size", 256))
        if rx is not None and not MIN_RING_BYTES <= ring <= MAX_RING_BYTES:
            raise UartPlanError(f"uart #{i}: rx_buffer_size {ring} is outside {MIN_RING_BYTES} to {MAX_RING_BYTES} bytes (TI's driver needs at least {MIN_RING_BYTES})")
        if int(b.get("data_bits", 8)) not in (5, 6, 7, 8):
            raise UartPlanError(f"uart #{i}: data_bits must be 5 to 8")
        if int(b.get("stop_bits", 1)) not in (1, 2):
            raise UartPlanError(f"uart #{i}: stop_bits must be 1 or 2")
        if str(b.get("parity", "NONE")).upper() not in ("NONE", "EVEN", "ODD"):
            raise UartPlanError(f"uart #{i}: parity must be NONE, EVEN or ODD")
        for label, d in (("tx_pin", tx), ("rx_pin", rx)):
            if d is not None and d in pins and _flash_line(pins, d):
                raise UartPlanError(
                    f"uart #{i}: {label} DIO{d} is a line of the board's SPI flash ({_flash_line(pins, d)}); "
                    f"a UART on it would fight the flash. Pins that work: TXD {_valid_pins(pins, 'TXD')}. RXD {_valid_pins(pins, 'RXD')}"
                )
        n = uart_for_pins(pins, tx, rx)
        if logger_on and n == LOGGER_UART:
            only = " This chip has only UART0." if _uart_count(pins) == 1 else ""
            raise UartPlanError(
                f"uart #{i}: UART{n} is the board's backchannel and the logger: block already uses it. "
                f"Use pins of another UART peripheral or remove logger:.{only}"
            )
        if n in used_uarts:
            raise UartPlanError(f"uart #{i} and uart #{used_uarts[n]} both land on UART{n}; each UART peripheral serves one bus")
        used_uarts[n] = i
        for d in (tx, rx):
            if d is not None:
                if d in used_pins:
                    raise UartPlanError(f"DIO{d} is used by uart #{used_pins[d]} and uart #{i}")
                used_pins[d] = i
        direction = "Send and Receive" if tx is not None and rx is not None else ("Send Only" if tx is not None else "Receive Only")
        out.append(dict(b, uart=n, rx_ring=ring if rx is not None else MIN_RING_BYTES, tx_ring=TX_RING_BYTES, direction=direction, index=i))
    return out


def collect(config: dict, pins: dict, logger_on: bool) -> list[dict]:
    """Read the validated ESPHome config (pins are dicts with `number`)."""
    buses = []
    for u in config.get("uart", []) or []:
        def num(key):
            v = u.get(key)
            if v is None:
                return None
            return int(v["number"] if isinstance(v, dict) else v)

        buses.append(dict(
            tx=num("tx_pin"), rx=num("rx_pin"), baud=int(u["baud_rate"]),
            rx_buffer_size=int(u.get("rx_buffer_size", 256)),
            data_bits=int(u.get("data_bits", 8)), stop_bits=int(u.get("stop_bits", 1)), parity=str(u.get("parity", "NONE")),
        ))
    return plan(buses, pins, logger_on) if buses else []


def syscfg(plan_: list[dict], pin_name) -> list[str]:
    """SysConfig lines for the buses. `pin_name(dio)` gives SysConfig's name for a DIO (periph._pin)."""
    t = []
    for b in plan_:
        v, i = f"frlUartBus{b['index']}", b["index"]
        t += [
            f"const {v} = FRL_UART2.addInstance();",
            f'{v}.$name = "CONFIG_FRL_UART2_BUS_{i}";',
            f"{v}.enableNonblocking = true;  // the ESPHome component polls: UART2_Mode_NONBLOCKING reads and writes",
            f'{v}.dataDirection = "{b["direction"]}";',
            f"{v}.rxRingBufferSize = {b['rx_ring']};",
            f"{v}.txRingBufferSize = {b['tx_ring']};",
        ]
        if b["tx"] is not None:
            t.append(f'{v}.uart.txPin.$assign = "{pin_name(b["tx"])}";')
        if b["rx"] is not None:
            t.append(f'{v}.uart.rxPin.$assign = "{pin_name(b["rx"])}";')
    return t


def header(plan_: list[dict]) -> list[str]:
    h = [f"#define FRL_UART_BUS_COUNT {len(plan_)}"]
    rows = ", ".join(f"{{ {-1 if b['tx'] is None else b['tx']}, {-1 if b['rx'] is None else b['rx']}, CONFIG_FRL_UART2_BUS_{b['index']} }}" for b in plan_)
    h.append("#define FRL_UART_BUSES { " + rows + " }" if plan_ else "#define FRL_UART_BUSES { }")
    return h


# ---------------------------------------------------------------------------------------------------------------------
# The import hook
# ---------------------------------------------------------------------------------------------------------------------

# The one file this patch was written for: ESPHome 2026.9.1's esphome/components/uart/__init__.py.
EXPECTED_ESPHOME_VERSION = "2026.9.1"
EXPECTED_UART_SHA256 = "0ae7b6d9277aa5b1829f90b0da42682f09b9a8e2056a116fc00b02b45005c621"

_ANCHOR_RAISE = "    raise NotImplementedError\n\n\nUARTParityOptions = "

_TI_BRANCH = (
    "    if _ti_uart_target():  " + MARK + "\n"
    "        return cv.declare_id(TiUartComponent)(value)\n"
    "    raise NotImplementedError\n\n\nUARTParityOptions = "
)

_TAIL = f'''

{MARK} (components/cc27xx/uart_ti.py): the TI F3 backend. Everything above is ESPHome's file as shipped.
TiUartComponent = uart_ns.class_("TiUartComponent", UARTComponent, cg.Component)


def _ti_uart_target():
    from esphome.const import KEY_CORE, KEY_TARGET_PLATFORM

    return CORE.data.get(KEY_CORE, {{}}).get(KEY_TARGET_PLATFORM) in ("cc27xx", "cc23xx")


_upstream_to_code = to_code


async def to_code(config):
    # the include goes first: the variable declaration that the upstream to_code adds names the class
    if _ti_uart_target() and not CORE.data.get("ti_uart_include"):
        CORE.data["ti_uart_include"] = True
        cg.add_global(cg.RawStatement('#include "esphome/components/uart/uart_component_ti.h"'))
    await _upstream_to_code(config)


def _ti_final_validate(config):
    if _ti_uart_target():
        from esphome.components.cc27xx import uart_ti

        uart_ti.final_validate(config, fv.full_config.get())
    return config


FINAL_VALIDATE_SCHEMA = _ti_final_validate
'''


class PatchError(RuntimeError):
    pass


def _esphome_version() -> str:
    try:
        from esphome.const import __version__

        return str(__version__)
    except Exception:  # not importable: say so rather than guess
        return "unknown"


def patch_uart_source(text: str, expected_sha256: str = EXPECTED_UART_SHA256, found_version: str | None = None) -> str:
    """ESPHome's uart/__init__.py with the TI branch added. Refuses (PatchError) unless `text` is byte for byte the file this was
    written against (sha256 of its UTF-8 bytes equals `expected_sha256`, the 2026.9.1 file by default), so any other ESPHome,
    or a file that was already changed, fails with a message instead of building without a UART."""
    digest = hashlib.sha256(text.encode("utf-8")).hexdigest()
    if digest != expected_sha256:
        found = found_version if found_version is not None else _esphome_version()
        raise PatchError(
            "esphome/components/uart/__init__.py is not the file components/cc27xx/uart_ti.py was written for. "
            f"Found ESPHome {found} (file sha256 {digest}); expected ESPHome {EXPECTED_ESPHOME_VERSION} (sha256 {expected_sha256}). "
            f"Install ESPHome {EXPECTED_ESPHOME_VERSION}, or check the new file against the patch in uart_ti.py and update "
            "EXPECTED_ESPHOME_VERSION and EXPECTED_UART_SHA256 there."
        )
    if text.count(_ANCHOR_RAISE) != 1:
        raise PatchError(
            "esphome/components/uart/__init__.py has the expected hash but the NotImplementedError branch of "
            "_uart_declare_type was not found exactly once: the patch text in uart_ti.py is out of step with it"
        )
    if "\nasync def to_code(config):" not in text:
        raise PatchError("uart/__init__.py has no module-level `async def to_code(config)` to wrap")
    if "FINAL_VALIDATE_SCHEMA" in text:
        raise PatchError("uart/__init__.py already defines FINAL_VALIDATE_SCHEMA; this patch would replace it")
    return text.replace(_ANCHOR_RAISE, _TI_BRANCH, 1) + _TAIL


class _PatchedLoader(importlib.machinery.SourceFileLoader):
    def get_code(self, fullname):  # bypasses the .pyc cache, which holds the unpatched module
        path = self.get_filename(fullname)
        text = self.get_data(path).decode("utf-8")
        return compile(patch_uart_source(text), path, "exec", dont_inherit=True)


class _UartFinder(importlib.abc.MetaPathFinder):
    def find_spec(self, fullname, path=None, target=None):
        if fullname != UART_MODULE:
            return None
        spec = importlib.machinery.PathFinder.find_spec(fullname, path)
        if spec is None or not spec.origin or not spec.origin.endswith("__init__.py"):
            return None
        spec.loader = _PatchedLoader(fullname, spec.origin)
        return spec


def install_hook() -> None:
    """Idempotent. Must run before ESPHome first imports esphome.components.uart; the platform modules call it on import."""
    if any(isinstance(f, _UartFinder) for f in sys.meta_path):
        return
    mod = sys.modules.get(UART_MODULE)
    if mod is not None and not hasattr(mod, "TiUartComponent"):
        raise PatchError(
            "esphome.components.uart was imported before the TI platform loaded, so it has no TI backend; "
            "list cc27xx (or cc23xx) first in external_components, and run esphome from a fresh process"
        )
    sys.meta_path.insert(0, _UartFinder())


def final_validate(config: dict, full_config) -> None:
    """Run when ESPHome final-validates the uart block on a TI target: pins, peripheral choice, conflicts with the logger.
    Raises cv.Invalid so the message appears with the YAML line."""
    import esphome.config_validation as cv
    from esphome.core import CORE
    from . import periph

    board = CORE.data.get("ti_f3_board")
    if board is None:
        return
    try:
        pins = periph.board_pins(board)
        buses = collect({"uart": full_config.get("uart", [])}, pins, "logger" in full_config)
    except UartPlanError as err:
        raise cv.Invalid(str(err)) from err
    _LOGGER.debug("uart plan: %s", buses)
