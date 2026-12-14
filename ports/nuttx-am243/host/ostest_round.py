#!/usr/bin/env python3
"""Load an image (RAM only), run upstream's ostest one or more times in the same boot, and tally every section.

  ostest_round.py <image> <log> [--runs 1] [--ostest-secs 900] [--port <console>] [--label text]

Per run it prints: the exit status, the sections that ran (each 'user_main: ... test' header), the memory table after each
(used heap before and after), and the lines that look like failures. `free` is read before the first run and after the last.
The last line is 'ROUND runs=N exit=[...] sections=[...] growth=[...]'. Used by the second-round runs of 2026-12-07."""
import argparse, os, re, sys, time, subprocess
import serial

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import nuttx_host as H


def tables(text):
    """[(section header before the table, used before, used after, ordblks before, ordblks after)] in order."""
    out = []; last = "start"
    pat = re.compile(r"^user_main: (.*)$|^(?:End of test|Final) memory usage:\n.*\n=+.*\narena +(\w+) +(\w+)\nordblks +(\w+) +(\w+)\nmxordblk +(\w+) +(\w+)\n"
                     r"uordblks +(\w+) +(\w+)\nfordblks +(\w+) +(\w+)", re.M)
    for m in pat.finditer(text):
        if m.group(1) is not None:
            if re.search(r"test|tests|Begin|Exiting", m.group(1)): last = m.group(1)
            continue
        out.append((last, int(m.group(8), 16), int(m.group(9), 16), int(m.group(4)), int(m.group(5))))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("image"); ap.add_argument("logfile")
    ap.add_argument("--runs", type=int, default=1); ap.add_argument("--ostest-secs", type=float, default=900)
    ap.add_argument("--port", default=None); ap.add_argument("--label", default="")
    a = ap.parse_args(); a.port = a.port or H.default_port()
    with open(a.logfile, "w") as log, serial.Serial(a.port, 115200, timeout=0.2) as port:
        c = H.Console(port, log)
        time.sleep(0.5); port.reset_input_buffer()
        r = subprocess.run([H.RUN or H.find_ccs_run(), H.RAM_RUN, a.image], capture_output=True, text=True, timeout=240)
        if "FRL_RUN" not in r.stdout:
            sys.exit("load failed:\n" + r.stdout[-800:] + r.stderr[-800:])
        boot, _ = c.until(H.PROMPT, 15)
        c.say("LABEL " + a.label)
        c.say("BOOT_OK %s" % (boot.endswith("nsh> ")))
        out, _ = c.cmd("free"); c.say("FREE_BEFORE " + " | ".join(l.strip() for l in out.split("\n") if "Umem" in l or "total" in l))
        exits = []; secs = []; growth = []; errs = []
        for n in range(a.runs):
            t0 = time.monotonic()
            out, _ = c.cmd("ostest", a.ostest_secs, token=b"ostest_main: Exiting with status")
            tail, _ = c.until(H.PROMPT, 10)
            text = (out + tail).replace("\r", "")
            m = re.search(r"ostest_main: Exiting with status (-?\d+)", text)
            exits.append(m.group(1) if m else "none")
            heads = re.findall(r"^user_main: (.* tests?)$", text, re.M)
            secs.append(len(heads))
            tb = tables(text)
            g = [(h, a_, b_ - a_) for h, a_, b_, _, _ in tb if b_ != a_]
            growth.append(g)
            e = [l for l in text.split("\n") if re.search(r"ERROR|FAIL|assert|abort|PANIC|panic|Unhandled|dump", l)]
            errs.append(e)
            c.say("RUN %d wall_s=%.1f exit=%s sections=%d tables=%d" % (n + 1, time.monotonic() - t0, exits[-1], len(heads), len(tb)))
            c.say("RUN %d heads: %s" % (n + 1, "; ".join(heads)))
            c.say("RUN %d used_heap_first_table_before=%s last_table_after=%s" % (n + 1, tb[0][1] if tb else None, tb[-1][2] if tb else None))
            for h, before, d in g: c.say("RUN %d GROWTH %+d bytes at table after '%s' (used before %d)" % (n + 1, d, h, before))
            for l in e[:30]: c.say("RUN %d ERRLINE %s" % (n + 1, l.strip()))
            log.write("RUN %d TEXT_BEGIN\n%s\nRUN %d TEXT_END\n" % (n + 1, text, n + 1)); log.flush()
        out, _ = c.cmd("free"); c.say("FREE_AFTER " + " | ".join(l.strip() for l in out.split("\n") if "Umem" in l or "total" in l))
        c.say("ROUND runs=%d exit=%s sections=%s growth_counts=%s error_lines=%s" % (a.runs, exits, secs, [len(g) for g in growth], [len(e) for e in errs]))


main()
