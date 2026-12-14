#!/usr/bin/env python3
"""Check ST's BLE_HeartRate running on a TI LaunchPad, from a Mac with bleak. Find "HRSTM", check the service table, read the body sensor location (2A38,
ST: HAND, 04 in the Bluetooth SIG table), subscribe to the measurement (2A37) and check eight seconds of notifications against the Bluetooth Heart Rate Measurement format and
ST's application: 7 bytes, flags 0x1F (16-bit value, sensor contact present and supported, energy expended and RR interval present), heart rate 65 to 72,
energy expended rising by 5 a second, one RR interval 0x0400, one notification a second. Then write 01 to the control point (2A39): ST's application
resets the energy expended, so the next notification carries 0 and the one after 5. Three runs by default; with --console the board's memory lines are logged.
  ~/.venvs/ble/bin/python host/hr_test.py [--console /dev/cu.usbmodem<serial>1] [--runs 3] [--log run.log]"""
import argparse, asyncio, json, re, struct, sys, threading, time
from bleak import BleakScanner, BleakClient

HRS = "0000180d-0000-1000-8000-00805f9b34fb"
HRM = "00002a37-0000-1000-8000-00805f9b34fb"
BSL = "00002a38-0000-1000-8000-00805f9b34fb"
CP = "00002a39-0000-1000-8000-00805f9b34fb"
T0 = time.time()
lines, lock = [], threading.Lock()
logf = None


def out(s):
    print(s, flush=True)
    if logf: logf.write(s + "\n"); logf.flush()


def console_reader(port, stop):
    import serial
    p = serial.Serial(port, 115200, timeout=0.2)
    buf = b""
    while not stop.is_set():
        d = p.read(256)
        if not d: continue
        buf += d
        while b"\n" in buf:
            ln, buf = buf.split(b"\n", 1)
            t = re.sub(r"\[[0-9;]*[A-Za-z]", "", ln.decode("ascii", "replace").replace("\x1b", "")).strip()
            if t:
                with lock: lines.append((time.time() - T0, t))
    p.close()


async def one(run):
    res = []

    def check(name, ok, detail):
        res.append({"run": run, "check": name, "pass": bool(ok), "detail": detail})
        out(f"{'PASS' if ok else 'FAIL'} run {run} {name}: {detail}")

    t0 = time.time(); found = {}

    def cb(d, adv):
        if (adv.local_name or "") == "HRSTM" and "dev" not in found: found["dev"] = d
    async with BleakScanner(cb):
        while "dev" not in found and time.time() - t0 < 20: await asyncio.sleep(0.1)
    check("advertises as HRSTM", "dev" in found, f"found after {time.time()-t0:.2f} s")
    if "dev" not in found: return res
    async with BleakClient(found["dev"], timeout=25) as c:
        svc = {s.uuid: s for s in c.services}
        check("heart rate service 180D listed", HRS in svc, [u[4:8] for u in svc if u.endswith("-0000-1000-8000-00805f9b34fb")])
        ch = {x.uuid: x for x in svc[HRS].characteristics} if HRS in svc else {}
        check("2A37 notify, 2A38 read, 2A39 write", set(ch) >= {HRM, BSL, CP} and "notify" in ch[HRM].properties and "read" in ch[BSL].properties and "write" in ch[CP].properties,
              {u[4:8]: sorted(x.properties) for u, x in ch.items()})
        loc = await c.read_gatt_char(BSL)
        check("body sensor location reads 04 (hand, Bluetooth SIG value; ST: HRS_BODY_SENSOR_LOCATION_HAND)", bytes(loc) == b"\x04", bytes(loc).hex())
        got = []
        await c.start_notify(HRM, lambda _, d: got.append((time.time(), bytes(d))))
        await asyncio.sleep(8.5)
        n = len(got)
        check("about one notification a second (8 to 9 in 8.5 s)", 8 <= n <= 9, f"{n}")
        gaps = [got[i + 1][0] - got[i][0] for i in range(n - 1)]
        check("interval 1.0 s within 0.1 s (mean)", n > 2 and abs(sum(gaps) / len(gaps) - 1.0) < 0.1, f"mean {sum(gaps)/len(gaps):.3f} s, min {min(gaps):.3f}, max {max(gaps):.3f}" if gaps else "no gaps")
        parsed = []
        for _, d in got:
            if len(d) == 7:
                f, hr, ee, rr = struct.unpack("<BHHH", d); parsed.append((f, hr, ee, rr))
        check("every notification is 7 bytes", len(parsed) == n and n > 0, [d.hex() for _, d in got[:3]])
        check("flags 0x1F in every notification", parsed and all(p[0] == 0x1F for p in parsed), sorted({hex(p[0]) for p in parsed}))
        check("heart rate between 65 and 72", parsed and all(65 <= p[1] <= 72 for p in parsed), [p[1] for p in parsed])
        check("energy expended rises by 5 each second", len(parsed) > 2 and all(parsed[i + 1][2] - parsed[i][2] == 5 for i in range(len(parsed) - 1)), [p[2] for p in parsed])
        check("one RR interval of 0x0400", parsed and all(p[3] == 0x0400 for p in parsed), sorted({hex(p[3]) for p in parsed}))
        before = len(got)
        await c.write_gatt_char(CP, b"\x01", response=True)
        t_w = time.time()
        while len(got) < before + 3 and time.time() - t_w < 6: await asyncio.sleep(0.1)
        ees = [struct.unpack("<BHHH", d)[2] for _, d in got[before:before + 3] if len(d) == 7]
        check("control point 01 resets the energy expended (0 then 5)", len(ees) >= 2 and ees[0] == 0 and ees[1] == 5, ees)
        await c.stop_notify(HRM)
    return res


async def main(a):
    global logf
    logf = open(a.log, "w") if a.log else None
    stop = threading.Event()
    if a.console:
        threading.Thread(target=console_reader, args=(a.console, stop), daemon=True).start(); await asyncio.sleep(1.0)
    allr = []
    for r in range(1, a.runs + 1):
        try: allr += await one(r)
        except Exception as e:
            out(f"FAIL run {r} exception: {type(e).__name__} {e}"); allr.append({"run": r, "check": "exception", "pass": False, "detail": repr(e)})
        await asyncio.sleep(3)
    stop.set()
    if a.log and a.console:
        with open(a.log + ".console", "w") as cf, lock:
            for t, l in lines: cf.write(f"{t:8.2f} {l}\n")
    out(json.dumps({"passed": sum(x["pass"] for x in allr), "total": len(allr)}))
    return allr


ap = argparse.ArgumentParser()
ap.add_argument("--runs", type=int, default=3); ap.add_argument("--console"); ap.add_argument("--log")
res = asyncio.run(main(ap.parse_args()))
sys.exit(0 if res and all(r["pass"] for r in res) else 1)
