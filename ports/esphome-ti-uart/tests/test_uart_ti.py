# SPDX-License-Identifier: MIT
"""Host tests for components/cc27xx/uart_ti.py: pin and peripheral choice on both boards, refusals, the SysConfig and
header text, and the patch of ESPHome's uart/__init__.py (run against the real file when ESPHome is importable).
Run: ESPHOME_PY=<venv python> tests/run_tests.sh   (or python3 -m unittest tests/test_uart_ti.py from this folder)."""
import hashlib
import importlib.util
import json
import os
import subprocess
import sys
import textwrap
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
MOD_PATH = HERE.parent / "components" / "cc27xx" / "uart_ti.py"
PINDATA = HERE.parent.parent / "esphome-ti" / "components" / "cc27xx" / "pindata.json"

spec = importlib.util.spec_from_file_location("uart_ti_under_test", MOD_PATH)
uart_ti = importlib.util.module_from_spec(spec)
spec.loader.exec_module(uart_ti)

DATA = json.loads(PINDATA.read_text())


def pins(board):
    return {int(k): v for k, v in DATA[board]["pins"].items()}


P27 = pins("LP_EM_CC2755P10")
P23 = pins("LP_EM_CC2340R5")


def bus(tx=None, rx=None, baud=115200, **kw):
    return dict(tx=tx, rx=rx, baud=baud, **kw)


class PinChoice(unittest.TestCase):
    def test_cc2755_uart1_pairs(self):
        self.assertEqual(uart_ti.uart_for_pins(P27, 21, 22), 1)
        self.assertEqual(uart_ti.uart_for_pins(P27, 3, 4), 1)
        self.assertEqual(uart_ti.uart_for_pins(P27, 21, 4), 1)  # TX and RX from different pairs, same peripheral

    def test_cc2755_uart0(self):
        self.assertEqual(uart_ti.uart_for_pins(P27, 1, 2), 0)  # the backchannel pair
        self.assertEqual(uart_ti.uart_for_pins(P27, 19, 20), 0)

    def test_one_pin_only(self):
        self.assertEqual(uart_ti.uart_for_pins(P27, 21, None), 1)
        self.assertEqual(uart_ti.uart_for_pins(P27, None, 22), 1)

    def test_mixed_peripherals_refused(self):
        with self.assertRaises(uart_ti.UartPlanError) as c:
            uart_ti.uart_for_pins(P27, 21, 2)
        self.assertIn("different UART peripherals", str(c.exception))

    def test_non_uart_pin_refused_and_valid_pins_listed(self):
        with self.assertRaises(uart_ti.UartPlanError) as c:
            uart_ti.uart_for_pins(P27, 11, 22)
        self.assertIn("UART1: DIO21", str(c.exception))
        self.assertNotIn("DIO3,", str(c.exception))  # the SPI flash lines are not offered

    def test_missing_dio(self):
        with self.assertRaises(uart_ti.UartPlanError):
            uart_ti.uart_for_pins(P27, 99, 22)

    def test_cc2340_has_one_uart(self):
        self.assertEqual(uart_ti.uart_for_pins(P23, 20, 22), 0)
        self.assertEqual(uart_ti.uart_for_pins(P23, 13, 12), 0)
        self.assertEqual(uart_ti._uart_count(P23), 1)
        self.assertEqual(uart_ti._uart_count(P27), 2)


