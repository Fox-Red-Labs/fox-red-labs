#!/usr/bin/env python3
"""Capture one run of wolfCrypt's own test and benchmark from the LP-MSPM33C321A and grade it.
  <python with pyserial> ports/wolfssl-mspm33/host/run.py --port /dev/cu.usbmodem<probe serial>1 --probe <probe serial> --log logs/run1.log [--json logs/run1.json]
Holds the serial port open, resets the board with xds110reset (toggle), reads until "FRL DONE" (or the timeout), writes the raw log, then grades it:
  - every algorithm line of wolfcrypt_test ("<name> test passed!" or "<name> test failed!") and the "FRL TEST END <code>" line (0 = all passed)
  - the TRNG check line ("FRL TRNG ... OK")
  - the benchmark table: throughput lines (KiB/s or MiB/s) and public-key lines (ops/sec and ms per op), kept as numbers
  --regrade <log> grades a saved log and touches no board."""
import argparse, json, re, subprocess, sys, time

import os
XDS = os.environ.get("XDS110RESET", "xds110reset")  # path to xds110reset (ccs_base/common/uscif/xds110 in your CCStudio folder)

def grade(text):
    text = text.replace("\r", "")
    res = {"tests": {}, "bench": {}, "notes": []}
    for m in re.finditer(r"^(\S.*?)\s+test (passed|failed)!\s*$", text, re.M):
        res["tests"][m.group(1).strip()] = m.group(2) == "passed"
    m = re.search(r"FRL TEST END (-?\d+)", text); res["test_end"] = int(m.group(1)) if m else None
    m = re.search(r"FRL BENCH END (-?\d+)", text); res["bench_end"] = int(m.group(1)) if m else None
    res["done"] = "FRL DONE" in text
    m = re.search(r"FRL TRNG rc (-?\d+) words (\d+) ones (\d+) of 8192 equal_neighbours (\d+) repeats (\d+) shifted (\d+) (\w+)", text)
    res["trng"] = ({"rc": int(m.group(1)), "ones": int(m.group(3)), "equal_neighbours": int(m.group(4)), "repeats": int(m.group(5)), "shifted": int(m.group(6)), "ok": m.group(7) == "OK"} if m else None)
    m = re.search(r"FRL MEM heap_high_water (\d+) of (\d+) stack_high_water (\d+) of (\d+)", text)
    if m: res["heap_high_water"], res["heap_bytes"], res["stack_high_water"], res["stack_bytes"] = map(int, m.groups())
    m = re.search(r"FRL BOOT wolfcrypt (\S+) cpu_hz (\d+)", text)
    if m: res["version"], res["cpu_hz"] = m.group(1), int(m.group(2))
    # throughput: "AES-128-GCM-enc    128 KiB took 1.002 seconds,  127.745 KiB/s"   (name may hold spaces)
    for m in re.finditer(r"^(.+?)\s+([\d.]+) (KiB|MiB) took ([\d.]+) seconds,\s+([\d.]+) (KiB|MiB)/s", text, re.M):
        v = float(m.group(5)) * (1024.0 if m.group(6) == "MiB" else 1.0)
        res["bench"][m.group(1).strip()] = {"kind": "throughput", "kib_s": v, "bytes": float(m.group(2)) * (1024 if m.group(3) == "KiB" else 1048576), "seconds": float(m.group(4))}
    # public key: "ECDSA   [      SECP256R1]   256  sign         11 ops took 1.011 sec, avg 91.909 ms, 10.880 ops/sec"
    for m in re.finditer(r"^(\S.*?)\s+(\d+) ops took ([\d.]+) sec, avg ([\d.]+) ms,\s+([\d.]+) ops/sec", text, re.M):
        name = re.sub(r"\s+", " ", m.group(1)).strip()
        res["bench"][name] = {"kind": "ops", "ops": int(m.group(2)), "seconds": float(m.group(3)), "ms_per_op": float(m.group(4)), "ops_s": float(m.group(5))}
    res["pass_count"] = sum(res["tests"].values()); res["fail_count"] = len(res["tests"]) - res["pass_count"]
    res["ok"] = bool(res["done"] and res["test_end"] == 0 and res["fail_count"] == 0 and res["tests"] and res["bench_end"] == 0 and res["trng"] and res["trng"]["ok"] and res["bench"])
    return res

def clock_fit(stamps):
    """stamps: [(host seconds, device ms)] from the FRL T lines. Least-squares line of device seconds against host seconds:
    slope 1.0 means the board's CPU clock and the Mac's agree. Returns None with fewer than 10 points or under 300 s of span."""
    if len(stamps) < 10: return None
    xs = [s[0] - stamps[0][0] for s in stamps]; ys = [s[1] / 1000.0 for s in stamps]
    span = xs[-1] - xs[0]
    if span < 300.0: return {"points": len(stamps), "span_s": round(span, 1), "ppm": None, "note": "span under 300 s: not a clock row"}
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
    resid = max(abs(y - (my + slope * (x - mx))) for x, y in zip(xs, ys))
    return {"points": n, "span_s": round(span, 1), "slope": slope, "ppm": round((slope - 1.0) * 1e6, 0), "max_residual_s": round(resid, 4)}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port"); ap.add_argument("--probe"); ap.add_argument("--log"); ap.add_argument("--json")
    ap.add_argument("--timeout", type=float, default=900); ap.add_argument("--noreset", action="store_true")
    ap.add_argument("--regrade", help="grade a saved log, touch no board")
    a = ap.parse_args()
    if a.regrade:
        res = grade(open(a.regrade, errors="replace").read())
    else:
        import serial
        s = serial.Serial(a.port, 115200, timeout=0.2); s.reset_input_buffer()
        if not a.noreset:
            r = subprocess.run([XDS, "-s", a.probe, "-a", "toggle", "-d", "200"], capture_output=True, text=True)
            print("reset rc", r.returncode)
        buf = b""; t0 = time.time(); chunks = []
        while time.time() - t0 < a.timeout:
            c = s.read(2048)
            if c: chunks.append((time.time(), c)); buf += c
            if b"FRL DONE" in buf: break
        s.close()
        text = buf.decode("latin1")
        # host arrival time of each FRL T stamp line: the time of the chunk that completed the line
        stamps = []; pending = b""
        for tm, c in chunks:
            pending += c
            while b"\n" in pending:
                line, pending = pending.split(b"\n", 1)
                m = re.match(rb"\s*FRL T (\d+)", line.replace(b"\r", b""))
                if m: stamps.append((tm, int(m.group(1))))
        if a.log: open(a.log, "w").write(text.replace("\r", ""))
        res = grade(text); res["seconds"] = round(time.time() - t0, 1); res["clock"] = clock_fit(stamps)
    if a.json: json.dump(res, open(a.json, "w"), indent=1, sort_keys=True)
    print("wolfcrypt_test: %d passed, %d failed, test_end %s, bench_end %s, trng %s, benchmark rows %d" % (res["pass_count"], res["fail_count"], res["test_end"], res["bench_end"], (res["trng"] or {}).get("ok"), len(res["bench"])))
    for k, v in res["bench"].items():
        print("  %-34s %s" % (k, ("%.1f KiB/s" % v["kib_s"]) if v["kind"] == "throughput" else ("%.3f ms/op, %.3f ops/s" % (v["ms_per_op"], v["ops_s"]))))
    if res.get("clock"): print("clock fit:", res["clock"])
    print("RUN OK" if res["ok"] else "RUN FAILED")
    sys.exit(0 if res["ok"] else 1)

if __name__ == "__main__":
    main()
