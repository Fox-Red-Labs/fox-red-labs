"""Serial link to the loop firmware. One process holds the port open; frames in both directions carry a byte-sum check.

Host to chip, 9 bytes: 0x5A, op, a (2 bytes, low first), b (2), c (2), byte sum of the first 8.
Chip to host:
  reply   0x5B, type, n words, n words (low byte first), byte sum         (type 0x50 point, 0x51 statistics, 0x49 info)
  stream  0xA5, seq low, seq high, y int16 (0.1 mV), d int16 (1e-5 of duty), byte sum   (8 bytes)
"""
import struct
import time
import serial

STREAM_LEN = 8


class Chip:
    def __init__(self, port, baud=115200):
        self.ser = serial.Serial(port, baud, timeout=0.05)
        self.buf = bytearray()
        self.resyncs = 0          # bytes dropped while looking for a valid frame
        self.ser.reset_input_buffer()

    def close(self):
        self.ser.close()

    def send(self, op, a=0, b=0, c=0):
        body = bytes([0x5A, ord(op)]) + struct.pack("<HHH", a & 0xFFFF, b & 0xFFFF, c & 0xFFFF)
        self.ser.write(body + bytes([sum(body) & 0xFF]))

    def pump(self):
        """Read what has arrived; return a list of (time, kind, payload) for every complete valid frame."""
        t = time.monotonic()
        n = self.ser.in_waiting
        data = self.ser.read(n if n else 1)
        if data:
            self.buf += data
        out = []
        b = self.buf
        while b:
            if b[0] == 0xA5:
                if len(b) < STREAM_LEN:
                    break
                if sum(b[:7]) & 0xFF == b[7]:
                    seq, y, d = struct.unpack("<Hhh", bytes(b[1:7]))
                    out.append((t, "s", (seq, y, d)))
                    del b[:STREAM_LEN]
                    continue
            elif b[0] == 0x5B:
                if len(b) < 4:
                    break
                total = 3 + 2 * b[2] + 1
                if len(b) < total:
                    break
                if sum(b[:total - 1]) & 0xFF == b[total - 1]:
                    out.append((t, "r", (b[1], bytes(b[3:total - 1]))))
                    del b[:total]
                    continue
            del b[0]
            self.resyncs += 1
        return out

    def reply(self, rtype, timeout=3.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for _, kind, p in self.pump():
                if kind == "r" and p[0] == rtype:
                    return p[1]
        raise TimeoutError("no reply of type 0x%02x in %.1f s" % (rtype, timeout))

    def info(self):
        self.send("I")
        w = struct.unpack("<IfHHH", self.reply(0x49))
        return dict(sysclk_hz=w[0], fs_hz=w[1], n_bin=w[2], settle_n=w[3], meas_n=w[4])

    def stats(self):
        self.send("Q")
        v = struct.unpack("<IIIIIHHI", self.reply(0x51))
        return dict(isr_sum=v[0], isr_max=v[1], isr_count=v[2], main_passes=v[3], dropped=v[4], seq=v[5], loop_on=v[6], isr_over=v[7])

    def point(self, m, amp=2000, timeout=3.0):
        """Measure one frequency (m x 10 Hz). Returns the six correlation sums as complex d, c, y."""
        self.send("P", m, amp)
        raw = self.reply(0x50, timeout)
        vals = struct.unpack("<H6f", raw)
        if vals[0] != m:
            raise RuntimeError("reply for m=%d, asked %d" % (vals[0], m))
        a = vals[1:]
        return [complex(a[2 * i], -a[2 * i + 1]) for i in range(3)]   # sum s cos - j sum s sin = DFT bin
