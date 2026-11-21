#!/usr/bin/env python3
"""Host bridge: IWRL6432 TLV stream to Hi-Link LD2450 serial frames, so ESPHome's stock `ld2450` component
(and Home Assistant through it) reads the radar's tracks as if it were an LD2450 module.

  ld2450_bridge.py convert capture.bin out.bin   a recording to a file of LD2450 frames (no port)
  ld2450_bridge.py live --radar PORT [--baud N] --out PORT|pty    radar UART in, LD2450 frames out; answers the
                                                  component's command frames (config, version, MAC, target mode)
  ld2450_bridge.py --selftest

Frame (read from esphome/components/ld2450/ld2450.cpp, 2026-11-13): 30 bytes, header AA FF 03 00, three targets
of 8 bytes, footer 55 CC. Target: x int16, y int16, speed int16, resolution uint16, all little endian. x, y and
speed are sign-magnitude: bit 15 set means positive. x and y are millimeters (x right of the sensor, y forward);
speed is cm/s, positive away from the sensor; resolution is the distance gate size in mm (360 on the module).
An unused slot is eight zero bytes (x = y = 0 reads as no target).

Source of the targets, in order: TLV 308 tracks (the people-counting demo; slot kept per track id so a person stays
in one slot); else TLV 1 points grouped into clusters (greedy, nearest first, 0.6 m radius, 2 points or more);
else nothing (the shipped presence demo has zones, not positions, and the LD2450 has no field for that).
Limits: at most 3 targets, and a track's id and confidence are dropped; speed is the radial part of the track velocity.

Where this sits on the radar: the same encode_frame / pick_slots logic is about 60 lines of C that read the
tracker output the demo already holds in RAM after each frame (the track list that becomes TLV 308) and write
30 bytes to a second UART (the demo's UART1 or the spare LP pins) instead of the TLV packet. That M4F path needs a
firmware change and a flash, so it is not built here."""
import os, struct, sys, time, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tlv_parse as T

HEADER = bytes([0xAA, 0xFF, 0x03, 0x00])
FOOTER = bytes([0x55, 0xCC])
FRAME_LEN = 30
RESOLUTION_MM = 360
CMD_HEADER = bytes([0xFD, 0xFC, 0xFB, 0xFA])
CMD_FOOTER = bytes([0x04, 0x03, 0x02, 0x01])
MAX_MAG = 0x7FFF


def sm16(value, scale):
    """Signed number to the LD2450's sign-magnitude int16 (bit 15 set = positive), rounded, clamped."""
    v = int(round(value * scale))
    mag = min(abs(v), MAX_MAG)
    return mag | (0x8000 if v >= 0 else 0)


def encode_target(x_m, y_m, speed_ms, res=RESOLUTION_MM):
    """x, y in meters, speed in m/s (positive away) to the 8 bytes of one target."""
    return struct.pack("<HHHH", sm16(x_m, 1000), sm16(y_m, 1000), sm16(speed_ms, 100), res)


def encode_frame(targets):
    """targets: up to 3 of (x_m, y_m, speed_ms) or None for an empty slot."""
    body = b""
    for i in range(3):
        t = targets[i] if i < len(targets) else None
        body += encode_target(*t) if t else bytes(8)
    return HEADER + body + FOOTER


def radial_speed(x, y, vx, vy):
    r = math.hypot(x, y)
    return (x * vx + y * vy) / r if r > 0 else 0.0


def cluster_points(points, radius=0.6, min_points=2, limit=3):
    """Greedy: take the nearest unused point, gather every unused point within radius of it, average them."""
    pts = sorted(((p[0], p[1], p[3]) for p in points), key=lambda p: math.hypot(p[0], p[1]))
    used, out = [False] * len(pts), []
    for i, p in enumerate(pts):
        if used[i] or len(out) >= limit:
            continue
        grp = [j for j, q in enumerate(pts) if not used[j] and math.hypot(q[0] - p[0], q[1] - p[1]) <= radius]
        for j in grp:
            used[j] = True
        if len(grp) >= min_points:
            n = len(grp)
            out.append((sum(pts[j][0] for j in grp) / n, sum(pts[j][1] for j in grp) / n,
                        sum(pts[j][2] for j in grp) / n))
    return out


class Slots:
    """Keeps a track id in the same one of the three slots while it lives; new ids take the nearest free slot."""
    def __init__(self):
        self.ids = [None, None, None]

    def pick(self, tracks):
        """tracks: list of dicts with id, x, y, vx, vy. Returns three (x, y, speed) or None."""
        by_id = {t["id"]: t for t in tracks}
        self.ids = [i if i in by_id else None for i in self.ids]
        fresh = sorted((t for t in tracks if t["id"] not in self.ids), key=lambda t: math.hypot(t["x"], t["y"]))
        for t in fresh:
            if None in self.ids:
                self.ids[self.ids.index(None)] = t["id"]
        out = []
        for i in self.ids:
            t = by_id.get(i)
            out.append((t["x"], t["y"], radial_speed(t["x"], t["y"], t["vx"], t["vy"])) if t else None)
        return out


class Bridge:
    def __init__(self):
        self.slots = Slots()

    def frame_for(self, o):
        """decode_frame dict to one 30-byte LD2450 frame."""
        if o["tracks"]:
            return encode_frame(self.slots.pick(o["tracks"]))
        self.slots.pick([])
        return encode_frame(cluster_points(o["points"]))


def convert(buf):
    b = Bridge()
    return [b.frame_for(T.decode_frame(h, t)) for h, t in T.frames(buf)]


# --- the component's command frames: FD FC FB FA, length, cmd (2), data, 04 03 02 01 ---

