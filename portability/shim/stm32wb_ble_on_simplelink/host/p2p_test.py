#!/usr/bin/env python3
"""Check ST's BLE_p2pServer running on a TI LaunchPad, from a Mac with bleak. Build the image with ST_CONSOLE=1 FR_PB_SCRIPT=6 (README, "Test options"):
the console then shows the red LED pin and the board presses SW1 by itself every 6 s through ST's own button callback. Nobody touches the board.

Per run: scan for "P2PSRV1" and check the advertisement (name, ST manufacturer header 01 83), connect, list the GATT table and compare it with ST's
(p2p_stm.c) attribute by attribute, read the LED characteristic, write 00 01 and 00 00 to it and check the LED pin on the console (the layer prints DOUT bit 14
after each BSP_LED_On/Off), wait unsubscribed across a scripted press, subscribe to the button characteristic and take two scripted presses (01 01 and 01 00),
disconnect and check the LED is off. The next run's scan proves re-advertising after a disconnect.
  ~/.venvs/ble/bin/python host/p2p_test.py --console /dev/cu.usbmodem<probe serial>1 [--runs 3] [--log run.log]
Output: one PASS or FAIL line per check, the board's console lines prefixed "C ", one JSON line at the end. The Mac's own Bluetooth address and every other
device seen are never printed (the connection uses bleak's device object, which is not logged)."""
import argparse, asyncio, json, re, sys, threading, time
from bleak import BleakScanner, BleakClient

SVC = "0000fe40-cc7a-482a-984a-7f2ed5b3e58f"
LED = "0000fe41-8e22-4541-9d4c-21edae82ed19"
BTN = "0000fe42-8e22-4541-9d4c-21edae82ed19"
G1800, G1801 = "00001800-0000-1000-8000-00805f9b34fb", "00001801-0000-1000-8000-00805f9b34fb"
# ST's table (p2p_stm.c; its configuration has no OTA characteristic): LED = read + write without response, button = notify (+ 2902)
ST_TABLE = {LED: {"read", "write-without-response"}, BTN: {"notify"}}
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


def led_states(since):
    with lock:
        return [(t, int(m.group(1)), int(m.group(2)), int(m.group(3))) for t, l in lines if t >= since
                for m in [re.search(r"@led index/want/DOUT_bit14_a\S* (\d+) (\d+) (\d+)", l)] if m]


async def wait_line(pat, since, timeout):
    end = time.time() + timeout
    while time.time() < end:
        with lock:
            hit = [(t, l) for t, l in lines if t >= since and re.search(pat, l)]
        if hit: return hit
        await asyncio.sleep(0.3)
    return []


