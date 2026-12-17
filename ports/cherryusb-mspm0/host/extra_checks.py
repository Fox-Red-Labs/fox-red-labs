#!/usr/bin/env python3
"""Two extra checks for the CherryUSB composite device, run against what is plugged in (no flash, no reset).

  extra_checks.py fit         echo throughput a second way: times for 8 to 256 kB blocks, two each, and a least-squares line
                              time = fixed + size / rate. The slope is the rate with the fixed cost per block removed.
  extra_checks.py together    CDC blocks and HID reports at the same time: 5 blocks of 64 kB while a thread reads
                              reports; every report must be valid with consecutive sequence numbers.
"""
import ctypes, os, random, sys, threading, time, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cherry_check as cc


def board():
    serial, port, _ = cc.wait_for_board(10)
    if not port:
        sys.exit("NO DEVICE")
    return serial, port


def fit():
    serial, port = board()
    fd = cc.open_raw(port)
    xs, ys, ok = [], [], True
    try:
        for kb in (8, 16, 32, 64, 128, 256):
            for rep in range(2):
                rnd = random.Random(kb * 10 + rep)
                data = bytes(rnd.getrandbits(8) for _ in range(kb * 1024))
                back, secs = cc.echo_run(fd, data)
                same = len(back) == len(data) and zlib.crc32(back) == zlib.crc32(data)
                ok &= same
                xs.append(kb); ys.append(secs)
                print("  %3d kB: %.4f s %s" % (kb, secs, "match" if same else "MISMATCH"))
    finally:
        os.close(fd)
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
    icpt = my - slope * mx
    print("fit: time = %.4f s + size * %.6f s/kB -> %.1f kB/s each way, fixed cost %.1f ms per block" % (icpt, slope, 1 / slope, icpt * 1000))
    print("RESULT:", "PASS" if ok else "FAIL")
    return ok


def together():
    serial, port = board()
    lib = cc.load_hid()
    res = {}

    def hid():
        res["r"] = cc.hid_check(serial, 80, lib)

    fd = cc.open_raw(port)
    th = threading.Thread(target=hid)
    th.start()
    time.sleep(0.2)
    try:
        cok, rates, matched = cc.cdc_check(fd, 64, 5, 9)
    finally:
        os.close(fd)
    th.join()
    hok, good, iv = res["r"]
    print("together: cdc %d of 5 blocks match, median %.1f kB/s; hid %d of 80 reports valid, interval mean %.2f ms, max %.2f" % (
        matched, sorted(rates)[2], good, sum(iv) / max(1, len(iv)), max(iv) if iv else 0))
    print("RESULT:", "PASS" if cok and hok else "FAIL")
    return cok and hok


if __name__ == "__main__":
    ok = fit() if sys.argv[1:2] == ["fit"] else together() if sys.argv[1:2] == ["together"] else sys.exit(__doc__)
    sys.exit(0 if ok else 1)
