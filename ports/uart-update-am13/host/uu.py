#!/usr/bin/env python3
"""Host side of the UART update for the LP-AM13E230 (needs only pyserial). Library plus a small command line.

  python3 host/uu.py --serial <probe serial> --python-check            nothing is sent
  python3 host/uu.py --serial <probe serial> info                      hello: which slot an update would fill, what is running
  python3 host/uu.py --serial <probe serial> update --version 2 --image-a out/app_v2_A.bin --image-b out/app_v2_B.bin
  python3 host/uu.py --serial <probe serial> watch --seconds 5         print the console
  python3 host/uu.py --serial <probe serial> go                        leave update mode, boot the normal way

The image for a slot is linked for that slot, so the bootloader says which slot is the target in its hello answer and update picks the matching file.
The CRC-32 in the header is a check against damage, not a signature: anyone who can talk to the port can send any image.
Frame: A5, type, length (2 bytes little endian), payload, CRC-32 (4 bytes, little endian) over type, length and payload; blocks are 1,024 bytes.
"""
import argparse, struct, sys, time, zlib
import serial

SOF = 0xA5
BLOCK = 1024
BAUD = 921600


def crc32(b, c=0):
    return zlib.crc32(b, c) & 0xFFFFFFFF


def frame(t, payload=b""):
    h = bytes([ord(t)]) + struct.pack("<H", len(payload))
    return bytes([SOF]) + h + payload + struct.pack("<I", crc32(h + payload))


class Link:
    def __init__(self, serial_no, baud=BAUD):
        self.s = serial.Serial("/dev/cu.usbmodem%s1" % serial_no, baud, timeout=0.05)
        self.buf = b""

    def close(self):
        self.s.close()

    def read_frame(self, timeout):
        """One good frame as (type char, payload), or None on timeout."""
        t0 = time.time()
        while time.time() - t0 < timeout:
            self.buf += self.s.read(self.s.in_waiting or 1)   # not read(512): that waits for the timeout when fewer bytes arrive
            i = self.buf.find(bytes([SOF]))
            if i < 0:
                self.buf = b""
                continue
            self.buf = self.buf[i:]
            if len(self.buf) < 4:
                continue
            n = self.buf[2] | self.buf[3] << 8
            if len(self.buf) < 4 + n + 4:
                continue
            body = self.buf[1:4 + n]
            got = struct.unpack("<I", self.buf[4 + n:8 + n])[0]
            if crc32(body) == got:
                self.buf = self.buf[8 + n:]
                return chr(body[0]), body[3:]
            self.buf = self.buf[1:]
        return None

    def hello(self, timeout=2.0):
        """Send hello frames about once a millisecond until the bootloader answers (it listens for 50 ms after a reset, or not at all if the
        application asked for update mode), then drop the duplicate answers."""
        hf = frame("H")
        t0 = time.time()
        r = None
        while time.time() - t0 < timeout:
            self.s.write(hf)
            r = self.read_frame(0.002)
            if r and r[0] == "h":
                break
        else:
            return None
        time.sleep(0.05)
        self.s.reset_input_buffer(); self.buf = b""
        r = self.request("H")
        return parse_hello(r[1]) if r and r[0] == "h" else None

    def request(self, t, payload=b"", timeout=1.0, tamper=None):
        f = frame(t, payload)
        if tamper:
            f = tamper(f)
        self.s.write(f)
        return self.read_frame(timeout)


def parse_hello(p):
    k = ("proto", "bl_version", "target_slot", "target_base", "max_len", "running_version", "session", "s_version", "s_len", "s_crc", "s_next", "erase_us", "erase_n", "prog_us", "prog_chunks")
    return dict(zip(k, struct.unpack("<%dI" % len(k), p[:4 * len(k)])))


