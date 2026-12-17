#!/usr/bin/env python3
"""Grade runs of a Unity suite on the LAUNCHXL-F2800137 against EXPECTATION.txt and the Mac build's output.

  check_run.py --suite suite_check --variant patched --mac out/suite_check-mac/output.txt run1.txt run2.txt run3.txt [--known name,name] [--log grade.txt]

EXPECTATION.txt carries two kinds of machine-read lines:
  GRADE <suite> <variant> tests=N pass=P fail=F ignore=I   what Unity's summary must say (fail = Unity's failure count, which includes the test_FAIL_* tests that fail on purpose)
  SIZE <name>=<value>                                      what the "#SIZE" lines of the report must print on the chip
For every run it checks:
  * the run ended with Unity's summary line and "#FRL END";
  * the summary counts equal the GRADE line;
  * every test's result matches its name: test_PASS_* PASS, test_FAIL_* FAIL (failed as expected), test_IGN_* IGNORE;
  * every test's result equals the Mac build's result;
  * the "#SIZE" lines equal the SIZE lines;
  * all runs print the same Unity lines.
--known lists tests that are expected to differ from their name and from the Mac (findings of stock Unity); each must really differ, or the check fails.
Lines of one test that differ in text only (a 16-bit bit mask is 16 characters wide) are listed, not failed.
Exit 0 when every check held."""
import argparse, re, sys
ap = argparse.ArgumentParser()
ap.add_argument("--suite", required=True); ap.add_argument("--variant", required=True)
ap.add_argument("--mac", required=True); ap.add_argument("--expect", default=None)
ap.add_argument("--known", default=""); ap.add_argument("--log")
ap.add_argument("runs", nargs="+")
a = ap.parse_args()
import os
here = os.path.dirname(os.path.abspath(__file__))
expect_file = a.expect or os.path.join(here, "..", "EXPECTATION.txt")
RESULT = re.compile(r"^(?:.*/)?([^:/]+):(\d+):(\w+):(PASS|FAIL|IGNORE)\b(.*)$")
SUMMARY = re.compile(r"^(\d+) Tests (\d+) Failures (\d+) Ignored")
known = {k for k in a.known.split(",") if k}

grade = None; sizes = {}
for l in open(expect_file):
    m = re.match(r"GRADE (\S+) (\S+) tests=(\d+) pass=(\d+) fail=(\d+) ignore=(\d+)", l)
    if m and m.group(1) == a.suite and m.group(2) == a.variant: grade = tuple(int(x) for x in m.groups()[2:])
    m = re.match(r"SIZE (\w+)=(\S+)", l)
    if m: sizes[m.group(1)] = m.group(2)
if grade is None: sys.exit("no GRADE line for %s %s in %s" % (a.suite, a.variant, expect_file))

def parse(path):
    lines = [l.rstrip("\r") for l in open(path, errors="replace").read().split("\n")]
    res = {}; order = []; summ = None; szs = {}; end = False
    for l in lines:
        m = RESULT.match(l)
        if m:
            name = m.group(3)
            if name not in res: order.append(name)
            res[name] = (m.group(4), l)        # the last line of a test is its verdict
        s = SUMMARY.match(l)
        if s: summ = tuple(int(x) for x in s.groups())
        m = re.match(r"#SIZE (\w+)=(\S+)", l)
        if m: szs[m.group(1)] = m.group(2)
        if l.startswith("#FRL END"): end = True
    return dict(res=res, order=order, summ=summ, sizes=szs, end=end, lines=[l for l in lines if l.strip() and not l.startswith("#")])

mac = parse(a.mac)
out = []; ok_all = True; nchecks = 0; nheld = 0
def check(what, ok, detail=""):
    global ok_all, nchecks, nheld
    nchecks += 1; nheld += bool(ok); ok_all &= bool(ok)
    if not ok: out.append("FAIL  %s %s" % (what, detail))
runs = [parse(r) for r in a.runs]
for i, r in enumerate(runs, 1):
    tag = "run%d" % i
    check("%s: Unity summary line printed" % tag, r["summ"] is not None)
    check("%s: '#FRL END' printed" % tag, r["end"])
    if r["summ"]:
        t, f, ig = r["summ"]
        got = (t, t - f - ig, f, ig)
        check("%s: counts tests=%d pass=%d fail=%d ignore=%d" % ((tag,) + grade), got == grade, "got tests=%d pass=%d fail=%d ignore=%d" % got)
    check("%s: same set of tests as the Mac" % tag, set(r["res"]) == set(mac["res"]), "board-only %s mac-only %s" % (sorted(set(r["res"]) - set(mac["res"])), sorted(set(mac["res"]) - set(r["res"]))))
    for name in r["order"]:
        got = r["res"][name][0]; pre = name.split("_")[1] if name.startswith("test_") else ""
        want = {"PASS": "PASS", "FAIL": "FAIL", "IGN": "IGNORE"}.get(pre)
        if name in known:
            check("%s: %s differs from its name as expected" % (tag, name), got != want, "it gave %s" % got)
            check("%s: %s differs from the Mac as expected" % (tag, name), name not in mac["res"] or got != mac["res"][name][0], "it gave %s" % got)
        else:
            check("%s: %s %s as named" % (tag, name, got), got == want, "wanted %s" % want)
            if name in mac["res"]: check("%s: %s equals the Mac's result" % (tag, name), got == mac["res"][name][0], "mac %s" % mac["res"][name][0])
    for k, v in sizes.items():
        check("%s: #SIZE %s=%s" % (tag, k, v), r["sizes"].get(k) == v, "got %s" % r["sizes"].get(k))
    check("%s: Unity lines equal run 1's" % tag, r["lines"] == runs[0]["lines"])
# text-only differences between chip and Mac, run 1
txt = []
for name in runs[0]["order"]:
    if name in mac["res"] and name not in known and runs[0]["res"][name][0] == mac["res"][name][0]:
        b = RESULT.match(runs[0]["res"][name][1]); m = RESULT.match(mac["res"][name][1])
        if b.group(5) != m.group(5): txt.append("  %s\n    chip: %s\n    mac:  %s" % (name, b.group(5).strip(), m.group(5).strip()))
r0 = runs[0]
verdict = "ALL CHECKS HELD" if ok_all else "CHECKS FAILED"
head = ["suite %s, variant %s, %d run(s): %d of %d checks held. %s" % (a.suite, a.variant, len(runs), nheld, nchecks, verdict),
        "tests %d, passed %d, failed (all test_FAIL_* when no test is known to differ) %d, ignored %d; Mac summary %s" % (r0["summ"][0], r0["summ"][0] - r0["summ"][1] - r0["summ"][2], r0["summ"][1], r0["summ"][2], mac["summ"])]
if known: head.append("known to differ (stock Unity findings): %s" % ", ".join(sorted(known)))
body = out + (["results equal, message text differs (%d tests):" % len(txt)] + txt if txt else [])
text = "\n".join(head + body) + "\n"
print(text)
if a.log: open(a.log, "w").write(text)
sys.exit(0 if ok_all else 1)
