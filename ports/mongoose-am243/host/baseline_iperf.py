#!/usr/bin/env python3
"""One RAM load of the SDK's lwIP example as shipped (baseline image, no Mongoose) and three iperf2 runs against its server on port 5001.
FRL_PROBE=<probe serial> FRL_IF=<wired interface, default en9> baseline_iperf.py <baseline.out> <name> [--outdir logs]
Prints the time from the end of the load to the board's address and the three TCP rates. Addresses are replaced in the kept log."""
import argparse, os, re, subprocess, sys, threading, time
import serial
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
SHIM = os.path.join(REPO, "portability", "shim", "stm32hal_on_am243x", "test")
ap = argparse.ArgumentParser(); ap.add_argument("image"); ap.add_argument("name"); ap.add_argument("--outdir", default=os.path.join(HERE, "..", "logs")); args = ap.parse_args()
probe = os.environ["FRL_PROBE"]; ifname = os.environ.get("FRL_IF", "en9")
RUN = subprocess.run([sys.executable, os.path.join(REPO, "tools", "frl", "toolpath.py"), "ccs_scripting"], capture_output=True, text=True).stdout.strip()
log = []
def note(s): print(s, flush=True); log.append(s)
def sh(cmd, timeout=90): return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout).stdout
me = re.search(r"inet (\d+\.\d+\.\d+\.\d+)", sh(["ifconfig", ifname])).group(1)
def dbg(script, tag, extra=()):
    for _ in range(3):
        try:
            o = subprocess.run([RUN, script] + list(extra), capture_output=True, text=True, timeout=300).stdout
            if tag in o: return o
        except subprocess.TimeoutExpired: pass
        time.sleep(5)
    return ""
note("computer load average %.2f" % os.getloadavg()[0])
note("system reset: %s" % bool(dbg(os.path.join(SHIM, "sysreset_long.js"), "FRL_SYSRESET")))
note("PHY 15 hardware reset: %s" % bool(dbg(os.path.join(REPO, "am243x", "tools", "phy2_reset.js"), "FRL_PHY2RESET")))
time.sleep(12)
lines = []; stop = threading.Event()
port = serial.Serial("/dev/cu.usbmodem%s1" % probe, 115200, timeout=0.2); port.reset_input_buffer()
def reader():
    buf = b""
    while not stop.is_set():
        d = port.read(2048); buf += d
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1); lines.append((time.time(), l.decode("latin-1").strip()))
threading.Thread(target=reader, daemon=True).start()
o = dbg(os.path.join(REPO, "am243x", "tools", "ram_run.js"), "FRL_RUN", [os.path.abspath(args.image)]); t0 = time.time()
note("RAM load: %s" % ("FRL_RUN" in o))
ip = None
while time.time() - t0 < 120 and ip is None:
    for t, l in lines:
        m = re.search(r"status_callback==UP, local interface IP is (\d+\.\d+\.\d+\.\d+)", l)
        if m and m.group(1) != "0.0.0.0": ip = m.group(1); ta = t
    time.sleep(0.2)
if ip is None: note("no address"); sys.exit(1)
note("address after %.1f s from the end of the load" % (ta - t0)); time.sleep(3)
rates = []
for i in range(3):
    out = sh(["/usr/local/bin/iperf", "-c", ip, "-t", "8", "-f", "m", "-B", me])
    mm = re.findall(r"([\d.]+) Mbits/sec", out); rates.append(float(mm[-1]) if mm else 0)
    note("iperf2 run %d: %s Mbit/s (%s)" % (i + 1, mm[-1] if mm else "none", out.strip().splitlines()[-1] if out.strip() else ""))
note("iperf2 to the SDK's lwiperf server, baseline image: median %.1f Mbit/s" % sorted(rates)[1])
out = "\n".join(log) + "\n"
out = re.sub(r"\b192\.168\.\d+\.\d+\b", lambda m: "<computer address>" if m.group(0) == me else "<board address>", out)
os.makedirs(args.outdir, exist_ok=True); open(os.path.join(args.outdir, args.name + ".txt"), "w").write(out)
