#!/usr/bin/env python3
"""Scan from the Mac for the Zephyr sample's advertisements and log name, signal level and interval.

  python3 ble_scan.py --seconds 60 [--name "Zephyr Peripheral"] [--log FILE]

Scans with the allow-duplicates option (bleak on macOS otherwise reports a device about once in 5 s). Callbacks
less than 20 ms apart count as one advertising event (the advertisement and its scan response arrive together). Addresses are masked to the last two bytes. One scan, no
connection, no loop.
"""
import argparse, asyncio, statistics, time
from bleak import BleakScanner


def allow_duplicates():
    from CoreBluetooth import CBUUID, CBCentralManagerScanOptionAllowDuplicatesKey
    from Foundation import NSArray
    from bleak.backends.corebluetooth.CentralManagerDelegate import CentralManagerDelegate

    async def start_scan(self, service_uuids):
        u = NSArray.arrayWithArray_([CBUUID.UUIDWithString_(x) for x in service_uuids]) if service_uuids else None
        self.central_manager.scanForPeripheralsWithServices_options_(u, {CBCentralManagerScanOptionAllowDuplicatesKey: True})
    CentralManagerDelegate.start_scan = start_scan


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=float, default=60)
    ap.add_argument("--name", default="Zephyr Peripheral")
    ap.add_argument("--log", default=None)
    a = ap.parse_args()
    allow_duplicates()
    out = open(a.log, "w") if a.log else None
    def say(s=""):
        print(s, flush=True)
        if out: out.write(s + "\n"); out.flush()
    hits = []
    t0 = time.time()

    def cb(dev, adv):
        name = adv.local_name or dev.name or ""
        if a.name.lower() in name.lower():
            hits.append((time.time() - t0, name, adv.rssi, "..." + dev.address.replace("-", ":")[-5:],
                         sorted(str(u)[4:8] for u in adv.service_uuids), adv.manufacturer_data and list(adv.manufacturer_data)))
    async with BleakScanner(cb):
        await asyncio.sleep(a.seconds)
    say(f"scan {a.seconds:.0f} s, name contains {a.name!r}; callbacks {len(hits)}")
    for t, n, r, ad, u, m in hits[:40]:
        say(f"  t={t:6.2f} s  name={n!r}  rssi={r} dBm  addr={ad}  uuid16={u}")
    if len(hits) > 40: say(f"  ... {len(hits) - 40} more callbacks not listed")
    ev, last = [], None
    for h in hits:
        if last is None or h[0] - last > 0.02: ev.append(h[0])
        last = h[0]
    say(f"advertising events heard (callbacks within 20 ms count once): {len(ev)}")
    if hits:
        rs = [h[2] for h in hits]
        say(f"signal level: min {min(rs)} dBm, median {statistics.median(rs):.0f} dBm, max {max(rs)} dBm")
        say(f"names seen: {sorted(set(h[1] for h in hits))}; addresses seen: {sorted(set(h[3] for h in hits))}")
    if len(ev) > 1:
        gaps = [b - a_ for a_, b in zip(ev, ev[1:])]
        say(f"gap between heard events: min {min(gaps)*1000:.0f} ms, median {statistics.median(gaps)*1000:.0f} ms, max {max(gaps)*1000:.0f} ms")
        sm = sorted(gaps)[:5]
        say("five smallest gaps (ms): " + ", ".join(f"{g*1000:.0f}" for g in sm) + "  (the Mac hears only some events, so a gap is one or more intervals; the smallest gaps bound the set interval from above)")

asyncio.run(main())
