#!/usr/bin/env python3
"""Checks the QMK image on the LP-MSPM0G5187 from the Mac through libhidapi. Nothing is typed into the Mac: the keyboard interface announces a
vendor usage page (0xFF00), so macOS does not attach its keyboard driver and hidapi can read the 8-byte boot-keyboard-layout reports.

  qmk_check.py [--flash IMAGE --probe SERIAL | --reset --probe SERIAL] [--strings 3] [--echo 100] [--latency 20]

Steps (exit code 0 only when all pass)
  1. Optional start: flash through DSLite, or pulse the reset line (xds110reset). Time until hidapi lists the device is recorded.
  2. Enumeration: vendor 0xCAFE, product 0x4CB4, product string "Fox Red Labs LP-MSPM0G5187" (QMK's keyboard_name), manufacturer "Fox Red Labs";
     three HID interfaces: keyboard reports (usage page 0xFF00), QMK raw HID (0xFF60, usage 0x61) and QMK's console (0xFF31, usage 0x74; not used).
  3. Typed string: key-down reports on the keyboard interface are decoded (left shift = modifier 0x02); the test string followed by Enter
     must be seen --strings times in a row. The device types it by itself (a deferred executor calling SEND_STRING) every 3 s.
  4. Raw HID echo: --echo packets of 32 bytes (counter plus seeded random bytes, command 0x01) must come back byte for byte.
  5. Counters (command 0x02): the device's echo count must equal the packets sent, the key state must read "not pressed" for both pins,
     and the matrix scan rate (scans in the last second, QMK's DEBUG_MATRIX_SCAN_RATE) is printed.
  6. Latency: --latency times of command 0x03 ("type now") to the first key-down report on the keyboard interface (host clock; includes the
     device's main-loop pass, the 1 ms interrupt-IN poll and hidapi's read path).
"""
import argparse, ctypes, ctypes.util, os, random, statistics, subprocess, sys, time

VID, PID = 0xCAFE, 0x4CB4
PRODUCT, MANUFACTURER = "Fox Red Labs LP-MSPM0G5187", "Fox Red Labs"
# UniFlash 9.6.0 was used. Set XDS110RESET to its simplelink/imagecreator/bin/xds110reset; flash.sh reads DSLITE itself.
DSLITE = os.environ.get("DSLITE", "")
XDS110RESET = os.environ.get("XDS110RESET", "")
EXPECT = "FOXRED-G5187-QMK-TEST"
HERE = os.path.dirname(os.path.abspath(__file__))


class DevInfo(ctypes.Structure):
    pass


DevInfo._fields_ = [("path", ctypes.c_char_p), ("vendor_id", ctypes.c_ushort), ("product_id", ctypes.c_ushort),
                    ("serial_number", ctypes.c_wchar_p), ("release_number", ctypes.c_ushort),
                    ("manufacturer_string", ctypes.c_wchar_p), ("product_string", ctypes.c_wchar_p),
                    ("usage_page", ctypes.c_ushort), ("usage", ctypes.c_ushort), ("interface_number", ctypes.c_int),
                    ("next", ctypes.POINTER(DevInfo))]


def load_hid():
    cands = [os.environ["HIDAPI_LIB"]] if os.environ.get("HIDAPI_LIB") else []   # path to libhidapi; else the system search below
    for name in ("hidapi", "hidapi-libusb"):
        p = ctypes.util.find_library(name)
        if p:
            cands.append(p)
    for p in cands:
        if os.path.exists(p):
            try:
                lib = ctypes.CDLL(p)
                lib.hid_enumerate.restype = ctypes.POINTER(DevInfo)
                lib.hid_enumerate.argtypes = [ctypes.c_ushort, ctypes.c_ushort]
                lib.hid_free_enumeration.argtypes = [ctypes.POINTER(DevInfo)]
                lib.hid_open_path.restype = ctypes.c_void_p
                lib.hid_open_path.argtypes = [ctypes.c_char_p]
                lib.hid_read_timeout.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int]
                lib.hid_write.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t]
                lib.hid_close.argtypes = [ctypes.c_void_p]
                return lib
            except (OSError, AttributeError):
                continue
    return None


def list_ifaces(lib):
    out, p = [], lib.hid_enumerate(VID, PID)
    q = p
    while q:
        d = q.contents
        out.append(dict(path=d.path, usage_page=d.usage_page, usage=d.usage, product=d.product_string,
                        manufacturer=d.manufacturer_string, iface=d.interface_number))
        q = d.next
    if p:
        lib.hid_free_enumeration(p)
    return out


