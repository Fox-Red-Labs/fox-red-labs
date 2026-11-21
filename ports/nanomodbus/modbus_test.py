#!/usr/bin/env python3
"""Test the nanoMODBUS server on the LP-MSPM0G3507 from a Mac, with pymodbus as the client.

  python3 modbus_test.py --port /dev/cu.usbmodem<your-probe-serial>1 [--runs 3] [--requests 1000] [--skip-latency]

Part 1: every function the server offers (01 02 03 04 05 06 15 16), two exception replies, a frame with a
bad CRC (no reply allowed), a frame for another unit (no reply allowed), an unsupported function (exception 1).
Part 2: round-trip time of a 10-register read, `--requests` times per run, `--runs` runs; pymodbus and raw bytes.
Prints one line per check and ends with "MODBUS CHECK: PASS" or "FAIL". Hold the port open for the whole run:
nothing else may use it. Needs pymodbus 3.x and pyserial.
"""
import argparse, statistics, sys, time
import serial
from pymodbus.client import ModbusSerialClient
from pymodbus.exceptions import ModbusException

UNIT = 1
fails = []


def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return bytes([c & 255, c >> 8])


def frame(pdu, unit=UNIT):
    f = bytes([unit]) + pdu
    return f + crc16(f)


def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{(': ' + str(detail)) if detail != '' else ''}", flush=True)
    if not ok:
        fails.append(name)


def raw_exchange(ser, data, wait=0.4):
    """Send bytes, return everything that comes back within `wait` seconds."""
    ser.reset_input_buffer()
    ser.write(data)
    ser.flush()
    time.sleep(wait)
    return ser.read(ser.in_waiting or 1) if ser.in_waiting else b""


def functional(c, ser):
    r = c.write_coil(0, True, device_id=UNIT);              check("05 write coil 0 (red) on", not r.isError())
    r = c.write_coil(1, False, device_id=UNIT);             check("05 write coil 1 (green) off", not r.isError())
    r = c.read_coils(0, count=3, device_id=UNIT)
    check("01 read coils 0..2 = [1,0,0]", not r.isError() and r.bits[:3] == [True, False, False], None if r.isError() else r.bits[:3])
    r = c.write_coils(0, [False, True, True], device_id=UNIT); check("15 write coils 0..2 = [0,1,1]", not r.isError())
    r = c.read_coils(0, count=3, device_id=UNIT)
    check("01 read back after 15 = [0,1,1]", not r.isError() and r.bits[:3] == [False, True, True], None if r.isError() else r.bits[:3])
    r = c.read_discrete_inputs(0, count=1, device_id=UNIT)
    check("02 read discrete input 0 (S1, not pressed)", not r.isError() and r.bits[0] is False, None if r.isError() else r.bits[0])
    r = c.read_input_registers(0, count=4, device_id=UNIT)
    ok = not r.isError()
    t = r.registers[0] if ok else None
    t = (t - 65536 if t > 32767 else t) if ok else None
    check("04 read input registers 0..3, die temperature 0.1 C between 0 and 80 C", ok and 0 <= t <= 800, f"{t / 10:.1f} C" if ok else "")
    up1 = r.registers[1] | r.registers[2] << 16 if ok else None
    time.sleep(2.1)
    r2 = c.read_input_registers(1, count=2, device_id=UNIT)
    up2 = r2.registers[0] | r2.registers[1] << 16 if not r2.isError() else None
    check("04 uptime advances 2 or 3 s in 2.1 s", up2 is not None and up1 is not None and 2 <= up2 - up1 <= 3, f"{up1} -> {up2}")
    r = c.write_register(5, 0xBEEF, device_id=UNIT);        check("06 write holding register 5", not r.isError())
    r = c.read_holding_registers(5, count=1, device_id=UNIT)
    check("03 read holding register 5 = 0xBEEF", not r.isError() and r.registers == [0xBEEF], None if r.isError() else hex(r.registers[0]))
    vals = [0x1000 + i for i in range(16)]
    r = c.write_registers(1, vals, device_id=UNIT);         check("16 write holding registers 1..16", not r.isError())
    r = c.read_holding_registers(1, count=16, device_id=UNIT)
    check("03 read back 1..16 equal what 16 wrote", not r.isError() and r.registers == vals)
    r = c.write_register(0, 400, device_id=UNIT);           check("06 blink period 400 ms accepted", not r.isError())
    r = c.read_holding_registers(0, count=1, device_id=UNIT)
    check("03 blink period reads 400", not r.isError() and r.registers == [400])
    # exceptions
    r = c.read_holding_registers(100, count=1, device_id=UNIT)
    check("exception 2 (bad address) for 03 at address 100", r.isError() and getattr(r, "exception_code", None) == 2, getattr(r, "exception_code", r))
    r = c.read_coils(2, count=2, device_id=UNIT)
    check("exception 2 for 01 running past coil 2", r.isError() and getattr(r, "exception_code", None) == 2, getattr(r, "exception_code", r))
    r = c.write_register(0, 5, device_id=UNIT)
    check("exception 3 (bad value) for blink period 5 ms", r.isError() and getattr(r, "exception_code", None) == 3, getattr(r, "exception_code", r))
    got = raw_exchange(ser, frame(bytes([0x11])))
    check("exception 1 (bad function) for function 0x11", got == frame(bytes([0x91, 0x01])), got.hex())
    # no-reply cases
    before = c.read_input_registers(3, count=1, device_id=UNIT).registers[0]
    good = frame(bytes([0x03, 0, 1, 0, 1]))
    bad = good[:-1] + bytes([good[-1] ^ 0xFF])
    got = raw_exchange(ser, bad, wait=0.3)
    check("bad CRC: no reply", got == b"", got.hex())
    after = c.read_input_registers(3, count=1, device_id=UNIT).registers[0]
    check("bad CRC: board counted it (input register 3 +1) and still answers", after == before + 1, f"{before} -> {after}")
    got = raw_exchange(ser, frame(bytes([0x03, 0, 1, 0, 1]), unit=2), wait=0.3)
    check("frame for unit 2: no reply", got == b"", got.hex())
    r = c.read_holding_registers(1, count=1, device_id=UNIT)
    check("a normal request right after is answered", not r.isError() and r.registers == [0x1000])
    # leave the board dark and steady
    c.write_register(0, 0, device_id=UNIT)
    c.write_coils(0, [False, False, False], device_id=UNIT)