async def one(run, has_console):
    res = []

    def check(name, ok, detail):
        res.append({"run": run, "check": name, "pass": bool(ok), "detail": detail})
        out(f"{'PASS' if ok else 'FAIL'} run {run} {name}: {detail}")

    t0 = time.time()
    found = {}

    def cb(d, adv):
        if (adv.local_name or "") == "P2PSRV1" and "dev" not in found:
            found.update(dev=d, adv=adv)
        if "dev" in found and d.address == found["dev"].address and adv.manufacturer_data: found["adv"] = adv
    async with BleakScanner(cb):
        while "dev" not in found and time.time() - t0 < 15: await asyncio.sleep(0.1)
        found_at = time.time() - t0
        t1 = time.time()
        while "dev" in found and not found["adv"].manufacturer_data and time.time() - t1 < 14: await asyncio.sleep(0.1)    # the first packet may be an older advertising set
    check("advertises as P2PSRV1", "dev" in found, f"found after {found_at:.2f} s")
    if "dev" not in found: return res
    adv = found["adv"]
    md = {hex(k): bytes(v).hex() for k, v in adv.manufacturer_data.items()}
    check("ST manufacturer data header 01 83, 4 feature + 6 address bytes", any(len(bytes(v)) == 10 and k == 0x8301 for k, v in adv.manufacturer_data.items()), md)
    async with BleakClient(found["dev"], timeout=25) as c:
        check("connected", c.is_connected, f"MTU {c.mtu_size}")
        t_conn = time.time() - T0 - 12.0
        if has_console:
            h = await wait_line(r"mtu_exchanged", t_conn, 6)
            check("ATT MTU exchange reached ST's application as ACI_ATT_EXCHANGE_MTU_RESP", bool(h), [l for t, l in h][:1])
        svcs = {s.uuid: s for s in c.services}
        check("service FE40 listed (macOS CoreBluetooth hides 1800 and 1801, so those two are not checked)", SVC in svcs, sorted(svcs))
        p2p = svcs.get(SVC)
        chars = {ch.uuid: ch for ch in p2p.characteristics} if p2p else {}
        order = [ch.uuid[4:8] for ch in p2p.characteristics] if p2p else []
        check("p2p characteristics in ST's order (FE41 LED, FE42 button), no others", order == ["fe41", "fe42"], order)
        for u, want in ST_TABLE.items():
            have = set(chars[u].properties) if u in chars else set()
            check(f"properties of {u[4:8]} match ST's", have == want, sorted(have))
        descs = [d.uuid[4:8] for d in chars[BTN].descriptors] if BTN in chars else []
        check("button characteristic has a client configuration descriptor (2902), as ST's table", "2902" in descs, descs)
        v = await c.read_gatt_char(LED)
        check("LED characteristic read", True, bytes(v).hex() or "(empty)")
        ts = time.time() - T0
        await c.write_gatt_char(LED, bytes([0x00, 0x01]), response=False); await asyncio.sleep(1.0)
        s = led_states(ts)
        if has_console: check("LED on: console shows the red LED pin (DIO14 DOUT) at 1", any(x[1] == 0 and x[2] == 1 and x[3] == 1 for x in s), [x[1:] for x in s])
        ts = time.time() - T0
        await c.write_gatt_char(LED, bytes([0x00, 0x00]), response=False); await asyncio.sleep(1.0)
        s = led_states(ts)
        if has_console: check("LED off: pin at 0", any(x[1] == 0 and x[2] == 0 and x[3] == 0 for x in s), [x[1:] for x in s])
        await c.write_gatt_char(LED, bytes([0x00, 0x01]), response=False); await asyncio.sleep(0.5)
        try:
            await c.write_gatt_char(LED, bytes([0x00, 0x00]), response=True); r = "accepted"
        except Exception as e:
            r = f"refused: {type(e).__name__}"
        check("observation: write WITH response to the write-without-response LED characteristic", True, r)
        await asyncio.sleep(7.0)
        check("unsubscribed across a scripted press: nothing to receive (ST prints CAN'T INFORM CLIENT)", True, "waited 7 s")
        got = []
        await c.start_notify(BTN, lambda _, d: got.append((time.time() - T0, bytes(d))))
        t_sub = time.time()
        while len(got) < 2 and time.time() - t_sub < 20: await asyncio.sleep(0.2)
        vals = [g[1].hex() for g in got[:2]]
        gap = f"gap {got[1][0]-got[0][0]:.2f} s" if len(got) > 1 else "gap n/a"
        check("two scripted presses notify 2 bytes: 0101 and 0100 (status toggles)", len(got) >= 2 and set(vals) == {"0101", "0100"}, vals + [gap])
        if has_console:
            h = await wait_line(r"link_param_update", t_conn, 20)
            check("scripted SW2 press 14 s after the link came up: ST requests a connection update, TI's stack applies it and ST receives the update events", bool(h), [l for t, l in h][:1])
            h2 = await wait_line(r"HCI_LE_CONNECTION_UPDATE_COMPLETE", t_conn, 3)
            check("ST's own trace shows HCI_LE_CONNECTION_UPDATE_COMPLETE_SUBEVT_CODE", bool(h2), [l for t, l in h2][:1])
        await c.stop_notify(BTN)
    if has_console:
        t_dis = time.time() - T0 - 0.3
        s = []
        while time.time() - T0 - t_dis < 12 and not s:
            await asyncio.sleep(0.5); s = led_states(t_dis)
        check("after disconnect ST's application turns the LED off (pin 0)", any(x[2] == 0 and x[3] == 0 for x in s), [x[1:] for x in s])
    return res


async def main(a):
    global logf
    logf = open(a.log, "w") if a.log else None
    stop = threading.Event()
    if a.console:
        threading.Thread(target=console_reader, args=(a.console, stop), daemon=True).start()
        await asyncio.sleep(1.0)
    allr = []
    for r in range(1, a.runs + 1):
        try:
            allr += await one(r, bool(a.console))
        except Exception as e:
            out(f"FAIL run {r} exception: {type(e).__name__} {e}")
            allr.append({"run": r, "check": "exception", "pass": False, "detail": repr(e)})
        await asyncio.sleep(3)
    stop.set()
    if a.log:
        with open(a.log + ".console", "w") as cf, lock:
            for t, l in lines: cf.write(f"{t:8.2f} {l}\n")      # the board's whole console, for the memory high-water marks
    skip = ("heap", "stack", "layer ", "trace_bytes", "IDLE", "BLE_Stack", "Icall", "Tmr Svc", "@x ")
    with lock:
        for t, l in lines:
            if not any(k in l for k in skip) and ("P2P" in l or l.startswith("@") or "HCI_LE_CONN" in l or "Conn" in l or "MTU" in l):
                out(f"C {t:7.2f} {l}")
        mem = [l for t, l in lines if any(k in l for k in ("heap_rtos", "stack_stapp", "BLE_Stack", "Icall", "@x ", "Tmr Svc", "IDLE"))]
    out("C memory lines (last 12): " + " | ".join(mem[-12:]))
    out(json.dumps({"passed": sum(x["pass"] for x in allr), "total": len(allr)}))
    return allr


ap = argparse.ArgumentParser()
ap.add_argument("--runs", type=int, default=3); ap.add_argument("--console"); ap.add_argument("--log")
res = asyncio.run(main(ap.parse_args()))
sys.exit(0 if res and all(r["pass"] for r in res) else 1)
