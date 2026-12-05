#!/usr/bin/env python3
"""Host test for capture.py and check.py, no board needed:  python3 tools/dataset/test_dataset.py

Uses the saved synthetic log fixtures/stream_bmi160.txt (made by fixtures/make_fixtures.py; made-up
sine waves in BMI160 raw counts, not a sensor recording) and its key presses in fixtures/keys.txt.

1. capture.py replays the log: 3,200 rows, 100 Hz, the 40 ms gap and 3 missing samples found,
   the boot line and the cut-off line counted as unreadable, 900 rows per class.
2. check.py passes with small windows, and warns (exit 1) with the default 128-sample windows
   because 3 windows per class is too few.
3. check.py warns on an unbalanced set and on a board reset, and the TI layout export writes
   classes/<label>/*.csv plus train, val and test lists split by whole segments.
4. The line parser refuses broken lines.
Prints OK at the end, exit code 0; any FAIL gives exit code 1.
"""
import contextlib
import io
import os
import pathlib
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import capture  # noqa: E402
import check  # noqa: E402
import dslib  # noqa: E402

fails = 0


def ok(cond, what):
    global fails
    print(("ok   " if cond else "FAIL ") + what)
    fails += not cond


def run(fn, argv):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = fn(argv)
    return rc, buf.getvalue()


with tempfile.TemporaryDirectory() as tmp:
    csv_path = os.path.join(tmp, "fx.csv")
    rc, out = run(capture.main, ["--replay", str(HERE / "fixtures/stream_bmi160.txt"),
                                 "--keys-file", str(HERE / "fixtures/keys.txt"),
                                 "--keys", "i=idle,s=shake,c=circle", "--out", csv_path, "--quiet"])
    ok(rc == 0 and "wrote 3200 rows" in out, "capture replay wrote 3,200 rows")
    ok("board clock: 100.00 Hz (median step 10 ms)" in out, "measured sample rate 100.00 Hz from the board clock")
    ok("gaps: 1 (3 samples missing); board reported 3 skipped" in out, "one gap, 3 missing samples, matching the board's overrun line")
    ok("unreadable lines: 2" in out, "boot line and cut-off line counted as unreadable")
    names, rows = dslib.read_capture(csv_path)
    ok(names == ["ax", "ay", "az", "gx", "gy", "gz"], "channel names taken from the board's header line")
    counts = {}
    for r in rows:
        counts[r[2]] = counts.get(r[2], 0) + 1
    ok(counts == {"idle": 900, "shake": 900, "circle": 900, "none": 500}, f"rows per class {counts}")

    rc, out = run(check.main, [csv_path, "--window", "64", "--stride", "16", "--min-windows", "10"])
    ok(rc == 0 and "OK: every check passed" in out, "check passes with 64-sample windows")
    ok("idle             900     450      4.5        3       18  6/6/6" in out, "idle: 450 rows kept after trimming, 18 windows, split 6/6/6")
    ok("gap of 40 ms after t_ms 4990" in out, "check lists the 40 ms gap")
    rc, out = run(check.main, [csv_path])
    ok(rc == 1 and out.count("fewer than 100") == 3, "default 128-sample windows: warns that 3 per class is too few")

    # unbalanced: drop two of the three shake segments
    lines = open(csv_path).read().splitlines()
    head, body = lines[0], lines[1:]
    seen, keep = 0, []
    prev = None
    for ln in body:
        lab = ln.rsplit(",", 1)[1]
        if lab == "shake" and prev != "shake":
            seen += 1
        prev = lab
        if lab == "shake" and seen > 1:
            continue
        keep.append(ln)
    unb = os.path.join(tmp, "unbalanced.csv")
    open(unb, "w").write("\n".join([head] + keep) + "\n")
    rc, out = run(check.main, [unb, "--window", "64", "--stride", "16", "--min-windows", "5"])
    ok(rc == 1 and "classes unbalanced: 3.00 to 1" in out and "class shake: 1 segment(s)" in out,
       "unbalanced set warned: 3.00 to 1 and only 1 shake segment")

    # board reset: time goes back to 0 half way
    reset = os.path.join(tmp, "reset.csv")
    half = len(body) // 2
    shifted = [f"{int(l.split(',', 1)[0]) - int(body[half].split(',', 1)[0])},{l.split(',', 1)[1]}" for l in body[half:]]
    open(reset, "w").write("\n".join([head] + body[:half] + shifted) + "\n")
    rc, out = run(check.main, [reset, "--window", "64", "--stride", "16", "--min-windows", "5"])
    ok(rc == 1 and "clock went backwards 1 time(s)" in out, "board reset mid-recording warned")

    # TI layout
    ti = os.path.join(tmp, "ti")
    rc, out = run(check.main, [csv_path, "--window", "64", "--stride", "16", "--min-windows", "10", "--export-ti", ti])
    files = sorted(str(p.relative_to(ti)) for p in pathlib.Path(ti).rglob("*.csv"))
    ok(len(files) == 9 and all(f.startswith("classes/") for f in files), "TI layout: 9 segment files under classes/")
    tr = open(os.path.join(ti, "annotations/instances_train_list.txt")).read().split()
    te = open(os.path.join(ti, "annotations/instances_test_list.txt")).read().split()
    ok(len(tr) == 3 and len(te) == 3 and not set(tr) & set(te), "train and test lists: 3 files each, no overlap")
    first = open(os.path.join(ti, "classes", te[0])).readline().strip()
    ok(first == "time_ms,ax,ay,az,gx,gy,gz", "TI files start with time_ms (TI drops it) and the channel names")
    rc, out = run(check.main, [csv_path, "--min-windows", "1", "--plot", os.path.join(tmp, "p.png")])
    try:
        import matplotlib  # noqa: F401
        ok(os.path.getsize(os.path.join(tmp, "p.png")) > 10000, "plot written (matplotlib installed)")
    except ImportError:
        ok("plot skipped: matplotlib is not installed" in out, "plot skipped cleanly without matplotlib")

ok(dslib.parse_line("10,1,2,3", 3) == ("data", [10, 1, 2, 3]), "parser: good line")
ok(dslib.parse_line("10,1,2", 3)[0] == "bad", "parser: short line refused")
ok(dslib.parse_line("10,1,x,3", 3)[0] == "bad", "parser: non-number refused")
ok(dslib.parse_line("hello world", 3)[0] == "bad", "parser: text refused")
ok(dslib.parse_line("t_ms,ax,ay,az")[0] == "header", "parser: header recognised")
ok(dslib.parse_line("# overrun 3")[0] == "comment", "parser: comment recognised")

print("OK" if not fails else f"FAILED: {fails}")
sys.exit(1 if fails else 0)
