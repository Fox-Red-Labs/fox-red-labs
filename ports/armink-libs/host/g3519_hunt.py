#!/usr/bin/env python3
"""FlashDB power-cut hunt on the LP-MSPM0G3519. One script, wait on it.
  FRL_PROBE=<probe serial> python3 -I host/g3519_hunt.py --elf out/g3519-g64-c512-s32/armink.out --cuts 1000 --log logs/g3519-cut-hunt.txt
Each cut: start the write loop (`kvloop`: write record r<seq mod 32>, then the counter `ctr`, forever), wait a random time, then cut.
The cut is a system reset requested through the debug port (OpenOCD `reset halt`, `sysresetreq`) with the core held at the reset vector, NOT a loss of supply and not a pulse on the nRST pin: a reset stops
the CPU and the flash controller in the middle of whatever command was running, but the supply never falls, so a real brown-out could
interrupt a program or erase pulse in ways a reset does not. While the core is held, before any boot code runs, the script reads
  - the in-flight marker (RAM the start-up code does not clear: loop pass, key being written, flash call program or erase, its address),
  - the whole key-value partition (128 kB) through the debug port,
then lets the board boot, reads the boot lines, runs `kvverify` (every key's state) and compares it with what the loop guarantees:
every record r00..r31 holds the newest value written to its slot, the counter is the newest record's number or one less, nothing missing.
On a failed check the held pre-boot dump is kept (before FlashDB's recovery can rewrite anything) and the hunt goes on unless --stop-on-fail."""
import argparse, os, random, re, subprocess, sys, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from armink import Console, Ocd, kv

ap = argparse.ArgumentParser()
ap.add_argument("--elf", required=True); ap.add_argument("--cuts", type=int, default=1000)
ap.add_argument("--log", required=True); ap.add_argument("--seed", type=int, default=None)
ap.add_argument("--dmin", type=float, default=0.02); ap.add_argument("--dmax", type=float, default=1.2)
ap.add_argument("--pprog", type=float, default=0.4, help="share of cuts made inside a flash program call by the firmware itself")
ap.add_argument("--perase", type=float, default=0.3, help="share of cuts made inside a flash erase call by the firmware itself")
ap.add_argument("--no-prefill", action="store_true")
ap.add_argument("--resume", action="store_true", help="continue on the database as it is: no wipe, no prefill (a part-two run after a stopped part one)")
ap.add_argument("--stop-on-fail", action="store_true"); ap.add_argument("--keep", default="")
ap.add_argument("--scratch", default=os.environ.get("ARMINK_SCRATCH", "/tmp"))
a = ap.parse_args()
seed = a.seed if a.seed is not None else int(time.time()) & 0xffffff
rnd = random.Random(seed)
KV_ADDR, KV_LEN = 0x40000, 0x20000
nm = subprocess.run([os.environ.get("TIARMNM", "tiarmnm"), a.elf], capture_output=True, text=True).stdout
MARK = int(re.search(r"^([0-9a-f]{8}) \w g_mark$", nm, re.M).group(1), 16)
def sym(n):
    mm = re.search(r"^([0-9a-f]{8}) \w %s$" % n, nm, re.M); return int(mm.group(1), 16)
HOLDA, STATA = sym("g_hold"), sym("g_inj_stat")
logf = open(a.log, "w")
def out(s):
    print(s, flush=True); logf.write(s + "\n"); logf.flush()

c = Console(); o = Ocd(); time.sleep(1)
o.s.sendall(b"reset_config none\ncortex_m reset_config sysresetreq\n"); time.sleep(0.3)

def ocd(cmd, wait=0.25):
    o.s.settimeout(0.2)
    try:
        while o.s.recv(65536): pass
    except Exception: pass
    o.s.sendall(cmd.encode() + b"\n"); time.sleep(wait); buf = b""
    o.s.settimeout(0.3)
    while True:
        try:
            d = o.s.recv(65536)
        except Exception:
            break
        if not d: break
        buf += d
    return buf.decode("latin1")

