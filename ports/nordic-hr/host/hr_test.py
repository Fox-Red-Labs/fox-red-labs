#!/usr/bin/env python3
"""Check the FRL HR image from a Mac with bleak: find it by name, list the services, subscribe to heart rate and battery,
and check that eight seconds of notifications behave like Zephyr's peripheral_hr (heart rate +1 a second from 90 and wrapping at 160,
battery -1 a second, measurement flags 0x06, body sensor location 1). Prints one PASS or FAIL line per check and a JSON line.
  python3 host/hr_test.py [seconds]"""
import asyncio, json, sys, time
from bleak import BleakScanner, BleakClient

HRS = "0000180d-0000-1000-8000-00805f9b34fb"
HRM = "00002a37-0000-1000-8000-00805f9b34fb"
BSL = "00002a38-0000-1000-8000-00805f9b34fb"
BAT = "00002a19-0000-1000-8000-00805f9b34fb"

async def main(secs):
    res = []
    def check(name, ok, detail): res.append({"check": name, "pass": bool(ok), "detail": detail}); print(f"{'PASS' if ok else 'FAIL'} {name}: {detail}", flush=True)
    t0 = time.time()
    dev = await BleakScanner.find_device_by_name("FRL HR", timeout=15)
    check("advertises as FRL HR", dev is not None, f"found after {time.time()-t0:.2f} s")
    if dev is None: return res
    hrm, bat = [], []
    async with BleakClient(dev, timeout=20) as c:
        uu = {s.uuid for s in c.services}
        check("heart rate and battery services listed", HRS in uu and "0000180f-0000-1000-8000-00805f9b34fb" in uu, f"{len(uu)} services")
        loc = await c.read_gatt_char(BSL)
        check("body sensor location reads 1", list(loc) == [1], f"read {list(loc)}")
        await c.start_notify(HRM, lambda _, d: hrm.append((time.time(), bytes(d))))
        await c.start_notify(BAT, lambda _, d: bat.append((time.time(), bytes(d))))
        await asyncio.sleep(secs)
    h = [d[1] for _, d in hrm]; b = [d[0] for _, d in bat]
    check("heart rate notifications arrive about once a second", secs - 2 <= len(h) <= secs + 1, f"{len(h)} in {secs} s")
    check("flags byte is 0x06", all(d[0] == 6 and len(d) == 2 for d in (x for _, x in hrm)) and len(h) > 0, f"{[x.hex() for _, x in hrm[:3]]}")
    steps = [(h[i+1] - h[i]) % 70 for i in range(len(h) - 1)]
    check("heart rate rises by 1 each notification", len(steps) > 0 and all(s == 1 for s in steps), f"values {h}")
    check("heart rate stays in 90 to 159", all(90 <= v <= 159 for v in h) and len(h) > 0, f"min {min(h) if h else None} max {max(h) if h else None}")
    dst = [(b[i] - b[i+1]) % 100 for i in range(len(b) - 1)]
    check("battery counts down by 1", len(dst) > 0 and all(s == 1 for s in dst), f"values {b}")
    if len(hrm) > 2:
        gaps = [hrm[i+1][0] - hrm[i][0] for i in range(len(hrm) - 1)]
        print(f"INFO notification gap median {sorted(gaps)[len(gaps)//2]*1000:.0f} ms", flush=True)
    return res

res = asyncio.run(main(int(sys.argv[1]) if len(sys.argv) > 1 else 8))
print(json.dumps({"passed": sum(r["pass"] for r in res), "total": len(res)}))
sys.exit(0 if res and all(r["pass"] for r in res) else 1)
