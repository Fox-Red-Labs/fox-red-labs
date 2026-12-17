"""LAUNCHXL-F2800137: `frl backup` failed once with FRL-E006 "Module Closed" from the debug server, and the probe choice
with several probes on USB. A read-only CCStudio call gets one more try on "Module Closed"; a write never does.
Probe choice: one probe is taken, a named one is taken, several without a name use the bench's configured probe for the
board when it is on USB, and otherwise stop with FRL-E002 naming the probe the board's last backup used."""
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "frl"))
import core    # noqa: E402
import dss     # noqa: E402
import probes  # noqa: E402

BOARD = {"target": {"ccxml": "c28x_xds110.ccxml"}}
CLOSED = "fatal: Module Closed"


class DssRetry(unittest.TestCase):
    def run_dss(self, op, answers):
        seq = list(answers)
        calls = []

        def once(board, serial, args, timeout):
            calls.append(args)
            return seq.pop(0)
        with mock.patch.object(dss, "_run_once", once), mock.patch.object(dss.time, "sleep"):
            return dss.run(BOARD, "S", [op, "x"]), len(calls)

    def test_a_read_only_call_is_repeated_once_after_module_closed(self):
        (code, out), n = self.run_dss("backup", [(1, CLOSED), (0, "OK saved")])
        self.assertEqual((code, n), (0, 2))

    def test_the_retry_is_bounded_to_one(self):
        (code, out), n = self.run_dss("identity", [(1, CLOSED), (1, CLOSED), (0, "ID 1 2")])
        self.assertEqual((code, n), (1, 2))

    def test_a_write_is_never_repeated(self):
        for op in ("program", "restore"):
            (code, out), n = self.run_dss(op, [(1, CLOSED)])
            self.assertEqual((code, n), (1, 1))

    def test_another_error_is_not_repeated(self):
        (code, out), n = self.run_dss("backup", [(1, "fatal: no answer")])
        self.assertEqual(n, 1)

    def test_a_failure_after_the_retry_is_still_e006(self):
        with mock.patch.object(dss, "_run_once", lambda *a: (1, CLOSED)), mock.patch.object(dss.time, "sleep"), \
             self.assertRaises(core.Stop) as c:
            dss.backup_region(BOARD, "S", 0x80000, 16, "o.bin")
        self.assertEqual(c.exception.result["code"], "FRL-E006")


class ProbeChoice(unittest.TestCase):
    def pick(self, requested, serials, lab=None, last=None):
        pl = [{"serial": s, "name": "XDS110"} for s in serials]
        with mock.patch.object(probes, "lab_probe", lambda b: lab), mock.patch.object(probes, "last_backup_probe", lambda b: last):
            return probes.select(requested, pl, board="f2800137")

    def test_the_only_probe_is_taken(self):
        self.assertEqual(self.pick(None, ["CL1"]), "CL1")

    def test_a_named_probe_is_taken(self):
        self.assertEqual(self.pick("CL2", ["CL1", "CL2"]), "CL2")

    def test_several_probes_use_the_configured_one_when_present(self):
        self.assertEqual(self.pick(None, ["AA", "CL1", "BB"], lab="CL1"), "CL1")

    def test_several_probes_and_no_configured_one_stop_and_name_the_last_backup_probe(self):
        with self.assertRaises(core.Stop) as c:
            self.pick(None, ["AA", "CL1"], lab=None, last="CL1")
        r = c.exception.result
        self.assertEqual(r["code"], "FRL-E002")
        self.assertIn("last backup of f2800137 used probe CL1", r["next"])

    def test_a_configured_probe_that_is_not_on_usb_is_not_used(self):
        with self.assertRaises(core.Stop) as c:
            self.pick(None, ["AA", "BB"], lab="CL9")
        self.assertEqual(c.exception.result["code"], "FRL-E002")

    def test_the_last_backup_probe_comes_from_the_folder_name(self):
        import tempfile
        with tempfile.TemporaryDirectory() as t:
            for n in ("f2800137-CL1-20261201-101010", "f2800137-CL2-20261213-101010", "other-ZZ-20261214-101010"):
                (Path(t) / "backups" / n).mkdir(parents=True)
                (Path(t) / "backups" / n / "backup.json").write_text("{}")
            with mock.patch("core.data_dir", lambda: Path(t)):
                self.assertEqual(probes.last_backup_probe("f2800137"), "CL2")


if __name__ == "__main__":
    unittest.main()
