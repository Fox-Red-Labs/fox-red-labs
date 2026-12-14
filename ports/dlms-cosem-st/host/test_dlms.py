#!/usr/bin/env python3
"""Host proof of the DLMS/COSEM meter: the native meter (out/host/meter_host) on a pseudo-terminal, Gurux's Python
client (gurux-dlms, GPL-2.0, installed with pip into a throwaway venv, not part of this repo) on the other end.
Checks: association with no authentication, low authentication (and a wrong password), high authentication with GMAC
and an authenticated, encrypted channel (and a wrong key), clock, energy register, load profile whole and by entry,
a clock write, and a restart that keeps the register, the profile and the invocation counter.
Prints one line per check and "DLMS CHECK: PASS (n checks passed, 0 failed)" at the end. Exit 0 only when all pass."""
import os, sys, time, signal, subprocess, tty, tempfile, argparse, json
import pytest
pytest.importorskip("gurux_dlms", reason="gurux_dlms (pip install gurux-dlms) is not installed")
from gurux_dlms import GXDLMSClient, GXByteBuffer, GXReplyData, GXDateTime
from gurux_dlms.enums import Authentication, InterfaceType, Security
from gurux_dlms.secure import GXDLMSSecureClient
from gurux_dlms.objects import GXDLMSClock, GXDLMSRegister, GXDLMSProfileGeneric, GXDLMSData, GXDLMSAssociationLogicalName

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = GXDLMSClient.getServerAddressFromSerialNumber(123456, 1)
passed = failed = 0
def check(ok, what, detail=""):
    global passed, failed
    if ok: passed += 1
    else: failed += 1
    print(("ok   " if ok else "FAIL ") + what + (("  [" + str(detail) + "]") if detail != "" else ""), flush=True)

class Meter:
    def __init__(self, exe, flash, power=3600, capture=1, prefill=0):
        a = [exe, "--flash", flash, "--power", str(power), "--capture", str(capture), "--prefill", str(prefill)]
        self.p = subprocess.Popen(a, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        line = self.p.stdout.readline().strip(); assert line.startswith("PTY "), line
        self.fd = os.open(line[4:], os.O_RDWR | os.O_NOCTTY); tty.setraw(self.fd)
        import select; time.sleep(0.6)
        self.boot = b""
        while select.select([self.fd], [], [], 0.1)[0]: self.boot += os.read(self.fd, 512)      # a boot line (keys blank) is not part of a frame
        self.err = ""
    def stop(self):
        os.close(self.fd); self.p.send_signal(signal.SIGTERM)
        out, self.err = self.p.communicate(timeout=10); return out.strip().splitlines()[-1] if out.strip() else ""

class SerialMeter:
    """A real board: the LaunchPad kit's USB serial port, 9600 8N1, raw."""
    def __init__(self, port, baud=9600):
        import termios
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK); tty.setraw(self.fd)
        a = termios.tcgetattr(self.fd); sp = getattr(termios, "B%d" % baud); a[4] = a[5] = sp; a[2] = (a[2] & ~termios.CSIZE) | termios.CS8; termios.tcsetattr(self.fd, termios.TCSANOW, a)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
    def stop(self): os.close(self.fd); return ""

def exchange(m, data, timeout=3.0):
    """Send one request and collect bytes until one complete HDLC frame is in (its length is in bytes 1 and 2)."""
    os.write(m.fd, bytes(data)); buf = b""; end = time.time() + timeout
    while time.time() < end:
        try:
            import select
            r, _, _ = select.select([m.fd], [], [], 0.05)
            if r: buf += os.read(m.fd, 512)
        except OSError: break
        if len(buf) > 3 and buf[0] == 0x7E and len(buf) >= (((buf[1] & 7) << 8) | buf[2]) + 2: return buf   # the length field, not the flag: a payload can hold 0x7E
    return buf

