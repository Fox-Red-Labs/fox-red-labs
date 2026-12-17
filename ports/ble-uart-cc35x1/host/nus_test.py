#!/usr/bin/env python3
"""Nordic UART Service loopback test with bleak: find the board, connect, loop blocks of random bytes through it
(written to RX, echoed on TX), compare CRC32, measure round-trip latency and throughput.
Usage: nus_test.py [--name "FRL NUS CC35X1"] [--blocks 200] [--block 1024] [--pings 100] [--console /dev/cu.usbmodem<serial>1 --console-log FILE]
Prints PASS lines and a summary; exit code 0 only if every check passed."""
import argparse, asyncio, os, statistics, sys, threading, time, zlib

from bleak import BleakClient, BleakScanner

NUS = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"   # central writes here
TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"   # board notifies here


def console_reader(port, path, stop):
    import serial
    s = serial.Serial(port, 115200, timeout=0.2)
    with open(path, "wb") as f:
        while not stop.is_set():
            d = s.read(4096)
            if d:
                f.write(d); f.flush()
    s.close()


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default="FRL NUS CC35X1")
    ap.add_argument("--blocks", type=int, default=200)
    ap.add_argument("--block", type=int, default=1024)
    ap.add_argument("--pings", type=int, default=100)
    ap.add_argument("--console")
    ap.add_argument("--console-log")
    a = ap.parse_args()
    stop = threading.Event()
    if a.console:
        threading.Thread(target=console_reader, args=(a.console, a.console_log, stop), daemon=True).start()
        time.sleep(0.5)
    t0 = time.monotonic()
    dev = await BleakScanner.find_device_by_filter(
        lambda d, adv: (adv.local_name == a.name) or (NUS in [u.lower() for u in adv.service_uuids]), timeout=20)
    if not dev:
        print("FAIL: device not found"); stop.set(); return 1
    t_found = time.monotonic()
    print(f"found {dev.name} after {t_found - t0:.2f} s of scanning")
    rxbuf = bytearray(); ev = asyncio.Event()

    def on_tx(_, data):
        rxbuf.extend(data); ev.set()

    t1 = time.monotonic()
    async with BleakClient(dev) as c:
        await c.start_notify(TX, on_tx)
        t_conn = time.monotonic() - t1
        mtu = c.mtu_size
        chunk = max(20, min(mtu - 3, 244))
        print(f"connected + notifications on in {t_conn:.3f} s; ATT MTU {mtu}, write chunk {chunk}")
        fails = 0

        async def roundtrip(payload, timeout=10.0):
            rxbuf.clear(); ev.clear()
            for i in range(0, len(payload), chunk):
                await c.write_gatt_char(RX, payload[i:i + chunk], response=False)
            end = time.monotonic() + timeout
            while len(rxbuf) < len(payload):
                left = end - time.monotonic()
                if left <= 0:
                    return None
                ev.clear()
                try:
                    await asyncio.wait_for(ev.wait(), left)
                except asyncio.TimeoutError:
                    return None
            return bytes(rxbuf[:len(payload)])

        # latency: small payloads
        lat = []; ping_ok = 0
        for i in range(a.pings):
            p = os.urandom(20)
            t = time.monotonic()
            r = await roundtrip(p, 5.0)
            dt = (time.monotonic() - t) * 1000
            if r == p:
                ping_ok += 1; lat.append(dt)
        print(f"PING {ping_ok}/{a.pings} pass" + (f"; round trip median {statistics.median(lat):.1f} ms, "
              f"p95 {sorted(lat)[int(len(lat) * .95) - 1]:.1f} ms, min {min(lat):.1f}, max {max(lat):.1f}" if lat else ""))
        fails += a.pings - ping_ok
        # throughput: blocks
        ok = 0; tstart = time.monotonic(); moved = 0
        for i in range(a.blocks):
            p = os.urandom(a.block)
            r = await roundtrip(p, 10.0)
            if r is not None and zlib.crc32(r) == zlib.crc32(p) and r == p:
                ok += 1; moved += len(p)
            else:
                fails += 1
                print(f"FAIL block {i}: got {None if r is None else len(r)} bytes, rx buffer {len(rxbuf)}")
        el = time.monotonic() - tstart
        print(f"BLOCKS {ok}/{a.blocks} pass (CRC32 compare of {a.block}-byte blocks)")
        if moved:
            print(f"throughput {moved / el / 1000:.2f} kB/s each way, {2 * moved * 8 / el / 1000:.1f} kbit/s counting both directions "
                  f"({moved} bytes echoed in {el:.2f} s; 1 kB = 1000 B here)")
        await c.stop_notify(TX)
    stop.set(); time.sleep(0.3)
    print(f"RESULT {'PASS' if fails == 0 else 'FAIL'} ping {ping_ok}/{a.pings} blocks {ok}/{a.blocks} mtu {mtu} connect_s {t_conn:.3f}")
    return 0 if fails == 0 else 1


sys.exit(asyncio.run(main()))
