"""Redacted board EEPROM read through a temporary sysfs tree."""
import tempfile
from pathlib import Path
import unittest

import context


class BoardContext(unittest.TestCase):
    prefix = bytes.fromhex("aa5533ee01fc00102e00414d36324c2d45564d00000000000000453130313831303245312d31")

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name).resolve()
        self.dev = self.root / "sys/bus/i2c/devices/0-0051"
        self.dev.mkdir(parents=True)
        (self.dev / "name").write_text("24c512\n")
        (self.dev / "driver").symlink_to("at24")
        (self.dev / "of_node").symlink_to(
            self.root / "sys/firmware/devicetree/base/bus@f0000/i2c@20000000/eeprom@51")
        self.file = self.dev / "eeprom"

    def test_revision_fields(self):
        self.file.write_bytes(self.prefix + b"PRIVATE")
        self.assertEqual(context.snapshot(self.root)["board_eeprom"], {
            "name": "AM62L-EVM", "proc_number": "0181", "variant": "02",
            "version": "E1", "pcb_revision": "E1", "schematic_bom_revision": "-1",
            "prefix_hex": self.prefix.hex(), "assembly_label": None, "source": "at24 0-0051"})

    def test_missing_or_unrecognized(self):
        self.assertIsNone(context.snapshot(self.root)["board_eeprom"])
        for data in (self.prefix[:-1], b"X" + self.prefix[1:], self.prefix.replace(b"0181", b"0180"),
                     self.prefix.replace(b"AM62L", b"AM62X"), self.prefix[:-1] + b"\xff"):
            self.file.write_bytes(data)
            self.assertIsNone(context.board_info(self.root))
        self.file.write_bytes(self.prefix)
        (self.dev / "of_node").unlink()
        self.assertIsNone(context.board_info(self.root))


if __name__ == "__main__":
    unittest.main()