class Plan(unittest.TestCase):
    def test_basic(self):
        p = uart_ti.plan([bus(21, 22, rx_buffer_size=512)], P27, logger_on=True)
        self.assertEqual(len(p), 1)
        self.assertEqual((p[0]["uart"], p[0]["rx_ring"], p[0]["tx_ring"], p[0]["direction"]), (1, 512, 128, "Send and Receive"))

    def test_directions(self):
        self.assertEqual(uart_ti.plan([bus(21, None)], P27, True)[0]["direction"], "Send Only")
        self.assertEqual(uart_ti.plan([bus(None, 22)], P27, True)[0]["direction"], "Receive Only")

    def test_logger_owns_uart0(self):
        with self.assertRaises(uart_ti.UartPlanError) as c:
            uart_ti.plan([bus(1, 2)], P27, logger_on=True)
        self.assertIn("logger", str(c.exception))
        uart_ti.plan([bus(1, 2)], P27, logger_on=False)  # fine when the logger is off

    def test_cc2340_with_logger_refused_without_ok(self):
        with self.assertRaises(uart_ti.UartPlanError) as c:
            uart_ti.plan([bus(20, 22)], P23, logger_on=True)
        self.assertIn("only UART0", str(c.exception))
        uart_ti.plan([bus(20, 22)], P23, logger_on=False)

    def test_two_buses_same_peripheral_refused(self):
        with self.assertRaises(uart_ti.UartPlanError):
            uart_ti.plan([bus(21, None), bus(None, 22)], P27, False)

    def test_two_buses_two_peripherals(self):
        p = uart_ti.plan([bus(21, 22), bus(1, 2)], P27, logger_on=False)
        self.assertEqual([b["uart"] for b in p], [1, 0])

    def test_pin_shared_refused(self):
        with self.assertRaises(uart_ti.UartPlanError):
            uart_ti.plan([bus(1, 2), bus(None, 2)], P27, False)

    def test_limits(self):
        for kw, text in [(dict(baud=3000000), "baud_rate"), (dict(baud=300), "baud_rate"), (dict(rx_buffer_size=8), "rx_buffer_size"),
                         (dict(rx_buffer_size=5000), "rx_buffer_size"), (dict(data_bits=9), "data_bits"), (dict(stop_bits=3), "stop_bits"),
                         (dict(parity="MARK"), "parity")]:
            with self.assertRaises(uart_ti.UartPlanError, msg=str(kw)) as c:
                uart_ti.plan([bus(21, 22, **kw)], P27, True)
            self.assertIn(text, str(c.exception))

    def test_edges_accepted(self):
        uart_ti.plan([bus(21, 22, baud=921600, rx_buffer_size=4096, data_bits=5, stop_bits=2, parity="ODD")], P27, True)
        uart_ti.plan([bus(21, 22, baud=1200, rx_buffer_size=16)], P27, True)

    def test_spi_flash_pins_refused(self):
        # DIO3 and DIO4 are UART1 pins in the pin table and also the SPI flash clock and data in (header pins 7 and 14)
        for kw in (dict(tx=3, rx=22), dict(tx=21, rx=4), dict(tx=3, rx=4), dict(tx=19, rx=2)):
            with self.assertRaises(uart_ti.UartPlanError, msg=str(kw)) as c:
                uart_ti.plan([bus(**kw)], P27, logger_on=False)
            self.assertIn("SPI flash", str(c.exception))
        with self.assertRaises(uart_ti.UartPlanError) as c:
            uart_ti.plan([bus(13, 12)], P23, logger_on=False)  # CC2340R5 flash data out and in
        self.assertIn("SPI flash", str(c.exception))
        uart_ti.plan([bus(21, 22)], P27, logger_on=False)  # the pins the examples use are not flash lines
        uart_ti.plan([bus(20, 22)], P23, logger_on=False)  # the CC2340R5 backchannel pins

    def test_no_pins(self):
        with self.assertRaises(uart_ti.UartPlanError):
            uart_ti.plan([bus()], P27, True)

    def test_collect_reads_esphome_pin_dicts(self):
        cfg = {"uart": [{"tx_pin": {"number": 21}, "rx_pin": {"number": 22}, "baud_rate": 115200, "rx_buffer_size": 256,
                         "data_bits": 8, "stop_bits": 1, "parity": "NONE"}]}
        p = uart_ti.collect(cfg, P27, True)
        self.assertEqual((p[0]["tx"], p[0]["rx"], p[0]["uart"]), (21, 22, 1))
        self.assertEqual(uart_ti.collect({}, P27, True), [])


class Text(unittest.TestCase):
    def test_syscfg(self):
        p = uart_ti.plan([bus(21, 22, rx_buffer_size=512)], P27, True)
        t = "\n".join(uart_ti.syscfg(p, lambda d: P27[d]["name"]))
        self.assertIn('frlUartBus0.$name = "CONFIG_FRL_UART2_BUS_0";', t)
        self.assertIn("rxRingBufferSize = 512;", t)
        self.assertIn("txRingBufferSize = 128;", t)
        self.assertIn('uart.txPin.$assign = "DIO21_A4";', t)
        self.assertIn('uart.rxPin.$assign = "DIO22_A3";', t)
        self.assertIn("enableNonblocking = true;", t)

    def test_syscfg_one_direction_assigns_one_pin(self):
        p = uart_ti.plan([bus(None, 22)], P27, True)
        t = "\n".join(uart_ti.syscfg(p, lambda d: P27[d]["name"]))
        self.assertIn("rxPin.$assign", t)
        self.assertNotIn("txPin.$assign", t)
        self.assertIn('"Receive Only"', t)

    def test_header(self):
        p = uart_ti.plan([bus(21, 22), bus(None, 20)], P27, False)
        h = "\n".join(uart_ti.header(p))
        self.assertIn("FRL_UART_BUS_COUNT 2", h)
        self.assertIn("{ 21, 22, CONFIG_FRL_UART2_BUS_0 }, { -1, 20, CONFIG_FRL_UART2_BUS_1 }", h)
        self.assertIn("FRL_UART_BUS_COUNT 0", "\n".join(uart_ti.header([])))