def peek(addr):
    """Read one word of RAM through the debug port while the core runs (no halt). Returns int or None."""
    o.s.settimeout(0.05)
    try:
        while o.s.recv(65536): pass
    except Exception: pass
    o.s.sendall(("mdw 0x%x 1\n" % addr).encode()); buf = b""; t0 = time.time()
    o.s.settimeout(0.05)
    while time.time() - t0 < 0.5:
        try: buf += o.s.recv(4096)
        except Exception: pass
        m = re.search(rb"0x[0-9a-f]+: ([0-9a-f]{8})", buf)
        if m and buf.rstrip().endswith(b">"): return int(m.group(1), 16)
    return None

def boot_text(timeout=15):
    m = c.wait(r"READY [^\n]*\n[\s\S]*letter:/\$ ", timeout)
    return m

def mdw(addr, n):
    """Read n words of target memory through the debug port. Works with the core running or held."""
    o.s.settimeout(0.05)
    try:
        while o.s.recv(65536): pass
    except Exception: pass
    o.s.sendall(("mdw 0x%x %d\n" % (addr, n)).encode()); buf = b""; t0 = time.time()
    while time.time() - t0 < 1.0:
        try: buf += o.s.recv(4096)
        except Exception: pass
        if buf.rstrip().endswith(b">"):
            vals = []
            for m in re.finditer(rb"0x[0-9a-f]+: ((?:[0-9a-f]{8} ?)+)", buf): vals += [int(x, 16) for x in m.group(1).split()]
            if len(vals) >= n: return vals[:n]
    return None

def cut_and_capture(i):
    """System reset requested through the debug port with the core held at the reset vector (`reset halt`); no boot code has run, so the
    in-flight marker (RAM the start-up code does not clear) and the whole partition are as the reset left them. Then resume."""
    c.buf = b""
    o.s.settimeout(0.05)
    try:
        while o.s.recv(65536): pass
    except Exception: pass
    o.s.sendall(b"reset halt\n"); buf = b""; t0 = time.time(); o.s.settimeout(0.1)
    while time.time() - t0 < 6 and b"xPSR" not in buf:
        try: buf += o.s.recv(4096)
        except Exception: pass
    held = b"halted" in buf
    vals = mdw(MARK, 7) if held else None
    mark = None
    if vals and vals[0] == 0x4F504D4B:
        mark = dict(opn=vals[1], key=vals[2], fop=vals[3], addr=vals[4], nprog=vals[5], nerase=vals[6])
    path = os.path.join(a.scratch, "armink-kvdump.bin"); sz = 0
    if held:
        o.s.settimeout(0.2)
        try:
            while o.s.recv(65536): pass
        except Exception: pass
        o.s.sendall(("dump_image %s 0x%x 0x%x\necho DUMPDONE\n" % (path, KV_ADDR, KV_LEN)).encode()); buf = b""; t0 = time.time()
        while time.time() - t0 < 30 and buf.count(b"DUMPDONE") < 2:     # the command echo and the answer both hold the word
            try: buf += o.s.recv(4096)
            except Exception: pass
        try: sz = os.path.getsize(path)
        except OSError: sz = 0
    o.s.sendall(b"resume\n"); time.sleep(0.05)
    return mark, path, sz, held

def capture_held():
    """The firmware reset itself inside a flash call and is spinning at the top of main (g_hold set). Read marker, status, partition; release."""
    vals = mdw(MARK, 7); st = mdw(STATA, 1)
    mark = dict(opn=vals[1], key=vals[2], fop=vals[3], addr=vals[4], nprog=vals[5], nerase=vals[6]) if vals and vals[0] == 0x4F504D4B else None
    path = os.path.join(a.scratch, "armink-kvdump.bin"); sz = 0
    o.s.settimeout(0.2)
    try:
        while o.s.recv(65536): pass
    except Exception: pass
    o.s.sendall(("dump_image %s 0x%x 0x%x\necho DUMPDONE\n" % (path, KV_ADDR, KV_LEN)).encode()); buf = b""; t0 = time.time()
    while time.time() - t0 < 30 and buf.count(b"DUMPDONE") < 2:
        try: buf += o.s.recv(4096)
        except Exception: pass
    try: sz = os.path.getsize(path)
    except OSError: sz = 0
    o.s.sendall(("mww 0x%x 0\n" % HOLDA).encode()); time.sleep(0.05)
    return mark, path, sz, (st[0] if st else None)

