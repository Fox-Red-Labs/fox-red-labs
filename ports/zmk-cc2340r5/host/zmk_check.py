#!/usr/bin/env python3
"""Find the ZMK board over Bluetooth LE from the Mac, list its GATT services, read Battery and Device Information.
   python3 zmk_check.py scan [seconds]      first advertisement of a device named "FRL ZMK" and its address
   python3 zmk_check.py gatt                connect, list services, read battery level and Device Information
macOS hides the HID service (0x1812) from apps, so the report map is read by the system, not here.
"""
import asyncio, sys, time
from bleak import BleakScanner, BleakClient

NAME = "FRL ZMK"
BAT = "00002a19-0000-1000-8000-00805f9b34fb"
DIS = {"2a29": "manufacturer", "2a24": "model", "2a50": "pnp id"}


async def find(timeout):
    t0 = time.monotonic()
    found = asyncio.Event()
    box = {}

    def cb(dev, adv):
        if (adv.local_name or dev.name) == NAME and not found.is_set():
            box["dev"], box["adv"], box["t"] = dev, adv, time.monotonic() - t0
            found.set()

    async with BleakScanner(cb):
        try:
            await asyncio.wait_for(found.wait(), timeout)
        except asyncio.TimeoutError:
            return None
    return box


async def scan(sec):
    b = await find(sec)
    if not b:
        print(f"SCAN: no device named {NAME!r} in {sec} s")
        return 1
    a = b["adv"]
    print(f"SCAN: found {b['dev'].address} rssi {a.rssi} after {b['t']:.2f} s; services {a.service_uuids}")
    return 0


async def gatt():
    b = await find(20)
    if not b:
        print("GATT: not found")
        return 1
    t0 = time.monotonic()
    async with BleakClient(b["dev"], timeout=20) as c:
        print(f"GATT: connected in {time.monotonic() - t0:.2f} s")
        for s in c.services:
            print("  service", s.uuid, s.description)
            for ch in s.characteristics:
                print("    char", ch.uuid, ch.properties)
        ok = 0
        try:
            lvl = await c.read_gatt_char(BAT)
            print("  battery level", lvl[0])
            ok += 1
        except Exception as e:
            print("  battery read failed:", e)
        for ch in c.services.characteristics.values():
            if ch.uuid[4:8] in DIS:
                try:
                    v = await c.read_gatt_char(ch)
                    print("  ", DIS[ch.uuid[4:8]], bytes(v).hex() if ch.uuid[4:8] == "2a50" else bytes(v).decode(errors="replace"))
                    ok += 1
                except Exception as e:
                    print("  read failed", ch.uuid, e)
    print(f"GATT: {ok} reads ok")
    return 0 if ok else 2


if __name__ == "__main__":
    mode = sys.argv[1] if len(sys.argv) > 1 else "scan"
    sys.exit(asyncio.run(scan(float(sys.argv[2]) if len(sys.argv) > 2 else 20) if mode == "scan" else gatt()))