def pct(sorted_us, p):
    return sorted_us[min(len(sorted_us) - 1, int(round(p / 100 * len(sorted_us) + 0.5)) - 1)]


def latency(c, ser, runs, n):
    req = frame(bytes([0x03, 0, 1, 0, 10]))
    res = []
    for kind in ("pymodbus", "raw"):
        meds, p99s, errs = [], [], 0
        for run in range(1, runs + 1):
            lat, err = [], 0
            for _ in range(n):
                t0 = time.perf_counter()
                if kind == "pymodbus":
                    try:
                        r = c.read_holding_registers(1, count=10, device_id=UNIT)
                        ok = not r.isError() and len(r.registers) == 10
                    except ModbusException:
                        ok = False
                else:
                    ser.write(req)
                    rsp = ser.read(25)
                    ok = len(rsp) == 25 and rsp[:3] == bytes([UNIT, 3, 20]) and crc16(rsp[:-2]) == rsp[-2:]
                dt = (time.perf_counter() - t0) * 1e6
                if ok:
                    lat.append(dt)
                else:
                    err += 1
                    ser.reset_input_buffer()
            lat.sort()
            m, p = statistics.median(lat), pct(lat, 99)
            print(f"latency {kind} run {run}: n={n} ok={len(lat)} errors={err} median={m:.0f} us p99={p:.0f} us min={lat[0]:.0f} max={lat[-1]:.0f}", flush=True)
            meds.append(m); p99s.append(p); errs += err
        print(f"latency {kind} summary: median of {runs} run medians={statistics.median(meds):.0f} us "
              f"(runs {', '.join(f'{x:.0f}' for x in meds)}) p99 median={statistics.median(p99s):.0f} us "
              f"(runs {', '.join(f'{x:.0f}' for x in p99s)}) errors={errs} of {runs * n}", flush=True)
        res.append((kind, statistics.median(meds), statistics.median(p99s), errs))
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True, help="the probe serial port ending in 1, e.g. /dev/cu.usbmodem<your-probe-serial>1")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--requests", type=int, default=1000)
    ap.add_argument("--skip-latency", action="store_true")
    a = ap.parse_args()
    import pymodbus
    print(f"pymodbus {pymodbus.__version__}, python {sys.version.split()[0]}, {a.port} at {a.baud} 8N1, unit {UNIT}")
    c = ModbusSerialClient(a.port, baudrate=a.baud, timeout=0.5, retries=0)
    if not c.connect():
        print("MODBUS CHECK: FAIL (cannot open the port)")
        return 1
    ser = c.socket  # the client's own pyserial port, so nothing else opens it
    ser.timeout = 0.5
    try:
        functional(c, ser)
        if not a.skip_latency and not fails:
            latency(c, ser, a.runs, a.requests)
    finally:
        c.close()
    print("MODBUS CHECK: " + ("PASS" if not fails else "FAIL (" + ", ".join(fails) + ")"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
