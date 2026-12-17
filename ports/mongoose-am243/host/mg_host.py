#!/usr/bin/env python3
"""One fresh RAM load of the Mongoose image on the LP-AM243 and every check from the computer's side.

FRL_PROBE=<probe serial> FRL_IF=<the computer's wired interface, default en9> mg_host.py <image.out> <name> [--outdir logs] [--mqtt-secs 30]
Needs pyserial, mosquitto (broker and mosquitto_sub) and iperf (version 2) on the computer; CCStudio for the debugger.
Per run: debugger system reset, PHY 15 hardware reset, load into RAM (flash untouched), wait for the board's address on its console,
poll for the first HTTP reply, then the checks below. A broker is started for the run on the wired interface's address only
and stopped by its process id at the end. House addresses are replaced in the kept log (<board address> and so on).
"""
import argparse, gzip, hashlib, http.client, json, os, re, socket, statistics, subprocess, sys, tempfile, threading, time, zlib
import serial

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
SHIM = os.path.join(REPO, "portability", "shim", "stm32hal_on_am243x", "test")
ap = argparse.ArgumentParser()
ap.add_argument("image"); ap.add_argument("name")
ap.add_argument("--outdir", default=os.path.join(HERE, "..", "logs")); ap.add_argument("--mqtt-secs", type=float, default=30)
ap.add_argument("--no-load", action="store_true", help="do not reset or load: check the image that is already running")
args = ap.parse_args()
probe = os.environ["FRL_PROBE"]; ifname = os.environ.get("FRL_IF", "en9")
RUN = subprocess.run([sys.executable, os.path.join(REPO, "tools", "frl", "toolpath.py"), "ccs_scripting"], capture_output=True, text=True).stdout.strip()
MOSQ = "/opt/homebrew/opt/mosquitto/sbin/mosquitto"; MSUB = "/opt/homebrew/bin/mosquitto_sub"; IPERF = "/usr/local/bin/iperf"
log = []; passed = [0, 0]
def note(s): print(s, flush=True); log.append(s)
def check(name, ok, detail=""):
    passed[1] += 1; passed[0] += 1 if ok else 0
    note("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))
def sh(cmd, timeout=60): return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout).stdout
me = re.search(r"inet (\d+\.\d+\.\d+\.\d+)", sh(["ifconfig", ifname])).group(1)
gw = re.search(r"gateway: (\S+)", sh(["route", "-n", "get", "default"])).group(1)
try: built_for = open(os.path.join(os.path.dirname(os.path.abspath(args.image)), "mqtt_url.txt")).read().strip()
except OSError: built_for = ""
note("name %s image %s bytes sha256 %s" % (args.name, os.path.getsize(args.image), hashlib.sha256(open(args.image, "rb").read()).hexdigest()[:16]))
note("computer load average %s" % os.getloadavg()[0].__round__(2))
check("image built for this computer's broker address", built_for == "mqtt://%s:1883" % me, "")

# ---- broker on the wired address only
work = tempfile.mkdtemp(prefix="frl-mg-")
conf = os.path.join(work, "m.conf"); open(conf, "w").write("listener 1883 %s\nallow_anonymous true\npersistence false\n" % me)
broker = subprocess.Popen([MOSQ, "-c", conf], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)

def finish(code):
    broker.terminate()
    try: broker.wait(5)
    except Exception: pass
    out = "\n".join(log) + "\n"
    out = re.sub(r"\b(?:192\.168|10\.\d+)\.\d+\.\d+\b", lambda m: {me: "<computer address>", gw: "<router address>"}.get(m.group(0), "<board address>"), out)
    out = re.sub(r"\b([0-9a-f]{2}:){5}[0-9a-f]{2}\b", "xx:xx:xx:xx:xx:xx", out)
    os.makedirs(args.outdir, exist_ok=True); open(os.path.join(args.outdir, args.name + ".txt"), "w").write(out)
    sys.exit(code)

# ---- reset, load, console
lines = []; t_load = [None]; stop = threading.Event()
def reader(port):
    buf = b""
    while not stop.is_set():
        d = port.read(2048)
        if not d: continue
        buf += d
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            lines.append((time.time(), l.decode("latin-1").strip()))
port = serial.Serial("/dev/cu.usbmodem%s1" % probe, 115200, timeout=0.2)
def dbg(script, tag, tries=3):
    for _ in range(tries):
        try:
            o = subprocess.run([RUN, script] + ([args.image] if tag == "FRL_RUN" else []), capture_output=True, text=True, timeout=300, env=dict(os.environ)).stdout
            if tag in o: return o
        except subprocess.TimeoutExpired: pass
        time.sleep(5)
    return ""