def ack(cmd, data=b""):
    payload = struct.pack("<HH", cmd | 0x0100, 0) + data  # command word with 0x0100 set, status 0 = ok
    return CMD_HEADER + struct.pack("<H", len(payload)) + payload + CMD_FOOTER


class Responder:
    """Answers what ESPHome's ld2450 sends at start. Multi-target mode is always on; zones are not stored."""

    def __init__(self, mac=bytes([0x00, 0x00, 0x00, 0x00, 0x00, 0x00])):
        self.buf, self.mac = b"", mac

    def feed(self, data):
        self.buf += data
        out = b""
        while True:
            i = self.buf.find(CMD_HEADER)
            if i < 0:
                self.buf = self.buf[-3:]
                return out
            if len(self.buf) < i + 6:
                self.buf = self.buf[i:]
                return out
            n = struct.unpack_from("<H", self.buf, i + 4)[0]
            end = i + 6 + n + 4
            if len(self.buf) < end:
                self.buf = self.buf[i:]
                return out
            cmd = struct.unpack_from("<H", self.buf, i + 6)[0]
            self.buf = self.buf[end:]
            out += self.reply(cmd)

    def reply(self, cmd):
        if cmd == 0x00A0:   # version: 2 byte type then the 6 bytes the component stores
            return ack(cmd, struct.pack("<H", 0x0100) + bytes([0x07, 0x22, 0x20, 0x22, 0x01, 0x02]))
        if cmd == 0x00A5:   # MAC: reply "no bluetooth" (all 0xFF is the component's NO_MAC test only when set)
            return ack(cmd, self.mac)
        if cmd == 0x0091:   # target mode: 2 = multi target
            return ack(cmd, bytes([0x02, 0x00]))
        if cmd == 0x00FF:   # enter config: protocol version and buffer size
            return ack(cmd, struct.pack("<HH", 1, 64))
        if cmd == 0x00C1:   # zones: disabled, 3 zones of 8 bytes each (the component needs 40 bytes in all)
            return ack(cmd, bytes([0, 0]) + bytes(24))
        return ack(cmd)     # exit config, set mode, restart, bluetooth, zone write: status ok


# --- live ---

def open_serial(path, baud, write=False):
    import termios
    fd = os.open(path, (os.O_RDWR if write else os.O_RDONLY) | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = 0; a[1] = 0; a[3] = 0
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    speed = getattr(termios, "B%d" % baud)
    a[4] = a[5] = speed
    a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, a)
    return fd


def pump(radar_fd, out_fd, stop=lambda: False, idle=0.01):
    """Read TLV bytes from radar_fd, write LD2450 frames to out_fd, answer command frames read from out_fd."""
    buf, br, rsp = b"", Bridge(), Responder()
    while not stop():
        got = False
        for fd in (radar_fd, out_fd):
            try:
                d = os.read(fd, 4096)
            except (BlockingIOError, OSError):
                d = b""
            if not d:
                continue
            got = True
            if fd == radar_fd:
                buf += d
                last = buf.rfind(T.MAGIC)
                for h, t in T.frames(buf[:last] if last > 0 else b""):
                    os.write(out_fd, br.frame_for(T.decode_frame(h, t)))
                buf = buf[last:] if last >= 0 else buf[-7:]
            else:
                r = rsp.feed(d)
                if r:
                    os.write(out_fd, r)
        if not got:
            time.sleep(idle)


def main(argv):
    if argv[0] == "--selftest":
        return selftest()
    if argv[0] == "convert":
        frames = convert(open(argv[1], "rb").read())
        open(argv[2], "wb").write(b"".join(frames))
        print(len(frames), "frames,", sum(f[4:28] != bytes(24) for f in frames), "with a target")
        return
    if argv[0] == "live":
        arg = dict(zip(argv[1::2], argv[2::2]))
        radar = open_serial(arg["--radar"], int(arg.get("--baud", 115200)))
        if arg["--out"] == "pty":
            m, s = os.openpty()
            os.set_blocking(m, False)
            print("ESPHome side:", os.ttyname(s), flush=True)
            out = m
        else:
            out = open_serial(arg["--out"], 256000, write=True)  # the LD2450 default baud
        pump(radar, out)


def selftest():
    f = encode_frame([(0.5, 1.2, 0.3), (-0.25, 2.0, -0.1)])
    assert len(f) == 30 and f[:4] == HEADER and f[-2:] == FOOTER and f[20:28] == bytes(8)
    assert f[4:12] == struct.pack("<HHHH", 0x8000 | 500, 0x8000 | 1200, 0x8000 | 30, 360)
    assert struct.unpack_from("<H", f, 12)[0] == 250 and struct.unpack_from("<H", f, 16)[0] == 10  # negative: bit 15 clear
    s = Slots()
    a = s.pick([{"id": 5, "x": 1, "y": 3, "vx": 0, "vy": 0}, {"id": 9, "x": 0, "y": 1, "vx": 0, "vy": 0}])
    b = s.pick([{"id": 9, "x": 0, "y": 1, "vx": 0, "vy": 0.5}, {"id": 5, "x": 1, "y": 3, "vx": 0, "vy": 0}])
    assert a[0][1] == 1 and a[1][1] == 3 and b[0][1] == 1 and b[1][1] == 3 and b[0][2] == 0.5
    r = Responder().feed(CMD_HEADER + struct.pack("<HH", 2, 0xFF) + CMD_FOOTER)
    assert r.startswith(CMD_HEADER) and struct.unpack_from("<H", r, 6)[0] == 0x01FF
    print("selftest ok")


if __name__ == "__main__":
    main(sys.argv[1:])