def restart_ocd():
    """Replace the debug connection (a failed `reset halt` can leave OpenOCD and the probe in a state where nothing answers)."""
    global o
    try: o.p.kill(); o.p.wait(5)
    except Exception: pass
    time.sleep(2); o = Ocd(); time.sleep(1)
    o.s.sendall(b"reset_config none\ncortex_m reset_config sysresetreq\n"); time.sleep(0.3)

def keyname(k):
    if k == 0: return "none"
    if k == 33: return "ctr"
    return "r%02d" % (k - 1)

out(f"HUNT seed={seed} cuts={a.cuts} delay_s={a.dmin}..{a.dmax} marker_addr=0x{MARK:08x}")
o.s.sendall(("mww 0x%x 0\n" % HOLDA).encode()); time.sleep(0.1)     # release a board that a stopped earlier run left waiting at the top of main
c.buf = b""; ocd("reset run", 0.3); boot_text(20); c.sync()
if a.resume: a.no_prefill = True
m, t = (None, "") if a.resume else c.cmd("kvwipe", r"KVOPEN[^\n]*\n", 120); out("WIPE " + ("skipped, resuming on the existing database" if a.resume else (t.strip().splitlines()[-1] if m else "no answer")))
# bring the partition to steady state (full of live keys and garbage)
if not a.no_prefill:
  m, t = c.cmd("kvfill 500 1", r"KVFILL[^\n]*\n", 300); out("PREFILL " + (re.search(r"KVFILL[^\n]*", t).group(0) if m else "no answer"))
  m, t = c.cmd("kvchurn 500 3 100", r"KVCHURN[^\n]*\n", 1200); out("PREFILL " + (re.search(r"KVCHURN[^\n]*", t).group(0) if m else "no answer"))
  m, t = c.cmd("kvloop", r"LOOP start[^\n]*\n", 15); out("PREFILL kvloop left by a reset"); ocd("reset run", 0.3); boot_text(20); c.sync()