def push(link, image, version, stats, corrupt_block=None, flip_image_bit=None, stop_after=None, on_ack=None):
    """Send one image. Returns (ok, code). stats collects retries. corrupt_block: flip a bit in that block's frame once (the frame CRC then fails).
    flip_image_bit: flip one bit of the image data while keeping the CRC of the original (the end check must refuse it)."""
    crc = crc32(image)
    data = bytearray(image)
    if flip_image_bit is not None:
        data[flip_image_bit // 8] ^= 1 << (flip_image_bit % 8)
    if on_ack:
        on_ack(-1)                 # the start frame goes out now
    r = link.request("S", struct.pack("<III", version, len(image), crc), timeout=3.0)
    if not r or r[0] != "A" or struct.unpack("<I", r[1][:4])[0] != 0:
        return False, ("start", r)
    nxt = struct.unpack("<I", r[1][4:8])[0]
    stats["resumed_at"] = nxt
    corrupted_done = False
    while nxt < len(image):
        if stats.get("abort"):
            return False, ("aborted", nxt)
        if stop_after is not None and nxt >= stop_after:
            return False, ("stopped", nxt)
        blk = bytes(data[nxt:nxt + BLOCK])
        tamper = None
        if corrupt_block is not None and not corrupted_done and nxt // BLOCK == corrupt_block:
            corrupted_done = True
            def tamper(f):
                b = bytearray(f); b[10] ^= 0x10; return bytes(b)
        for attempt in range(10):
            r = link.request("D", struct.pack("<I", nxt) + blk, timeout=1.0, tamper=tamper)
            tamper = None
            if r is None:
                stats["timeouts"] = stats.get("timeouts", 0) + 1
                if stats.get("abort"):
                    return False, ("aborted", nxt)
                link.s.reset_input_buffer(); link.buf = b""
                continue
            code, n = struct.unpack("<II", r[1][:8])
            if code == 0:
                nxt = n
                if on_ack:
                    on_ack(nxt)
                break
            stats["naks"] = stats.get("naks", 0) + 1
            if code == 1:          # bad frame or wrong offset: carry on from where the bootloader stands
                nxt = n
                continue
            return False, ("data", code)
        else:
            return False, ("data", "no answer")
    if on_ack:
        on_ack(-2)                 # the end frame goes out now
    r = link.request("E", timeout=5.0 if not stats.get("abort") else 0.5)
    if not r or r[0] != "A":
        return False, ("end", r)
    code = struct.unpack("<I", r[1][:4])[0]
    return code == 0, ("end", code)


def watch(link, seconds, echo=True):
    t0 = time.time(); lines = []; buf = b""
    while time.time() - t0 < seconds:
        buf += link.s.read(512)
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            l = l.decode("ascii", "replace").rstrip("\r")
            lines.append((time.time() - t0, l))
            if echo:
                print("%7.3f %s" % (time.time() - t0, l)); sys.stdout.flush()
    return lines


class Resetter:
    """Resets the chip through the probe without halting it: TI's OpenOCD attaches over SWD and a write of SYSRESETREQ to the Cortex-M33's AIRCR
    (0xE000ED0C) is sent over its Tcl port at the moment wanted. (TI's xds110reset, which pulses nRST, did nothing visible on this board: the image
    kept counting.) OpenOCD is found in OPENOCD or ~/ti/ti-openocd; the connection file is host/openocd-swd.cfg."""
    def __init__(self, serial_no, here=None):
        import os, subprocess, socket, time as _t
        oo = os.environ.get("OPENOCD", os.path.expanduser("~/ti/ti-openocd"))
        here = here or os.path.dirname(os.path.abspath(__file__))
        self.p = subprocess.Popen([oo + "/bin/openocd", "-s", oo + "/share/openocd/scripts", "-c", "adapter serial " + serial_no, "-c", "gdb_port disabled",
                                   "-f", os.path.join(here, "openocd-swd.cfg"), "-c", "init"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            try:
                self.s = socket.create_connection(("127.0.0.1", 6666)); break
            except OSError:
                if self.p.poll() is not None:
                    raise RuntimeError("OpenOCD did not start (probe busy or chip not answering)")
                _t.sleep(0.1)
        else:
            raise RuntimeError("OpenOCD Tcl port did not open")

    def cmd(self, c):
        self.s.sendall(c.encode() + b"\x1a"); d = b""
        while not d.endswith(b"\x1a"):
            d += self.s.recv(4096)
        return d[:-1].decode()

    def reset(self):
        return self.cmd("mww 0xE000ED0C 0x05FA0004")

    def close(self):
        try:
            self.cmd("shutdown")
        except Exception:
            pass
        try:
            self.p.wait(5)
        except Exception:
            self.p.kill()


def banners(lines):
    """The APP banner lines of a console capture, as dicts."""
    out = []
    for t, l in lines:
        if "APP v" in l:
            l = l[l.index("APP v"):]
            d = {"t": t, "line": l}
            for tok in l.split()[1:]:
                if "=" in tok:
                    k, v = tok.split("=", 1); d[k] = v
                else:
                    d["app"] = tok
            out.append(d)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True)
    ap.add_argument("cmd", choices=["info", "update", "watch", "go"])
    ap.add_argument("--version", type=int)
    ap.add_argument("--image-a"); ap.add_argument("--image-b")
    ap.add_argument("--seconds", type=float, default=5)
    ap.add_argument("--corrupt-block", type=int); ap.add_argument("--flip-image-bit", type=int)
    ap.add_argument("--stop-after", type=int)
    a = ap.parse_args()
    L = Link(a.serial)
    if a.cmd == "watch":
        watch(L, a.seconds); return 0
    h = L.hello()
    if not h:
        print("no answer from the bootloader (reset the board, or send U to the application first)"); return 2
    if a.cmd == "info":
        print(h); return 0
    if a.cmd == "go":
        print(L.request("G")); return 0
    img = open(a.image_a if h["target_slot"] == 0 else a.image_b, "rb").read()
    st = {}; t0 = time.time()
    ok, why = push(L, img, a.version, st, a.corrupt_block, a.flip_image_bit, a.stop_after)
    dt = time.time() - t0
    print("UPDATE %s slot=%s bytes=%d seconds=%.3f stats=%s why=%s" % ("OK" if ok else "REFUSED", "AB"[h["target_slot"]], len(img), dt, st, why))
    if not ok and a.stop_after is None:
        print("go ->", L.request("G"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