if not args.no_load:
    note("system reset: %s" % bool(dbg(os.path.join(SHIM, "sysreset_long.js"), "FRL_SYSRESET")))
    note("PHY 15 hardware reset: %s" % dbg(os.path.join(HERE, "..", "..", "..", "am243x", "tools", "phy2_reset.js"), "FRL_PHY2RESET").strip().splitlines()[-1:])
    time.sleep(12)
    port.reset_input_buffer()
    th = threading.Thread(target=reader, args=(port,), daemon=True); th.start()
    o = dbg(os.path.join(HERE, "..", "..", "..", "am243x", "tools", "ram_run.js"), "FRL_RUN")
    t_load[0] = time.time()
    check("RAM load", "FRL_RUN" in o, "")
    if "FRL_RUN" not in o: finish(3)
else:
    th = threading.Thread(target=reader, args=(port,), daemon=True); th.start(); t_load[0] = time.time()
def wait_line(pat, secs):
    t_end = time.time() + secs
    while time.time() < t_end:
        for t, l in lines:
            m = re.search(pat, l)
            if m: return t, m
        time.sleep(0.2)
    return None, None
t_addr, m = wait_line(r"FRL_MG address=(\S+) netif=(\d+) up_ms=(\d+)", 120)
check("address on the console", m is not None, "")
if m is None:
    note("console tail: " + " | ".join(l for _, l in lines[-8:])); finish(1)
ip = m.group(1)
note("address after %.1f s from the end of the load; on the board's second interface (netif %s, MAC port 2); board clock at address %s ms" % (t_addr - t_load[0], m.group(2), m.group(3)))

def conn(timeout=5): return http.client.HTTPConnection(ip, 80, timeout=timeout, source_address=(me, 0))
def get(path, c=None, hdr=None):
    c = c or conn(); c.request("GET", path, headers=hdr or {}); r = c.getresponse(); b = r.read(); return r, b
# ---- first reply
t_first = None
while time.time() - t_load[0] < 150:
    try:
        r, b = get("/api/status", conn(0.5))
        if r.status == 200: t_first = time.time(); break
    except Exception: time.sleep(0.05)
check("first HTTP reply", t_first is not None, "")
if t_first is None: finish(1)
note("TIME load to first HTTP reply %.2f s (address seen at %.2f s, board clock at address %s ms)" % (t_first - t_load[0], t_addr - t_load[0], m.group(3)))

# ---- dashboard page and REST
# a browser sends this header; Mongoose serves the packed page only as its .gz variant
r, b = get("/", hdr={"Accept-Encoding": "gzip"})
page = gzip.decompress(b).decode() if r.getheader("Content-Encoding") == "gzip" else b.decode(errors="replace")
check("dashboard page", r.status == 200 and "LP-AM243 board" in page and "board.uptime_ms" in page, "status %d, %d bytes on the wire, %d bytes of page" % (r.status, len(b), len(page)))
r, b = get("/api/get/board"); d = json.loads(b)
need = {"uptime_ms", "counter", "temp_mc", "temp_code", "conns", "rx_bytes", "mqtt_sent", "ip"}
check("REST /api/get/board fields", need <= set(d), "got %s" % sorted(d))
check("REST address matches the board's", d.get("ip") == ip, "")
r, b = get("/api/status"); s1 = json.loads(b); t1 = time.time()
check("REST /api/status fields", {"uptime_ms", "counter", "temp_mc", "rx_bytes", "mqtt_sent", "conns"} <= set(s1), "")
time.sleep(3); r, b = get("/api/status"); s2 = json.loads(b); t2 = time.time()
du = s2["uptime_ms"] - s1["uptime_ms"]; dc = s2["counter"] - s1["counter"]; dh = (t2 - t1) * 1000
check("uptime tracks the computer's clock", abs(du - dh) < 150, "board %d ms, computer %.0f ms" % (du, dh))
check("counter ticks every 500 ms", abs(dc - du / 500) <= 1, "%d ticks in %d ms" % (dc, du))
note("temperature sensor 0: code %d, %.1f degC (SDK table)" % (s2["temp_code"] if "temp_code" in s2 else -1, s2["temp_mc"] / 1000))
r, b = get("/nonexistent"); check("unknown path gives 404", r.status == 404, "status %d" % r.status)

