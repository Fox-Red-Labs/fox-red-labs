"""Reject modifications to the actual First Spin files before any target access."""
import json
import os
from pathlib import Path
import subprocess
import unittest
import bind


class Bind(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.getenv("FIRST_SPIN"):
            raise unittest.SkipTest("set FIRST_SPIN to the reviewed checkout")
        cls.path = Path(os.environ["FIRST_SPIN"]) / "chain/stacks/tmds62levm-ina228"
        cls.args = [(cls.path / name).read_bytes() for name in ("stack.json", "out/binding.json", "bench/plan.json")]
        cls.args.append((Path(__file__).resolve().parents[3] / "portability/parts/ina228/contract.json").read_bytes())

    def test_revision_pairs(self):
        stack, export, plan, current = self.args
        # Use the original inputs. Deleting fields from the latest kit no
        # longer reconstructs historical contracts after decode vectors landed.
        versions = {bind.DECODE_CONTRACT: current}
        for digest, rev in [(bind.CONTRACT, "e3e1815b6"), (bind.OBSERVER_API, "dc87cb65d"),
                            (bind.MASKED_CONTRACT, "5e1a219cf")]:
            versions[digest] = subprocess.check_output(
                ["git", "show", rev + ":portability/parts/ina228/contract.json"],
                cwd=Path(__file__).resolve().parent)
        self.assertEqual({bind.sha(v) for v in versions.values()}, set(versions))
        # Only change citations in memory. The original planner has no mask,
        # so it can never generate the newly approved plan.
        cited, = [key for key in versions if plan.count(key.encode()) == 30]
        headers = []
        for target in versions:
            date = b"2026-12-23" if target == bind.DECODE_CONTRACT else b"2026-12-22"
            test_plan = plan.replace(cited.encode(), target.encode()).replace(
                json.loads(plan)["written"].encode(), date)
            for digest, contract in versions.items():
                if (bind.sha(test_plan), digest) in bind.REVIEWED_PAIRS:
                    headers.append(bind.header(stack, export, test_plan, contract))
                else:
                    with self.assertRaisesRegex(ValueError, "revision pair"):
                        bind.header(stack, export, test_plan, contract)
        self.assertGreaterEqual(len(headers), 2)
        self.assertEqual(len(set(headers)), 1)
        if bind.sha(plan) in (bind.MASKED_PLAN, bind.DECODE_PLAN):
            rows = json.loads(plan)["rows"]
            ids = [r for r in rows if r["id"].endswith("-DEVICE_ID")]
            self.assertEqual([(r["mask"], r["expected"]["value"]) for r in ids],
                             [("0xFFF0", 0x2280)] * 2)
            self.assertEqual(sum(bool(r.get("precondition")) for r in rows if "-CFG-" in r["id"]), 20)

    def test_projection(self):
        if bind.sha(self.args[2]) == bind.DECODE_PLAN:
            h = bind.compile_stack(self.path)
        else:
            with self.assertRaisesRegex(ValueError, "revision pair"):
                bind.compile_stack(self.path)
            rev = "5e1a219cf" if bind.sha(self.args[2]) == bind.MASKED_PLAN else "dc87cb65d"
            old = subprocess.check_output(["git", "show", rev + ":portability/parts/ina228/contract.json"],
                                          cwd=Path(__file__).resolve().parent)
            h = bind.header(*self.args[:2], self.args[2].replace(
                bind.CONTRACT.encode(), bind.OBSERVER_API.encode()), old)
        self.assertIn('BUS_NODE "/bus@f0000/i2c@20010000"', h)
        self.assertIn('CORE_ADDR 64\n#define CORE_MOHM 20\n#define AUX_ADDR 76\n#define AUX_MOHM 100\n', h)

    def test_sources_match_notebook(self):
        root = Path(__file__).resolve().parents[3]
        bind.check_sources(self.args[0], lambda path: (root / path).read_text())

    def test_source_drift_with_unchanged_binding(self):
        root = Path(__file__).resolve().parents[3]
        cases = [
            ("pwr.py", '("VDD_CORE",0x40,0.020)', '("VDD_CORE",0x40,0.100)', "0.02.*0.1"),
            ("pwr.py", '("DVDD3V3",0x4C,0.100)', '("DVDD3V3",0x4D,0.100)', "0x4c.*0x4d"),
            ("console.log", "bus 1 rev0.12", "bus 3 rev0.12", "console.log"),
            ("README.md", "No hwmon driver binds them", "Driver ownership changed", "README.md"),
        ]
        for suffix, before, after, error in cases:
            def read(path):
                data = (root / path).read_text()
                if path.endswith(suffix):
                    self.assertIn(before, data)
                    data = data.replace(before, after)
                    if suffix == "pwr.py":
                        data += "\n# old declaration " + before + "\n"
                return data

            with self.subTest(source=before), self.assertRaisesRegex(ValueError, error):
                bind.check_sources(self.args[0], read)

    def test_drift(self):
        for i in range(4):
            args = self.args[:]
            args[i] += b"x"
            with self.subTest(index=i), self.assertRaises(ValueError):
                bind.header(*args)

    def test_same_chip_on_wrong_rail(self):
        # Both device IDs read 0x2281. Keep the binding, row name, expected
        # value and every other byte fixed. The plan was pinned before capture.
        args = self.args[:]
        plan = json.loads(args[2])
        rows = {r["id"]: r for r in plan["rows"]}
        core = rows["PM_VDD_CORE-ID-DEVICE_ID"]
        other = rows["PM_DVDD3V3-ID-DEVICE_ID"]
        self.assertEqual(core["expected"]["value"], other["expected"]["value"])
        self.assertEqual(core["binding_sha256"], other["binding_sha256"])
        self.assertNotEqual(core["instance_id"], other["instance_id"])
        targets = json.loads(args[1])["buses"][0]["targets"]
        for target in targets:
            for row in plan["rows"]:
                if row["id"].startswith(target["ref"] + "-"):
                    self.assertEqual(row["instance_id"], target["instance_id"])
        offset = args[2].index(core["instance_id"].encode(), args[2].index(core["id"].encode()))
        args[2] = args[2][:offset] + args[2][offset:].replace(
            core["instance_id"].encode(), other["instance_id"].encode(), 1)
        core["instance_id"] = other["instance_id"]
        self.assertEqual(json.loads(args[2]), plan)
        with self.assertRaisesRegex(ValueError, "bench plan"):
            bind.header(*args)

    def test_duplicate(self):
        args = self.args[:]
        args[1] = b'{"board":"another",' + args[1][1:]
        with self.assertRaisesRegex(ValueError, "duplicate"):
            bind.header(*args)

    def test_self_consistent_changes(self):
        for field in ("shunt", "node", "swap"):
            args = self.args[:]
            doc = json.loads(args[1])
            doc.pop("binding_sha256")
            bus = doc["buses"][0]
            if field == "shunt":
                bus["targets"][0]["measurement"]["shunt_ohm"] = .01
            elif field == "node":
                bus["controllers"][0]["linux"]["node"] += "1"
            else:
                bus["targets"].reverse()
            doc["binding_sha256"] = bind.sha(json.dumps(doc, sort_keys=True, separators=(",", ":")).encode())
            args[1] = json.dumps(doc).encode()
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "reviewed"):
                bind.header(*args)


if __name__ == "__main__":
    unittest.main()