fails = 0; stats = dict(n=0, ok=0, bad=0, nomark=0, fop0=0, prog=0, erase=0, keys={}, nmi=0, hang=0, how={})
recovered = 0
for i in range(a.cuts):
    if not c.sync(3):
        out(f"cut {i}: console silent before the cut; restarting the debug connection and the board (harness recovery, not a cut)"); recovered += 1
        restart_ocd(); c.buf = b""; ocd("reset run", 0.5); boot_text(25); c.sync()
    for stale in (os.path.join(a.scratch, "armink-kvdump.bin"),):
        try: os.remove(stale)
        except OSError: pass
    mode = rnd.choices(["inj-program", "inj-erase", "time"], [a.pprog, a.perase, max(0.0, 1 - a.pprog - a.perase)])[0]
    how = mode; stat = None; held = False; mark = None; dump = None; sz = 0; injargs = ""
    if mode != "time":
        kind = 1 if mode == "inj-program" else 2
        skip = rnd.randint(0, 80) if kind == 1 else rnd.randint(0, 1)
        us = rnd.uniform(0, 200) if kind == 1 else rnd.uniform(0, 2500)
        injargs = f"skip={skip} wait_us={us:.0f}"
        mi, _t = c.cmd(f"kvinj {kind} {skip} {int(us)}", r"INJ armed[^\n]*\n", 5)
        if not mi: out(f"cut {i}: kvinj not acknowledged: {c.buf[-100:]!r}")
    mm0, _t = c.cmd("kvloop", r"LOOP start seq=(\d+)\r?\n", 15)
    if not mm0:
        out(f"cut {i}: loop did not start: {c.buf[-120:]!r}"); stats["hang"] += 1
    t0 = time.time()
    if mode != "time":
        c.buf = c.buf[c.buf.decode("latin1").find("LOOP start"):] if mm0 else c.buf
        held = bool(c.wait(r"HOLD", 10))
        d = time.time() - t0
        tcut = time.time()
        if held:
            mark, dump, sz, stat = capture_held()
        else:
            how += "-nofire"; mark, dump, sz, held = cut_and_capture(i)
    else:
        d = rnd.uniform(a.dmin, a.dmax)
        while time.time() - t0 < d: c.read_some(0.01)
        tcut = time.time(); mark, dump, sz, held = cut_and_capture(i)
    m = boot_text(20); txt = c.buf.decode("latin1")
    if m: c.sync()
    prev = re.search(r"PREV[^\n]*", txt)
    boot = kv(re.search(r"READY[^\n]*", m.group(0)).group(0)) if m else None
    nmi = "NMI idx" in txt
    line = "none"; v = {}; keys = ""
    if m:
        mm, tt = c.cmd("kvverify", r"KVVERIFY[^\n]*\n", 30)
        if mm: c.wait(r"letter:/\$ ", 2)
        tt = c.buf.decode("latin1")
        if mm:
            line = re.search(r"KVVERIFY[^\n]*", tt).group(0).strip(); v = kv(line)
            ks = re.search(r"KEYS[^\n]*", tt); keys = ks.group(0).strip() if ks else ""
    ok = bool(boot) and boot.get("kv_rc") == 0 and v.get("ok") == 1 and not nmi
    stats["n"] += 1; stats["ok"] += ok; stats["bad"] += (not ok); stats["nmi"] += nmi
    if mark is None: stats["nomark"] += 1
    else:
        stats["fop0" if mark["fop"] == 0 else "prog" if mark["fop"] == 1 else "erase"] += 1
        stats["keys"][keyname(mark["key"])] = stats["keys"].get(keyname(mark["key"]), 0) + 1
    inflight = f"unknown held={held}" if mark is None else f"{keyname(mark['key'])} pass={mark['opn']} flash_call={['none','program','erase'][mark['fop']] if mark['fop'] < 3 else mark['fop']} addr=0x{mark['addr']:05x}"
    rec = f"cut {i} how={how} {injargs} delay={d:.3f} cmd_status={'-' if stat is None else hex(stat)}{'(in progress at reset)' if stat is not None and stat & 4 else ''} inflight[{inflight}] boot_kv_rc={boot.get('kv_rc') if boot else None} init_us={boot.get('kv_init_us') if boot else None} {line}"
    out(rec); out(f"   {keys}"); stats["how"][how] = stats["how"].get(how, 0) + 1
    if prev: out(f"   {prev.group(0).strip()}")
    out(f"   held={held} dump_bytes={sz} t_cut_s={time.time() - tcut:.1f}")
    if not ok:
        fails += 1
        keep = os.path.join(os.path.dirname(os.path.abspath(a.log)), f"g3519-cutfail-{seed}-{i}-before-boot.bin")
        try:
            os.replace(dump, keep); out(f"FAIL cut {i}: partition read before the boot kept as {os.path.basename(keep)} ({sz} bytes); NMI={nmi}; boot text tail {txt[-300:]!r}")
        except OSError as e:
            out(f"FAIL cut {i}: could not keep the dump: {e}")
        out(f"   {keys}")
        if a.stop_on_fail: break
        if not m:
            c.buf = b""; ocd("reset run", 0.3); boot_text(20)
out("SUMMARY " + json.dumps(stats) + f" seed={seed} cuts_run={stats['n']} failures={fails} harness_recoveries={recovered}")
o.close(); c.close()