def decode(mod, key):
    if 4 <= key <= 29:
        return chr(ord("A") + key - 4) if mod & 0x22 else chr(ord("a") + key - 4)
    if 30 <= key <= 38:
        return chr(ord("1") + key - 30)
    if key == 39:
        return "0"
    if key == 45:
        return "-"
    if key == 40:
        return "\n"
    return "?"


def le32(b, o):
    return int.from_bytes(b[o:o + 4], "little")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--flash")
    ap.add_argument("--reset", action="store_true")
    ap.add_argument("--probe")
    ap.add_argument("--strings", type=int, default=3)
    ap.add_argument("--echo", type=int, default=100)
    ap.add_argument("--latency", type=int, default=20)
    ap.add_argument("--wait", type=float, default=25.0)
    ap.add_argument("--expect-persist", action="store_true", help="the EEPROM pattern written by an earlier run must still be there")
    a = ap.parse_args()
    results = []

    def check(name, ok, detail=""):
        results.append(ok)
        print("%-4s %s %s" % ("PASS" if ok else "FAIL", name, detail))

    lib = load_hid()
    if lib is None:
        sys.exit("libhidapi not found")
    t_start = time.monotonic()
    if a.flash:
        r = subprocess.run([os.path.join(HERE, "..", "flash.sh"), a.flash, a.probe], capture_output=True, text=True, timeout=180)
        print(r.stdout.strip())
        t_start = time.monotonic()
        print("flash command returned; timing starts")
    elif a.reset:
        while list_ifaces(lib) and time.monotonic() - t_start < 0.5:
            break
        t_cmd = time.monotonic()
        subprocess.run([XDS110RESET, "-s", a.probe], capture_output=True, text=True, timeout=30)
        t_start = time.monotonic()
        print("reset line command took %.3f s to return" % (t_start - t_cmd))
        t_end = t_start + 2.0
        while list_ifaces(lib) and time.monotonic() < t_end:
            time.sleep(0.01)
        print("reset line pulsed; the old entry left after %.3f s" % (time.monotonic() - t_start))
    ifs = []
    while time.monotonic() - t_start < a.wait:
        ifs = list_ifaces(lib)
        if len(ifs) >= 3:
            break
        time.sleep(0.01)
    t_enum = time.monotonic() - t_start
    check("enumeration", len(ifs) == 3, "three HID interfaces listed %.3f s after the start (host-side delays included)" % t_enum)
    if len(ifs) < 3:
        print("RESULT: FAIL")
        return 1
    kb = [i for i in ifs if i["usage_page"] == 0xFF00]
    raw = [i for i in ifs if i["usage_page"] == 0xFF60 and i["usage"] == 0x61]
    check("interfaces", len(kb) == 1 and len(raw) == 1, "keyboard interface (0xFF00), raw HID (0xFF60/0x61) and QMK console (0xFF31/0x74, not used)")
    check("descriptor strings", ifs[0]["product"] == PRODUCT and ifs[0]["manufacturer"] == MANUFACTURER,
          "product=%r manufacturer=%r" % (ifs[0]["product"], ifs[0]["manufacturer"]))
    if not (kb and raw):
        print("RESULT: FAIL")
        return 1
    dk = lib.hid_open_path(kb[0]["path"])
    dr = lib.hid_open_path(raw[0]["path"])
    check("open", bool(dk) and bool(dr), "both interfaces opened through hidapi")
    if not (dk and dr):
        print("RESULT: FAIL")
        return 1
    buf = ctypes.create_string_buffer(64)

    # 3. typed string
    reports, bad, matched, cur = 0, 0, 0, ""
    t0 = time.monotonic()
    first = None
    while time.monotonic() - t0 < 40 and matched < a.strings:
        n = lib.hid_read_timeout(dk, buf, 64, 500)
        if n <= 0:
            continue
        r = buf.raw[:n]
        reports += 1
        if first is None:
            first = time.monotonic() - t_start
        if n != 8 or any(r[3:]) or r[1] != 0:
            bad += 1
            continue
        if r[2] == 0:
            continue
        c = decode(r[0], r[2])
        if c == "\n":
            ok = cur == EXPECT
            print("  typed %r %s" % (cur, "match" if ok else "MISMATCH"))
            matched = matched + 1 if ok else 0
            cur = ""
        else:
            cur += c
    check("typed string", matched >= a.strings and bad == 0,
          "%d of %d strings %r, %d reports, %d malformed; first report %.3f s after the start" % (matched, a.strings, EXPECT, reports, bad, first or -1))

    # 4. raw HID echo
    rnd = random.Random(5187)
    ok_echo, mism = 0, 0
    t_e = time.monotonic()
    for i in range(a.echo):
        pkt = bytes([0x01]) + i.to_bytes(2, "little") + bytes(rnd.randrange(256) for _ in range(29))
        lib.hid_write(dr, b"\x00" + pkt, 33)
        got = None
        t1 = time.monotonic()
        while time.monotonic() - t1 < 1.0:
            n = lib.hid_read_timeout(dr, buf, 64, 200)
            if n == 32:
                got = buf.raw[:n]
                break
        if got == pkt:
            ok_echo += 1
        else:
            mism += 1
    dt = time.monotonic() - t_e
    check("raw HID echo", ok_echo == a.echo, "%d of %d packets of 32 bytes equal, %.1f ms per round trip" % (ok_echo, a.echo, 1000 * dt / max(a.echo, 1)))

    # 5. counters
    lib.hid_write(dr, b"\x00\x02" + bytes(31), 33)
    st = None
    t1 = time.monotonic()
    while time.monotonic() - t1 < 1.0:
        n = lib.hid_read_timeout(dr, buf, 64, 200)
        if n == 32 and buf.raw[0] == 2:
            st = buf.raw[:n]
            break
    if st is None:
        check("counters", False, "no reply")
    else:
        up, rate, echoes, typed, cfg, loops, key = le32(st, 1), le32(st, 5), le32(st, 9), le32(st, 13), le32(st, 17), le32(st, 21), st[25]
        print("  device: uptime %d ms, matrix scans in the last second %d, echoes %d, strings typed %d, configured at %d ms, main-loop passes %d, key bits 0x%02x"
              % (up, rate, echoes, typed, cfg, loops, key))
        check("counters", echoes == a.echo and (key & 3) == 0 and rate > 0,
              "device echo count %d equals %d sent; keys read not pressed (0x%02x)" % (echoes, a.echo, key))
        print("  boot counter in the wear-leveling EEPROM: %d" % le32(st, 26))

    # 5b. EEPROM (wear-leveling, data flash): 96 bytes at offsets 256..351 in four 24-byte pieces, fixed pattern
    pat = bytes(random.Random(1234).randrange(256) for _ in range(96))
    def ee(cmd, off, payload=b""):
        pkt = bytes([cmd, off & 255, off >> 8, len(payload) if cmd == 4 else 24]) + payload
        pkt = pkt + bytes(32 - len(pkt))
        lib.hid_write(dr, b"\x00" + pkt, 33)
        t1 = time.monotonic()
        while time.monotonic() - t1 < 2.0:
            n = lib.hid_read_timeout(dr, buf, 64, 200)
            if n == 32 and buf.raw[0] == cmd:
                return buf.raw[:n]
        return None
    def read_pat():
        out = b""
        for i in range(4):
            r = ee(5, 256 + 24 * i)
            if r is None:
                return None
            out += r[4:4 + 24]
        return out
    if a.expect_persist:
        got = read_pat()
        check("EEPROM survived the reset", got == pat, "96 bytes written by the earlier run read back %s" % ("equal" if got == pat else "DIFFERENT"))
    bad_w = 0
    for i in range(4):
        r = ee(4, 256 + 24 * i, pat[24 * i:24 * i + 24])
        if r is None or r[3] != 24:
            bad_w += 1
    got = read_pat()
    check("EEPROM write and read back", bad_w == 0 and got == pat, "96 bytes written in four writes and read back %s" % ("equal" if got == pat else "DIFFERENT"))

    # 6. latency
    lat = []
    for _ in range(a.latency):
        while lib.hid_read_timeout(dk, buf, 64, 20) > 0:
            pass
        lib.hid_write(dr, b"\x00\x03" + bytes(31), 33)
        t1 = time.monotonic()
        got = None
        while time.monotonic() - t1 < 1.0:
            n = lib.hid_read_timeout(dk, buf, 64, 100)
            if n == 8 and buf.raw[2] != 0:
                got = time.monotonic() - t1
                break
        if got is not None:
            lat.append(got * 1000)
        # let the rest of the string drain
        t2 = time.monotonic()
        while time.monotonic() - t2 < 0.4:
            lib.hid_read_timeout(dk, buf, 64, 50)
        while lib.hid_read_timeout(dr, buf, 64, 5) > 0:
            pass
    if lat:
        print("  latency, raw HID command to first key-down report, %d trials: median %.1f ms, min %.1f, max %.1f" % (len(lat), statistics.median(lat), min(lat), max(lat)))
    check("latency trials", len(lat) == a.latency, "%d of %d trials saw a key-down report" % (len(lat), a.latency))
    lib.hid_close(dk)
    lib.hid_close(dr)
    ok = all(results)
    print("RESULT:", "PASS" if ok else "FAIL", "(%d of %d checks)" % (sum(results), len(results)))
    return 0 if ok else 1


sys.exit(main())