# ---- downloads
def blob(n):
    c = conn(20); t = time.perf_counter(); c.request("GET", "/api/blob?n=%d" % n); r = c.getresponse(); body = r.read(); dt = time.perf_counter() - t
    ok = len(body) == n and all(body[i] == i & 255 for i in range(0, n, 997))
    return ok, dt
ok, _ = blob(0); check("blob of 0 bytes", ok)
ok, _ = blob(1); check("blob of 1 byte", ok)
rates = []; allok = True
for i in range(5):
    ok, dt = blob(1048576); allok &= ok; rates.append(1048576 / dt / 1e6)
check("5 downloads of 1 MiB, length and content", allok, "MB/s %s" % " ".join("%.2f" % x for x in rates))
note("THROUGHPUT http download 1 MiB: median %.2f MB/s, best %.2f MB/s" % (statistics.median(rates), max(rates)))

# ---- latency
c = conn(); lat = []
for i in range(300):
    t = time.perf_counter(); c.request("GET", "/api/status"); c.getresponse().read(); lat.append((time.perf_counter() - t) * 1000)
lat.sort(); note("LATENCY keep-alive /api/status n=300: median %.2f ms, p95 %.2f ms, max %.2f ms" % (lat[150], lat[285], lat[-1]))
check("300 keep-alive requests answered", len(lat) == 300)
lat2 = []
for i in range(100):
    t = time.perf_counter(); cc = conn(); cc.request("GET", "/api/status"); cc.getresponse().read(); cc.close(); lat2.append((time.perf_counter() - t) * 1000)
lat2.sort(); note("LATENCY new connection per request n=100: median %.2f ms, p95 %.2f ms, max %.2f ms" % (lat2[50], lat2[95], lat2[-1]))
check("100 new-connection requests answered", len(lat2) == 100)

# ---- receive side: Mongoose sink on 5002, then the SDK's own iperf server on 5001
r, b = get("/api/status"); rx0 = json.loads(b)["rx_bytes"]
total = 8 * 1048576; chunk = bytes(range(256)) * 64
sk = socket.create_connection((ip, 5002), 10, source_address=(me, 0)); t = time.perf_counter()
for i in range(total // len(chunk)): sk.sendall(chunk)
dts = time.perf_counter() - t; sk.close(); time.sleep(0.5)
r, b = get("/api/status"); rx1 = json.loads(b)["rx_bytes"]
check("TCP sink counted every byte", rx1 - rx0 == total, "sent %d, board counted %d" % (total, rx1 - rx0))
note("THROUGHPUT tcp send to Mongoose sink 8 MiB: %.2f MB/s" % (total / dts / 1e6))
ip_out = sh([IPERF, "-c", ip, "-t", "8", "-f", "m", "-B", me], timeout=60)
mm = re.findall(r"([\d.]+) Mbits/sec", ip_out)
note("THROUGHPUT iperf2 client to the SDK's lwiperf server (port 5001): %s Mbit/s" % (mm[-1] if mm else "no result"))
note("iperf output tail: " + " | ".join(ip_out.strip().splitlines()[-2:]))
check("SDK iperf server answered", bool(mm))

# ---- MQTT
sub = subprocess.Popen([MSUB, "-h", me, "-t", "frl/am243/status", "-F", "%t %p"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
msgs = []
def rd():
    for l in sub.stdout: msgs.append((time.time(), l.strip()))
threading.Thread(target=rd, daemon=True).start()
time.sleep(args.mqtt_secs); sub.terminate()
n = len(msgs); ctr = []
for _, l in msgs:
    try: ctr.append(json.loads(l.split(" ", 1)[1])["counter"])
    except Exception: pass
span = msgs[-1][0] - msgs[0][0] if n > 1 else 0
exp_lo = int(args.mqtt_secs * 2) - 4
check("MQTT message count in %.0f s" % args.mqtt_secs, exp_lo <= n <= int(args.mqtt_secs * 2) + 2, "%d messages (expected %d to %d)" % (n, exp_lo, int(args.mqtt_secs * 2) + 2))
check("MQTT counters consecutive", len(ctr) == n and all(b - a == 1 for a, b in zip(ctr, ctr[1:])), "")
note("MQTT rate %.2f messages/s over %.1f s; first line: %s" % ((n - 1) / span if span else 0, span, msgs[0][1] if msgs else "-"))
note("RESULT %d of %d" % tuple(passed))
finish(0 if passed[0] == passed[1] else 1)