def transact(m, c, frames):
    """Send each frame of a request and return the full reply, following more-data requests and window frames."""
    reply = GXReplyData()
    if frames is None: return reply
    if not isinstance(frames, list): frames = [frames]
    for f in frames:
        reply.clear(); notify = None
        raw = exchange(m, f)
        if not raw: raise TimeoutError("no reply")
        data = GXByteBuffer(raw)
        while not c.getData(data, reply, None) or reply.isMoreData():
            pass_more = False
            if reply.isMoreData():
                req = c.receiverReady(reply)
                raw = exchange(m, req)
                if not raw: raise TimeoutError("no reply to receiver ready")
                data = GXByteBuffer(raw)
                continue
            break
    return reply

def try_read(m, c, obj, idx):
    """One read that may be refused: True when a value came back, False with the reason when the server said no or stayed silent."""
    try:
        reply = GXReplyData()
        for f in c.read(obj, idx):
            raw = exchange(m, f)
            if not raw: return False, "no reply"
            c.getData(GXByteBuffer(raw), reply)
        return (reply.error == 0 and reply.value is not None), "server error %s" % reply.error
    except Exception as e: return False, type(e).__name__ + ": " + str(e).strip().replace("\n", " ")[:50]

ASSOC = ["0.0.40.0.1.255", "0.0.40.0.2.255", "0.0.40.0.4.255"]
def check_no_secrets(m, c, who):
    for ln in ASSOC:
        ok, why = try_read(m, c, GXDLMSAssociationLogicalName(ln), 7); check(not ok, "%s client cannot read the secret (attribute 7) of association %s" % (who, ln), why)

def read_attr(m, c, obj, idx):
    reply = GXReplyData(); 
    frames = c.read(obj, idx)
    first = True
    for f in frames:
        raw = exchange(m, f)
        if not raw: raise TimeoutError("no reply")
        data = GXByteBuffer(raw)
        if first: reply.clear(); first = False
        c.getData(data, reply)
        while reply.isMoreData():
            req = c.receiverReady(reply)
            raw = exchange(m, req)
            if not raw: raise TimeoutError("no reply to receiver ready")
            c.getData(GXByteBuffer(raw), reply)
    c.updateValue(obj, idx, reply.value)
    return reply

def read_rows(m, c, pg, frames):
    reply = GXReplyData(); first = True
    for f in frames:
        raw = exchange(m, f)
        if not raw: raise TimeoutError("no reply")
        if first: reply.clear(); first = False
        c.getData(GXByteBuffer(raw), reply)
        while reply.isMoreData():
            raw = exchange(m, c.receiverReady(reply))
            if not raw: raise TimeoutError("no reply to receiver ready")
            c.getData(GXByteBuffer(raw), reply)
    c.updateValue(pg, 2, reply.value)
    return list(pg.buffer)

def associate(m, c):
    try: return _associate(m, c)
    except Exception as e: return False, type(e).__name__ + ": " + str(e).strip().replace("\n", " ")[:80]

def _associate(m, c):
    r = GXReplyData()
    raw = exchange(m, c.snrmRequest()); 
    if not raw: return False, "no UA"
    c.getData(GXByteBuffer(raw), r); c.parseUAResponse(r.data)
    reqs = c.aarqRequest()
    r = GXReplyData()
    for f in reqs:
        raw = exchange(m, f)
        if not raw: return False, "no AARE"
        c.getData(GXByteBuffer(raw), r)
        while r.isMoreData(): raw = exchange(m, c.receiverReady(r)); c.getData(GXByteBuffer(raw), r)
    try: c.parseAareResponse(r.data)
    except Exception as e: return False, "AARE: " + str(e)
    if c.authentication > Authentication.LOW:
        r = GXReplyData()
        for f in c.getApplicationAssociationRequest():
            raw = exchange(m, f)
            if not raw: return False, "no AARE phase 2"
            c.getData(GXByteBuffer(raw), r)
            while r.isMoreData(): raw = exchange(m, c.receiverReady(r)); c.getData(GXByteBuffer(raw), r)
        try: c.parseApplicationAssociationResponse(r.data)
        except Exception as e: return False, "phase 2: " + str(e)
    return True, ""

