"""Cross-product tests on disposable copies only. FIRST_SPIN must be a trusted checkout."""
from datetime import date, timedelta
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

CORE = "PM_VDD_CORE-ID-DEVICE_ID"
OTHER = "PM_DVDD3V3-ID-DEVICE_ID"
RESET = "PM_VDD_CORE-CFG-CONFIG"


class Recorder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.environ.get("FIRST_SPIN"):
            raise unittest.SkipTest("set FIRST_SPIN to a compose checkout")
        fs = Path(os.environ["FIRST_SPIN"]).resolve()
        cls.stack = fs / "chain/stacks/tmds62levm-ina228"
        if not (fs / "chain/tools/bench_record.py").is_file():
            raise unittest.SkipTest("recorder unavailable")
        sys.path.insert(0, str(fs / "chain/tools"))
        cls.addClassCleanup(sys.path.pop, 0)
        import bench_core, bench_record
        if Path(bench_core.__file__).resolve().parent != fs / "chain/tools":
            raise RuntimeError("wrong First Spin checkout")
        if not hasattr(bench_core, "row_instance_problem"):
            raise unittest.SkipTest("recorder predates compose")
        cls.core, cls.writer = bench_core, bench_record

    def trial(self, rid=CORE, value="0x2281", *, edit=None, refreeze=False, options=None,
              omit=(), origin="simulated", reject=False):
        with tempfile.TemporaryDirectory() as root:
            stack = Path(root) / self.stack.name
            for name in ("stack.json", "out/binding.json", "bench/plan.json"):
                (stack/name).parent.mkdir(exist_ok=True, parents=True)
                shutil.copyfile(self.stack/name, stack/name)
            pp = stack / "bench/plan.json"
            plan = json.loads(pp.read_bytes())
            rows = {r["id"]: r for r in plan["rows"]}
            digest = self.core.plan_digest(plan)
            if edit:
                edit(rows)
                pp.write_text(json.dumps(plan))
                if refreeze:
                    digest = self.core.plan_digest(plan)
            opt = {"instrument": "simulation only", "fixture": "TEST-FIXTURE", "date": plan["written"],
                   "address": "0x40", "board-sha": plan["binding_sha256"], "plan-digest": digest}
            opt.update(options or {})
            for key in omit:
                del opt[key]
            rc, message = self.writer.record(str(stack), rid, value, "count", opt, origin=origin)
            out = stack / "bench/measured.json"
            if reject:
                self.assertNotEqual(rc, 0, message)
                self.assertFalse(out.exists())
                return
            self.assertEqual(rc, 0, message)
            entry, = json.loads(out.read_bytes())["readings"]
            self.assertEqual(entry["origin"], origin)
            self.assertEqual(entry["fixture"], "TEST-FIXTURE")
            self.assertNotIn("serial", entry)
            return entry

    def cli_trial(self, name, row, value, address, *, change=None):
        tools = self.stack.parents[1] / "tools"
        with tempfile.TemporaryDirectory() as root:
            stack = Path(root) / name
            for file in ("stack.json", "out/binding.json", "bench/plan.json"):
                (stack/file).parent.mkdir(exist_ok=True, parents=True)
                shutil.copyfile(self.stack.parent/name/file, stack/file)
            plan = stack / "bench/plan.json"
            doc = json.loads(plan.read_bytes())

            def freeze():
                return subprocess.check_output(
                    [sys.executable, tools/"stack_bench_plan.py", stack, "--digest"], text=True).strip()

            digest = freeze()
            if change == "file_hash":
                digest = hashlib.sha256(plan.read_bytes()).hexdigest()
            elif change == "edited":
                next(r for r in doc["rows"] if r["id"] == row)["what"] = "changed after freeze"
                plan.write_text(json.dumps(doc))
                self.assertNotEqual(freeze(), digest)
            elif change == "format":
                plan.write_text(json.dumps(doc, sort_keys=True, indent=4))
                self.assertEqual(freeze(), digest)

            proc = subprocess.run(
                [sys.executable, tools/"bench_record.py", stack, row, value, "count",
                 "--instrument", "simulation only", "--fixture", "TEST-FIXTURE",
                 "--address", address, "--date", doc["written"], "--plan-digest", digest],
                capture_output=True, text=True)
            history = stack / "bench/measured.json"
            if change in ("file_hash", "edited"):
                self.assertEqual(proc.returncode, 2, proc.stdout + proc.stderr)
                self.assertIn("digest", proc.stdout.lower())
                self.assertFalse(history.exists())
                return
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            entry, = json.loads(history.read_bytes())["readings"]
            self.assertTrue(entry["plan_frozen"])
            self.assertEqual(entry["plan_sha256"], digest)
            self.assertEqual(entry["value"], int(value, 0))
            return entry, proc.stdout

    def test_cli_opt_reset_without_evidence(self):
        for value, agrees in (("0x0000", False), ("0xC810", True)):
            with self.subTest(value=value):
                entry, line = self.cli_trial("mspm0g5187-bassens", "U2-CFG-CONFIG", value, "0x44")
                self.assertIs(entry["value_agrees"], agrees)
                self.assertIs(entry["precondition_met"], False)
                self.assertIn("not counted as a pass", line)
                if not agrees:
                    self.assertIn("not a failure", line)

    def test_cli_plan_digest_survives_reformatting(self):
        entry, _ = self.cli_trial(self.stack.name, CORE, "0x2282", "0x40", change="format")
        self.assertTrue(entry["value_agrees"])
        self.assertEqual(entry["revision_bits"], "0x0002")

    def test_cli_wrong_digest_preserves_empty_history(self):
        for change in ("file_hash", "edited"):
            with self.subTest(change=change):
                self.cli_trial(self.stack.name, CORE, "0x2282", "0x40", change=change)

    def test_planner_uses_structured_identity(self):
        import stack_bench_plan
        source = Path(__file__).resolve().parents[3] / "portability/parts/ina228/contract.json"
        contract = json.loads(source.read_bytes())
        device, = [r for r in contract["registers"] if r["name"] == "DEVICE_ID"]
        device.pop("note")
        with tempfile.TemporaryDirectory() as folder:
            p = Path(folder) / "contract.json"
            p.write_text(json.dumps(contract))
            plan, _ = stack_bench_plan.build(str(self.stack), str(p))
        identities = [r for r in plan["rows"] if r["id"].endswith("-DEVICE_ID")]
        self.assertEqual([(r["mask"], r["expected"]["value"]) for r in identities],
                         [("0xFFF0", 0x2280)] * 2)

    def test_refusals(self):
        for key in ("address", "fixture", "plan-digest"):
            with self.subTest(key=key):
                self.trial(omit=(key,), reject=True)
        written = json.loads((self.stack/"bench/plan.json").read_bytes())["written"]
        yesterday = str(date.fromisoformat(written) - timedelta(days=1))
        for opt in ({"address": "0x4c"}, {"board-sha": "0"*64}, {"date": yesterday}):
            self.trial(options=opt, reject=True)
        self.trial(origin="instrument", omit=("plan-digest",), reject=True)

    def test_independent_guards(self):
        # Isolate the digest check with a non-identity edit. Then freeze a
        # wrong plan up front to isolate the independent binding check.
        self.trial(edit=lambda rows: rows[CORE].update(what="changed"), reject=True)
        for field in ("instance_id", "addr7", "probe", "binding_sha256"):
            with self.subTest(field=field):
                self.trial(edit=lambda rows: rows[CORE].update({
                    field: "0"*64 if field == "binding_sha256" else rows[OTHER][field]}),
                    refreeze=True, reject=True)

    def test_identity(self):
        for raw, agrees in ((0x2280, True), (0x2281, True), (0x2282, True), (0x228F, True), (0x2291, False)):
            entry = self.trial(value=hex(raw))
            self.assertTrue(entry["plan_frozen"])
            self.assertEqual(entry["value"], raw)
            self.assertEqual(entry["revision_bits"], f"0x{raw & 15:04X}")
            self.assertIs(entry["value_agrees"], agrees)

    def test_conditional_reset(self):
        for value, agrees in (("0", True), ("0x10", False)):
            entry = self.trial(RESET, value)
            self.assertIs(entry["value_agrees"], agrees)
            self.assertFalse(entry["precondition_met"])

    def test_manual_and_unscored(self):
        entry = self.trial(origin="manual", omit=("plan-digest",))
        self.assertFalse(entry["plan_frozen"])
        self.trial("PM_VDD_CORE-REPEAT", "1", reject=True)
        entry = self.trial("PM_VDD_CORE-REPEAT", "1", options={"unscored": True})
        self.assertIs(entry["scored"], False)
