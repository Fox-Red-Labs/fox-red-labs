#!/usr/bin/env python3
"""Flash one image to the LP-MSPM33C321A with DSLite, wait, then read RAM symbols back over the probe.

  FRL_PROBE=<your probe's serial> python3 read_ram.py <image.out> <wait seconds> [<symbol>:<bytes> ...] [--text <symbol>] [--until sym=0xMAGIC] [--no-flash]

Symbol addresses come from the image's linker map (a *.map in the image's folder). --until polls the symbol's first word
every 3 s until it equals the magic number (the wait is then the limit). --text prints a symbol as text, up to the first
zero byte. The probe serial is the one `python3 tools/frl/frl.py detect` lists. Touches only that probe.
Builds, not run from this copy: not run since the probe and tool lookup were added.
"""
import argparse, glob, os, re, subprocess, sys, tempfile, time
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "frl"))
import labport  # noqa: E402
import toolfind  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("image"); ap.add_argument("wait", type=float); ap.add_argument("syms", nargs="*")
    ap.add_argument("--text", action="append", default=[]); ap.add_argument("--until"); ap.add_argument("--no-flash", action="store_true")
    a = ap.parse_args()
    labport.probe("mspm33c321a", required=True)
    ccxml = str(labport.ccxml("mspm33c321a", "tools/frl/ccxml/mspm33c321a_xds110.ccxml"))
    dsl = toolfind.find("dslite")["exe"]
    maps = glob.glob(os.path.join(os.path.dirname(os.path.abspath(a.image)), "*.map"))
    mp = open(maps[0]).read() if maps else ""
    t0 = time.time()
    if not a.no_flash:
        r = subprocess.run([dsl, "flash", "-c", ccxml, "-e", "-f", "-v", a.image], capture_output=True, text=True)
        if r.returncode:
            print(r.stdout[-600:], r.stderr[-600:]); sys.exit(1)
    t1 = time.time(); print("flash %.1f s" % (t1 - t0), file=sys.stderr)

    def symaddr(name):
        if name.startswith("0x"):
            return int(name, 16)
        m = re.search(r"^\s*([0-9a-f]{8})\s+%s\s*$" % re.escape(name), mp, re.M)
        return int(m.group(1), 16) if m else None

    def read(addr, n):
        with tempfile.NamedTemporaryFile(suffix=".bin") as f:
            r = subprocess.run([dsl, "memory", "-c", ccxml, "-r", "0x%x,%d" % (addr, n), "-s", "8", "-o", f.name], capture_output=True, text=True)
            return None if r.returncode else open(f.name, "rb").read()

    if a.until:
        us, uv = a.until.split("="); uv = int(uv, 16); ua = symaddr(us)
        if ua is None:
            print(us, "not in map"); sys.exit(4)
        ok, t_end = False, time.time() + a.wait
        while time.time() < t_end:
            time.sleep(3)
            b = read(ua, 4)
            if b and int.from_bytes(b, "little") == uv:
                ok = True; break
        print("%s after %.1f s from flash end" % ("done" if ok else "TIMED OUT, magic never seen", time.time() - t1), file=sys.stderr)
        if not ok:
            sys.exit(3)
    else:
        time.sleep(a.wait)
    missing = False
    for s in a.syms + [t + ":10240" for t in a.text if not any(x.startswith(t + ":") for x in a.syms)]:
        name, n = s.split(":"); addr = symaddr(name)
        if addr is None:
            print(name, "not in map"); missing = True; continue
        b = read(addr, int(n))
        if b is None:
            print("read failed for", name); sys.exit(1)
        print("%s @0x%x:\n%s" % (name, addr, b.split(b"\0")[0].decode("latin1")) if name in a.text else "%s @0x%x: %s" % (name, addr, b.hex()))
    sys.exit(4 if missing else 0)


main()