def release(m, c):
    try:
        for f in c.releaseRequest(): exchange(m, f, 1.0)
        raw = exchange(m, c.disconnectRequest(), 1.0)
    except Exception: pass

def mk(client_addr, auth, password=None, security=None, ic=1, akey=None, bkey=None):
    c = GXDLMSSecureClient(True, client_addr, SERVER, auth, password, InterfaceType.HDLC)
    c.maxInfoRX = c.maxInfoTX = 128
    if security is not None:
        c.ciphering.security = security
        c.ciphering.systemTitle = b"ABCDEFGH"
        c.ciphering.authenticationKey = akey or bytes(range(0xD0, 0xE0))
        c.ciphering.blockCipherKey = bkey or bytes(range(16))
        c.ciphering.invocationCounter = ic
    return c

def serial_state_file(): return os.path.join(tempfile.gettempdir(), "dlms_board_state.json")

def run_persist(port, path):
    """After a board reset: the register, the profile and the logical device name must be as saved before the reset."""
    st = json.load(open(path)); m = SerialMeter(port); time.sleep(1)
    c = mk(0x11, Authentication.LOW, b"Gurux"); ok, why = associate(m, c); check(ok, "association after the board reset (LOW)", why)
    reg = GXDLMSRegister("1.0.1.8.0.255"); read_attr(m, c, reg, 2); check(int(reg.value) >= st["energy"], "energy register kept across the reset", "%d before, %d after" % (st["energy"], int(reg.value)))
    pg = GXDLMSProfileGeneric("1.0.99.1.0.255"); read_attr(m, c, pg, 3); rows = read_rows(m, c, pg, c.read(pg, 2))
    check(len(rows) >= st["rows"], "load profile kept across the reset", "%d before, %d after" % (st["rows"], len(rows))); release(m, c)
    print("DLMS CHECK: %s (%d checks passed, %d failed)" % ("PASS" if failed == 0 else "FAIL", passed, failed)); return failed == 0

def run_provisioned(exe, flash):
    """The normal build (no demo keys): blank key page = only the public association; after tools/provision_keys.py the new keys work and the demo keys do not."""
    m = Meter(exe, flash, capture=900)
    c = mk(0x10, Authentication.NONE); ok, why = associate(m, c); check(ok, "provisioned build, blank key page: public association works", why)
    ldn = GXDLMSData("0.0.42.0.0.255"); read_attr(m, c, ldn, 2); release(m, c)
    c = mk(0x11, Authentication.LOW, b"Gurux"); ok, why = associate(m, c); check(not ok, "blank key page: LOW association with the demo password is refused", why)
    c = mk(0x11, Authentication.LOW, b""); ok, why = associate(m, c); check(not ok, "blank key page: LOW association with an empty password is refused", why)
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.AUTHENTICATION_ENCRYPTION, ic=10); ok, why = associate(m, c); check(not ok, "blank key page: HIGH association with the demo keys is refused", why)
    m.stop(); blank_err = m.boot.decode("ascii", "replace")
    tool = os.path.join(HERE, "..", "tools", "provision_keys.py")
    bk, ak = bytes(range(0x30, 0x40)), bytes(range(0x80, 0x90))
    subprocess.check_call([sys.executable, tool, "--image", flash, "--block", bk.hex(), "--auth", ak.hex(), "--secret", "Zx9!meter"])
    rc = subprocess.run([sys.executable, tool, "--image", flash, "--block", bk.hex(), "--auth", ak.hex(), "--secret", "again"], capture_output=True)
    check(rc.returncode != 0, "the tool refuses to write over a key page that is not blank")
    m = Meter(exe, flash, capture=900)
    c = mk(0x11, Authentication.LOW, b"Zx9!meter"); ok, why = associate(m, c); check(ok, "provisioned key page: LOW association with the provisioned password works", why); release(m, c)
    c = mk(0x11, Authentication.LOW, b"Gurux"); ok, why = associate(m, c); check(not ok, "provisioned key page: the demo password is refused", why)
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.AUTHENTICATION_ENCRYPTION, ic=20, akey=ak, bkey=bk); ok, why = associate(m, c); check(ok, "provisioned key page: HIGH GMAC with the provisioned keys works", why)
    if ok:
        ldn = GXDLMSData("0.0.42.0.0.255"); read_attr(m, c, ldn, 2); check(str(ldn.value).endswith("123456") or bytes(ldn.value).endswith(b"123456"), "provisioned keys: encrypted read works")
    release(m, c)
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.AUTHENTICATION_ENCRYPTION, ic=30); ok, why = associate(m, c); check(not ok, "provisioned key page: HIGH GMAC with the demo keys is refused", why)
    m.stop()
    check("keys blank" in blank_err, "blank key page prints the console line 'keys blank: LOW and HIGH associations are off'", blank_err.strip()[:70])
    check("keys blank" not in m.boot.decode("ascii", "replace"), "provisioned key page prints no such line")