FAKE_UART = textwrap.dedent('''
    CORE = None
    class cv:  # stands in for esphome.config_validation
        @staticmethod
        def declare_id(c):
            return lambda v: ("declared", c, v)
    def _uart_declare_type(value):
        if False:
            return 1
        raise NotImplementedError


    UARTParityOptions = 1

    async def to_code(config):
        pass
''')


def esphome_uart_file():
    code = "import esphome.components.uart as u; print(u.__file__)"
    r = subprocess.run([sys.executable, "-I", "-c", code], capture_output=True, text=True, cwd="/")
    return Path(r.stdout.strip()) if r.returncode == 0 else None


UART_FILE = esphome_uart_file()
NEEDS_ESPHOME = unittest.skipUnless(UART_FILE is not None, "ESPHome is not importable here (set ESPHOME_PY)")


def sha(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


class SourcePatch(unittest.TestCase):
    def test_patches_a_minimal_file(self):
        out = uart_ti.patch_uart_source(FAKE_UART, expected_sha256=sha(FAKE_UART))
        self.assertIn("TiUartComponent", out)
        self.assertIn("FINAL_VALIDATE_SCHEMA = _ti_final_validate", out)
        compile(out, "x", "exec")

    def test_hash_is_checked_first(self):
        # the same minimal file is refused when the hash is the default (the real 2026.9.1 file's)
        with self.assertRaises(uart_ti.PatchError) as c:
            uart_ti.patch_uart_source(FAKE_UART, found_version="9.9.9")
        msg = str(c.exception)
        self.assertIn("9.9.9", msg)                      # the version found
        self.assertIn("2026.9.1", msg)                   # the version expected
        self.assertIn(uart_ti.EXPECTED_UART_SHA256, msg)
        self.assertIn("Install ESPHome 2026.9.1", msg)   # what to do

    def test_already_patched_file_is_refused(self):
        out = uart_ti.patch_uart_source(FAKE_UART, expected_sha256=sha(FAKE_UART))
        with self.assertRaises(uart_ti.PatchError):
            uart_ti.patch_uart_source(out)

    def test_file_without_the_anchor_is_refused(self):
        no_anchor = FAKE_UART.replace("raise NotImplementedError", "raise ValueError")
        with self.assertRaises(uart_ti.PatchError) as c:  # default hash: refused for the hash
            uart_ti.patch_uart_source(no_anchor)
        self.assertIn("is not the file", str(c.exception))
        with self.assertRaises(uart_ti.PatchError) as c:  # hash accepted, anchor missing: refused for the anchor
            uart_ti.patch_uart_source(no_anchor, expected_sha256=sha(no_anchor))
        self.assertIn("NotImplementedError branch", str(c.exception))

    def test_other_guards(self):
        for bad in (FAKE_UART.replace("async def to_code(config):", "def to_code(config):"), FAKE_UART + "\nFINAL_VALIDATE_SCHEMA = 1\n"):
            with self.assertRaises(uart_ti.PatchError):
                uart_ti.patch_uart_source(bad, expected_sha256=sha(bad))

    @NEEDS_ESPHOME
    def test_real_esphome_file_is_accepted(self):
        text = UART_FILE.read_text()
        self.assertEqual(sha(text), uart_ti.EXPECTED_UART_SHA256)  # this ESPHome is the one the patch was written for
        out = uart_ti.patch_uart_source(text)
        self.assertIn("TiUartComponent", out)
        compile(out, "uart", "exec")

    @NEEDS_ESPHOME
    def test_real_file_with_one_changed_byte_is_refused(self):
        text = UART_FILE.read_text()
        k = text.index("import ")  # a byte far from the anchor: the first letter of the first import
        changed = text[:k] + "I" + text[k + 1:]
        self.assertEqual(len(changed), len(text))
        self.assertTrue(changed.count(uart_ti._ANCHOR_RAISE) == 1)  # the anchor is still there
        with self.assertRaises(uart_ti.PatchError) as c:
            uart_ti.patch_uart_source(changed, found_version="2026.9.1")
        self.assertIn("is not the file", str(c.exception))
        self.assertIn(sha(changed), str(c.exception))

    @NEEDS_ESPHOME
    def test_real_file_without_the_anchor_is_refused(self):
        text = UART_FILE.read_text()
        no_anchor = text.replace(uart_ti._ANCHOR_RAISE, "    raise ValueError\n\n\nUARTParityOptions = ", 1)
        self.assertNotEqual(no_anchor, text)
        with self.assertRaises(uart_ti.PatchError):
            uart_ti.patch_uart_source(no_anchor)

    @NEEDS_ESPHOME
    def test_real_esphome_file_and_hook(self):
        code = textwrap.dedent(f"""
            import importlib.util, sys
            spec = importlib.util.spec_from_file_location("uart_ti_x", {str(MOD_PATH)!r})
            m = importlib.util.module_from_spec(spec); sys.modules["uart_ti_x"] = m; spec.loader.exec_module(m)
            m.install_hook(); m.install_hook()  # twice: still one finder
            assert sum(isinstance(f, m._UartFinder) for f in sys.meta_path) == 1
            import esphome.components.uart as u
            assert hasattr(u, "TiUartComponent"), "hook did not patch"
            assert str(u.TiUartComponent) == "uart::TiUartComponent", str(u.TiUartComponent)
            from esphome.core import CORE
            from esphome.const import KEY_CORE, KEY_TARGET_PLATFORM
            CORE.data[KEY_CORE] = {{KEY_TARGET_PLATFORM: "cc27xx"}}
            r = u._uart_declare_type("bus1")  # no NotImplementedError on a TI target
            CORE.data[KEY_CORE] = {{KEY_TARGET_PLATFORM: "nrf52"}}
            try:
                u._uart_declare_type("bus1"); raise SystemExit("nrf52 should still raise")
            except NotImplementedError:
                pass
            assert u.FINAL_VALIDATE_SCHEMA is not None
            print("real uart/__init__.py patched and hooked")
        """)
        r = subprocess.run([sys.executable, "-I", "-c", code], capture_output=True, text=True, cwd="/")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("patched and hooked", r.stdout)

    @NEEDS_ESPHOME
    def test_hook_refuses_a_changed_file_at_import(self):
        # a copy of the real package with one changed byte: importing it through the hook raises PatchError, naming both versions
        code = textwrap.dedent(f"""
            import importlib.util, sys, shutil, tempfile, pathlib
            real = pathlib.Path({str(UART_FILE)!r})
            tmp = pathlib.Path(tempfile.mkdtemp())
            pkg = tmp / "esphome_copy" / "uart"
            shutil.copytree(real.parent, pkg)
            f = pkg / "__init__.py"; t = f.read_text(); k = t.index("import "); f.write_text(t[:k] + "I" + t[k + 1:])
            spec = importlib.util.spec_from_file_location("uart_ti_x", {str(MOD_PATH)!r})
            m = importlib.util.module_from_spec(spec); sys.modules["uart_ti_x"] = m; spec.loader.exec_module(m)
            loader = m._PatchedLoader("esphome.components.uart", str(f))
            try:
                loader.get_code("esphome.components.uart"); raise SystemExit("not refused")
            except m.PatchError as e:
                print(str(e))
        """)
        r = subprocess.run([sys.executable, "-I", "-c", code], capture_output=True, text=True, cwd="/")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("Found ESPHome 2026.9.1", r.stdout)
        self.assertIn("expected ESPHome 2026.9.1", r.stdout)

    @NEEDS_ESPHOME
    def test_upstream_file_unchanged_outside_the_patch(self):
        text = UART_FILE.read_text()
        out = uart_ti.patch_uart_source(text)
        self.assertTrue(out.startswith(text.split("    raise NotImplementedError", 1)[0]))
        self.assertIn(text.split("    raise NotImplementedError", 1)[1].split("\n\n\nUARTParityOptions", 1)[1][:200], out)


if __name__ == "__main__":
    unittest.main()
