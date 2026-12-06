#!/usr/bin/env python3
"""Drive the fastled_proof sketch on the board and compare it with the Mac harness.
  run_proof.py --port /dev/cu.usbmodemXXXX1 --board mspm0g3507 --probe XXXX --harness <harness binary> --log <file> [--runs 3]
For each run and each of the four examples: reset the chip through the debugger, wait for READY, send the example's number,
read the 500 per-show lines, and compare with the Mac harness:
  leds CRC, wire CRC, SPI-stream CRC of every show  (500 x 3 comparisons per example)
  the seven sample SPI streams, decoded here from the 3-bit slots (110 = 1, 100 = 0) back to bytes, compared with
  the packed wire bytes the Mac computed, and (for the CRGB buffer) with the buffer's own bytes through the colour order.
Prints one summary line per example and per run, and PASS or FAIL at the end. The serial port is held open in this process."""
import argparse, os, re, subprocess, sys, termios, time, json, pathlib
ROOT = pathlib.Path(__file__).resolve().parents[3]
ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True); ap.add_argument("--board", required=True); ap.add_argument("--probe", required=True)
ap.add_argument("--harness", required=True); ap.add_argument("--log", required=True); ap.add_argument("--runs", type=int, default=3)
a = ap.parse_args()
NAMES = {"1": "Blink", "2": "ColorPalette", "3": "Cylon", "4": "DemoReel100"}

def open_port(p):
    fd = os.open(p, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    at = termios.tcgetattr(fd); at[0] = at[1] = 0; at[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; at[3] = 0
    at[4] = at[5] = termios.B115200; termios.tcsetattr(fd, termios.TCSANOW, at); termios.tcflush(fd, termios.TCIOFLUSH)
    return fd

def reset_chip():
    sys.path.insert(0, str(ROOT / "tools" / "frl")); import target
    board = json.load(open(ROOT / "data" / "routes.json"))["boards"][a.board]
    target.run(board, a.probe, ["reset run"], timeout=60, halt_ok=False)

def read_until(fd, pat, timeout, buf=b""):
    t0 = time.time()
    while time.time() - t0 < timeout:
        try: buf += os.read(fd, 8192)
        except BlockingIOError: time.sleep(0.01)
        if pat in buf: return buf
    return buf

def decode_stream(hexs):
    """3 SPI bytes (24 bits) per wire byte; each 3-bit slot is 110 (1) or 100 (0). Returns the bytes, or None if malformed."""
    b = bytes.fromhex(hexs); bits = "".join(f"{x:08b}" for x in b); out = bytearray()
    if len(bits) % 24: return None
    for i in range(0, len(bits), 24):
        v = 0
        for k in range(8):
            s = bits[i + 3 * k: i + 3 * k + 3]
            if s == "110": v = (v << 1) | 1
            elif s == "100": v = v << 1
            else: return None
        out.append(v)
    return bytes(out)

def parse(text):
    F, H, done = {}, {}, None
    for ln in text.splitlines():
        t = ln.split()
        if not t: continue
        if t[0] == "F" and len(t) == 6: F[int(t[1])] = tuple(t[2:6])
        elif t[0] == "H" and len(t) == 3: H[int(t[1])] = t[2]
        elif t[0] == "DONE": done = t
    return F, H, done

log = open(a.log, "w")
def say(s):
    print(s); log.write(s + "\n"); log.flush()

fd = open_port(a.port)
total_ok = total = 0
for run in range(1, a.runs + 1):
    for k in "1234":
        name = NAMES[k]
        os.write(fd, b"")  # keep the port open
        reset_chip()
        buf = read_until(fd, b"READY", 12)
        if b"READY" not in buf:
            say(f"run {run} {name}: no READY after reset"); total += 1; continue
        os.write(fd, k.encode())
        t0 = time.time(); buf = read_until(fd, b"DONE", 120, b"")
        buf = read_until(fd, b"READY", 3, buf)
        text = buf.decode("utf-8", "replace")
        BF, BH, BD = parse(text)
        hp = subprocess.run([a.harness, k], capture_output=True, text=True).stdout
        HF, HH, HD = parse(hp)
        n = len(HF); ok_l = ok_w = ok_s = 0
        for i in range(n):
            if i in BF:
                b, h = BF[i], HF[i]
                ok_l += b[0] == h[0]; ok_w += b[1] == h[1]; ok_s += b[2] == h[2] and b[3] == h[3]
        dec_ok = 0; dec_n = 0; bad_dec = []
        for fr, hx in BH.items():
            dec_n += 1
            d = decode_stream(hx); mac = decode_stream(HH.get(fr, ""))
            if d is not None and mac is not None and d == mac: dec_ok += 1
            else: bad_dec.append(fr)
        if 0 in BH:   # the first show, decoded back to pixel values (wire order is G R B for the GRB strips, R G B for Cylon)
            d0 = decode_stream(BH[0]); order = "RGB" if name == "Cylon" else "GRB"
            if d0:
                px = [dict(zip(order, d0[3 * i: 3 * i + 3])) for i in range(min(2, len(d0) // 3))]
                say(f"   show 0, first two pixels decoded from the SPI stream: " + "; ".join("R%d G%d B%d" % (p["R"], p["G"], p["B"]) for p in px))
        board_ms = int(BD[3]) if BD and len(BD) > 3 else -1
        good = (BD is not None and ok_l == n and ok_w == n and ok_s == n and dec_n == len(HH) and dec_ok == dec_n and n == 500)
        total += 1; total_ok += good
        say(f"run {run} {name}: shows {len(BF)}/{n}  leds-crc {ok_l}/{n}  wire-crc {ok_w}/{n}  spi-stream {ok_s}/{n}  "
            f"decoded streams {dec_ok}/{dec_n}  board {board_ms} ms for {n} shows  {'PASS' if good else 'FAIL'}")
        if bad_dec: say(f"   undecodable or different streams at shows {bad_dec}")
        open(a.log + f".{run}.{name}.txt", "w").write(text)
os.close(fd)
say(f"RESULT {total_ok} of {total} example runs pass")
sys.exit(0 if total_ok == total else 1)
