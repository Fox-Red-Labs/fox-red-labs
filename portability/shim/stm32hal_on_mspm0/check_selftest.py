#!/usr/bin/env python3
"""Reads self-test console logs and checks each boot against the count line the program prints.
Every self-test boot ends with "COUNT boot=<k> of <n> pass=<p> fail=<f> skip=<s>" (the rows that boot printed, counted as below). The checker
  - splits the log at each complete "BOOT stm32-hal..." line (a BOOT line cut by a reset is a partial boot and is reported, not counted),
  - for every boot that reaches its COUNT line, counts the lines holding " PASS ", " FAIL " and " SKIP " and compares them with the COUNT line,
  - requires each of the n boots of the program to appear exactly once: a second boot with the same number, or a missing one, is an error.
The self-tests reset on purpose (the watchdog row, STANDBY, a software reset), so n is 2 or 3 for those and 1 for the rest.
Boots with no COUNT line are the previous program's tail or the flash tool's own resets: they are listed as partial boots and never counted.
A log with no COUNT line at all is an older log: its first complete run is counted the old way (BOOT line to "T11 iwdg.reset").
A log with no COUNT line and no complete old-style run (an empty log, a log of a silent board) fails, and so does one with a FAIL row;
a log of another layout that holds PASS rows and no FAIL row is reported as not verified by a count and passes. --require-count (kick.sh) makes a missing COUNT line a failure.
  check_selftest.py [--require-count] <log> [<log>...]      exit status 1 when a COUNT check fails, a counted boot holds a FAIL row, or a log holds nothing that passed"""
import os, re, sys


def strip(l):
    return re.sub(r"^\[\s*[\d.]+\]\s*", "", l.rstrip("\n"))


def check(path):
    lines = [strip(l) for l in open(path, errors="replace")]
    if not any(l.startswith("COUNT boot=") for l in lines):
        if REQUIRE_COUNT:
            return f"{path}: no COUNT line (the program did not run to its end, or the board printed nothing)", False
        msg = old_style(path, lines)
        if "no complete run" not in msg:
            return msg, "  FAILED: " not in msg
        # An older log of a program with its own layout: it counts as unchecked-but-plausible only when it holds PASS rows and no FAIL row.
        p = sum(" PASS " in x for x in lines); f = sum(" FAIL " in x for x in lines)
        if p and not f:
            return f"{msg}; {p} PASS rows and no FAIL row, not verified by a count", True
        return f"{msg}; {p} PASS and {f} FAIL rows: nothing to pass", False
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "examples")); from logcut import cut_index
    mark = cut_index(lines); mark = -1 if mark is None else mark       # the capture opens before the flash: a boot whose COUNT line is above the marker is the previous image's
    boots, cur = [], None
    for i, l in enumerate(lines):
        if re.search(r"BOOT stm32-hal\S* .*reset_cause=0x[0-9a-f]+", l):
            cur = [l]; boots.append(cur)
        elif cur is not None:
            cur.append(l)
        if cur is not None and l.startswith("COUNT boot=") and i < mark:
            cur.append("# stale"); cur[0] = "# stale " + cur[0]
    done, partial, stale, problems = {}, 0, 0, []
    for b in boots:
        if b[0].startswith("# stale "):
            stale += 1; continue
        c = [x for x in b if x.startswith("COUNT boot=")]
        if not c:
            partial += 1; continue
        m = re.match(r"COUNT boot=(\d+) of (\d+) pass=(\d+) fail=(\d+) skip=(\d+)", c[0])
        if not m:
            problems.append("unreadable COUNT line: " + c[0]); continue
        k, n, p, f, s = map(int, m.groups())
        body = b[:b.index(c[0])]
        cp = sum(" PASS " in x for x in body); cf = sum(" FAIL " in x for x in body); cs = sum(" SKIP " in x for x in body)
        if (cp, cf, cs) != (p, f, s):
            problems.append(f"boot {k} of {n}: the log holds {cp} PASS {cf} FAIL {cs} SKIP, the program counted {p} {f} {s}")
        if k in done:
            problems.append(f"boot {k} of {n} appears twice (the board restarted on its own)")
        done[k] = (n, p, f, s, [x for x in body if " FAIL " in x])
    if not done:
        problems.append("no boot reached its COUNT line after the flash")
    else:
        n = next(iter(done.values()))[0]
        for k in range(1, n + 1):
            if k not in done:
                problems.append(f"boot {k} of {n} never reached its COUNT line")
    tot = [sum(v[i] for v in done.values()) for i in (1, 2, 3)]
    fails = [x for v in done.values() for x in v[4]]
    msg = (f"{path}: {len(done)} complete boot(s) ({', '.join(f'{k} of {v[0]}' for k, v in sorted(done.items()))}), "
           f"{partial} partial boot(s) from resets before the program's own run"
           f"{f', {stale} boot(s) of the previous image above the flash marker (not counted)' if stale else ''}; {tot[0]} PASS, {tot[1]} FAIL, {tot[2]} SKIP in the complete boots")
    if fails:
        msg += "  FAILED: " + "; ".join(fails)
    if problems:
        msg += "  COUNT CHECK FAILED: " + "; ".join(problems)
    return msg, not problems and not fails


def old_style(path, lines):
    run, runs, inside = [], [], False
    for l in lines:
        if "BOOT stm32-hal-on-mspm0 reset_cause=" in l and not l.endswith("reset_cause=0xe"):
            inside = True; run = [l]
        elif inside:
            run.append(l)
        if inside and "T11 iwdg.reset" in l:
            runs.append(run); inside = False
    full = [r for r in runs if any("T1 gpio" in x for x in r)]
    if not full:
        return f"{path}: no complete run (and no COUNT line)"
    r = full[0]
    p = sum(" PASS " in x for x in r); f = sum(" FAIL " in x for x in r); s = sum(" SKIP " in x for x in r)
    return f"{path}: {p} PASS, {f} FAIL, {s} SKIP in the first complete run (old log, no COUNT line)" + ("" if not f else "  FAILED: " + "; ".join(x for x in r if " FAIL " in x))


REQUIRE_COUNT = "--require-count" in sys.argv[1:]
bad = 0
for path in [a for a in sys.argv[1:] if a != "--require-count"]:
    try:
        msg, ok = check(path)
    except OSError as e:
        msg, ok = f"{path}: cannot read the log ({e.strerror})", False
    print(msg)
    if not ok:
        bad = 1
sys.exit(bad)