def run(exe, flash, workdir, serial=None, wait=30, persist=None):
    exe = os.path.abspath(exe)
    # --- first start: 24 prefilled rows so a profile read needs several HDLC frames
    if persist:
        return run_persist(serial, persist)
    if serial:
        m = SerialMeter(serial)
        c0 = mk(0x11, Authentication.LOW, b"Gurux"); ok0, why0 = associate(m, c0)       # a board starts at a fixed date: set the Mac's time first
        import datetime
        if ok0:
            ck = GXDLMSClock("0.0.1.0.0.255"); ck.time = GXDateTime(datetime.datetime.fromtimestamp(time.time(), datetime.timezone.utc)); r0 = GXReplyData()
            for f in c0.write(ck, 2): c0.getData(GXByteBuffer(exchange(m, f)), r0)
            release(m, c0)
        else: print("could not set the clock:", why0)
        print("waiting %d s for the load profile to fill" % wait, flush=True); time.sleep(wait)
    else:
        m = Meter(exe, flash, prefill=24)
    t_start = time.time()
    # 1. no authentication
    c = mk(0x10, Authentication.NONE)
    ok, why = associate(m, c); check(ok, "association, no authentication (client 0x10)", why)
    ldn = GXDLMSData("0.0.42.0.0.255"); read_attr(m, c, ldn, 2)
    v = ldn.value if isinstance(ldn.value, (str, bytes, bytearray)) else str(ldn.value)
    if isinstance(v, (bytes, bytearray)): v = v.decode("ascii", "replace")
    check(str(v).startswith("MTR") and str(v).endswith("123456"), "logical device name read", v)
    clk = GXDLMSClock("0.0.1.0.0.255"); read_attr(m, c, clk, 2)
    now = time.time(); dt = clk.time.value.timestamp() if hasattr(clk.time, "value") else clk.time.timestamp()
    check(abs(dt - now) < 5, "clock matches the Mac within 5 s", "%.2f s" % (dt - now))
    for what, o, i in (("the energy register", GXDLMSRegister("1.0.1.8.0.255"), 2), ("the load profile", GXDLMSProfileGeneric("1.0.99.1.0.255"), 2), ("the security setup", GXDLMSData("0.0.43.0.2.255"), 2)):
        ok, why = try_read(m, c, o, i); check(not ok, "public client cannot read %s" % what, why)
    check_no_secrets(m, c, "public")
    # no-auth association must not be allowed to write
    import datetime
    clk.time = GXDateTime(datetime.datetime.fromtimestamp(time.time() + 7200, datetime.timezone.utc)); r = GXReplyData(); denied = False
    try:
        raw = exchange(m, c.write(clk, 2)[0]); c.getData(GXByteBuffer(raw), r)
    except Exception as ex:
        denied = True; why = str(ex)[:60]
    read_attr(m, c, clk, 2); moved = abs(clk.time.value.timestamp() - time.time()) > 3600
    check(not moved, "write without authentication does not change the clock", "denied by the server" if denied else "server error code %s" % r.error)
    release(m, c)
    # 2. wrong password, then right password
    c = mk(0x11, Authentication.LOW, b"wrong"); ok, why = associate(m, c); check(not ok, "low authentication with a wrong password is refused", why)
    c = mk(0x11, Authentication.LOW, b"Gurux"); ok, why = associate(m, c); check(ok, "association, low authentication", why)
    reg = GXDLMSRegister("1.0.1.8.0.255"); read_attr(m, c, reg, 2); e1 = int(reg.value); t1 = time.time()
    time.sleep(3.2); read_attr(m, c, reg, 2); e2 = int(reg.value); t2 = time.time()
    check(2 <= e2 - e1 <= 5, "energy register grows 1 Wh a second at 3600 W", "%d to %d in %.1f s" % (e1, e2, t2 - t1))
    read_attr(m, c, reg, 3); check(reg.unit is not None and float(reg.scaler) == 1.0, "register scaler 10^0 and unit read", "unit %s scaler %s" % (reg.unit, reg.scaler))
    time.sleep(2.2)
    pg = GXDLMSProfileGeneric("1.0.99.1.0.255"); read_attr(m, c, pg, 3)      # capture objects
    check(len(pg.captureObjects) == 2, "profile capture objects read (clock, energy)", len(pg.captureObjects))
    check_no_secrets(m, c, "LOW")
    rows = read_rows(m, c, pg, c.read(pg, 2))
    n = len(rows); times = [r[0].value.timestamp() if hasattr(r[0], "value") else r[0].timestamp() for r in rows]; en = [int(r[1]) for r in rows]
    check(n >= 24, "load profile, whole, many HDLC frames", "%d rows" % n)
    check(all(b >= a for a, b in zip(times, times[1:])), "profile times never go back")
    check(all(b >= a for a, b in zip(en, en[1:])), "profile energy never goes down", "%d to %d Wh" % (en[0], en[-1]))
    check(any(abs(times[i + 1] - times[i] - 1) < 1.01 for i in range(len(times) - 1)), "profile period 1 s as configured")
    rows2 = read_rows(m, c, pg, c.readRowsByEntry(pg, 3, 3))      # first entry 3, count 3
    check(len(rows2) == 3 and [int(r[1]) for r in rows2] == en[2:5] and [r[0].value.timestamp() for r in rows2] == times[2:5], "profile by entry (from 3, count 3) returns rows 3 to 5 of the whole read", len(rows2))
    # clock write
    new = time.time() + 3600; gt = GXDateTime(); import datetime
    gt = GXDateTime(datetime.datetime.fromtimestamp(new, datetime.timezone.utc)); clk = GXDLMSClock("0.0.1.0.0.255"); clk.time = gt
    raw = None; r = GXReplyData()
    try:
        for f in c.write(clk, 2):
            raw = exchange(m, f); c.getData(GXByteBuffer(raw), r)
        read_attr(m, c, clk, 2); d2 = clk.time.value.timestamp() - time.time()
        check(3590 < d2 < 3610, "clock write moves the RTC (+3600 s)", "%.1f s" % d2)
        gt = GXDateTime(datetime.datetime.fromtimestamp(time.time() - 0, datetime.timezone.utc)); clk.time = gt; r = GXReplyData()
        for f in c.write(clk, 2): raw = exchange(m, f); c.getData(GXByteBuffer(raw), r)
        read_attr(m, c, clk, 2); check(abs(clk.time.value.timestamp() - time.time()) < 5, "clock write back", "")
    except Exception as ex:
        check(False, "clock write", repr(ex)[:80])
    release(m, c)
    # 3. high authentication, GMAC, authenticated and encrypted
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.AUTHENTICATION_ENCRYPTION, ic=100)
    ok, why = associate(m, c); check(ok, "association, GMAC, authenticated and encrypted (client 1)", why)
    e_enc = e2
    if ok:
        ldn = GXDLMSData("0.0.42.0.0.255"); read_attr(m, c, ldn, 2)
        v = ldn.value.decode() if isinstance(ldn.value, (bytes, bytearray)) else str(ldn.value)
        check(v.endswith("123456"), "encrypted read of the logical device name", v)
        check_no_secrets(m, c, "HIGH")
        reg = GXDLMSRegister("1.0.1.8.0.255"); read_attr(m, c, reg, 2); e_enc = int(reg.value); check(e_enc >= e2, "encrypted read of the energy register", e_enc)
        pg = GXDLMSProfileGeneric("1.0.99.1.0.255"); read_attr(m, c, pg, 3); rows = read_rows(m, c, pg, c.read(pg, 2))
        check(len(rows) >= 24, "encrypted load profile read", "%d rows" % len(rows))
    release(m, c)
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.AUTHENTICATION_ENCRYPTION, ic=200, akey=bytes(16))
    ok, why = associate(m, c); check(not ok, "GMAC with a wrong authentication key is refused", why)
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.AUTHENTICATION_ENCRYPTION, ic=300, bkey=bytes(16))
    ok, why = associate(m, c); check(not ok, "GMAC with a wrong block cipher key is refused", why)
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.NONE, ic=1)
    ok, why = associate(m, c); check(not ok, "GMAC association without encryption is refused by the security policy", why)
    stats1 = m.stop(); print("meter:", stats1)
    if serial:
        json.dump({"energy": e_enc, "rows": len(rows), "ldn": str(v)}, open(serial_state_file(), "w")); print("state saved to", serial_state_file())
        print("DLMS CHECK: %s (%d checks passed, %d failed)" % ("PASS" if failed == 0 else "FAIL", passed, failed)); return failed == 0
    # 4. restart: register, profile and invocation counter survive
    m = Meter(exe, flash, prefill=0)
    c = mk(0x11, Authentication.LOW, b"Gurux"); ok, why = associate(m, c); check(ok, "association after a restart (LOW: the register and the profile need it)", why)
    reg = GXDLMSRegister("1.0.1.8.0.255"); read_attr(m, c, reg, 2); e3 = int(reg.value)
    check(e3 >= e_enc, "energy register kept across the restart", "%d before, %d after" % (e_enc, e3))
    pg = GXDLMSProfileGeneric("1.0.99.1.0.255"); read_attr(m, c, pg, 3); rows = read_rows(m, c, pg, c.read(pg, 2))
    check(len(rows) >= 24, "load profile kept across the restart", "%d rows" % len(rows)); release(m, c)
    c = mk(0x01, Authentication.HIGH_GMAC, None, Security.AUTHENTICATION_ENCRYPTION, ic=1000)
    ok, why = associate(m, c); check(ok, "GMAC association after the restart", why)
    release(m, c)
    stats2 = m.stop(); print("meter:", stats2)
    run_provisioned(exe.replace("meter_host_demo", "meter_host"), os.path.join(workdir, "prov.img"))
    def field(line, key): return int(line.split(key + "=")[1].split()[0])
    check(field(stats2, "ic") > field(stats1, "ic"), "server invocation counter moved forward across the restart, never back",
          "%d then %d" % (field(stats1, "ic"), field(stats2, "ic")))
    print("DLMS CHECK: %s (%d checks passed, %d failed)" % ("PASS" if failed == 0 else "FAIL", passed, failed))
    return failed == 0

if __name__ == "__main__":
    signal.alarm(400)   # a stuck exchange ends the run instead of hanging it
    ap = argparse.ArgumentParser(); ap.add_argument("--exe", default=os.path.join(HERE, "..", "out", "host", "meter_host_demo"))
    ap.add_argument("--serial", help="a board: the serial port, 9600 8N1 (the native meter is not started)"); ap.add_argument("--wait", type=int, default=30, help="seconds to let the board's profile fill (serial)")
    ap.add_argument("--persist", help="serial, after a board reset: the state file the first run printed"); a = ap.parse_args()
    with tempfile.TemporaryDirectory() as d:
        sys.exit(0 if run(a.exe, os.path.join(d, "flash.img"), d, a.serial, a.wait, a.persist) else 1)
