#!/usr/bin/env python3
"""Save what the board decodes as WAV files, so a person can listen to it.

  listen.py --serial <probe serial> --out <folder>

Streams the 4 s test clip through the Speex image on the LP-AM13E230 (encode on the chip, then decode on the chip) at a few settings and writes
one WAV per setting from the samples the board returned, plus the input clip at 8 and 16 kHz for comparison. Nothing is compared here;
speex_host.py does that. The port is found by probe serial only: /dev/cu.usbmodem<serial>1.
"""
import argparse, pathlib, struct, wave
import numpy as np
import serial
from scipy.signal import resample_poly

HERE = pathlib.Path(__file__).resolve().parent
CLIP = HERE.parent / "clip" / "speech16k.raw"
# (name, wide, quality, complexity)
SETTINGS = [("nb-q2-c3", 0, 2, 3), ("nb-q8-c3", 0, 8, 3), ("wb-q9-c3", 1, 9, 3)]


class Dev:
    def __init__(self, serial_no, baud=2000000):
        self.s = serial.Serial(f"/dev/cu.usbmodem{serial_no}1", baud, timeout=10)
        self.s.reset_input_buffer()

    def _read(self, n):
        b = self.s.read(n)
        if len(b) != n:
            raise IOError("timeout: got %d of %d" % (len(b), n))
        return b

    def txn(self, cmd, payload=b""):
        c = ord(cmd)
        ck = (c + (len(payload) & 255) + (len(payload) >> 8) + sum(payload)) & 0xFFFF
        self.s.write(bytes([0xA5, c]) + struct.pack("<H", len(payload)) + payload + struct.pack("<H", ck))
        h = self._read(4)
        if h[0] != 0x5A:
            raise IOError("bad reply start %r" % h)
        st, n = h[1], h[2] | h[3] << 8
        body = self._read(n)
        rk = struct.unpack("<H", self._read(2))[0]
        if rk != (st + (n & 255) + (n >> 8) + sum(body)) & 0xFFFF:
            raise IOError("reply checksum")
        if st:
            raise IOError("board status %d for %r" % (st, cmd))
        return body


def write_wav(path, x, rate):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(np.asarray(x, "<i2").tobytes())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    out = pathlib.Path(a.out); out.mkdir(parents=True, exist_ok=True)
    x16 = np.fromfile(CLIP, "<i2")
    x8 = np.round(np.clip(resample_poly(x16.astype(np.float64), 1, 2), -32768, 32767)).astype("<i2")
    sig = {0: x8, 1: x16}
    write_wav(out / "input-8k.wav", x8, 8000)
    write_wav(out / "input-16k.wav", x16, 16000)
    dev = Dev(a.serial)
    clk, stack, heap, fixed = struct.unpack("<4I", dev.txn("I"))
    print("INFO clk=%d fixed=%d" % (clk, fixed))
    for name, wide, q, cx in SETTINGS:
        fs = struct.unpack("<5I", dev.txn("N", bytes([wide, q, cx, 0])))[0]
        x = sig[wide]
        nf = len(x) // fs
        got, nbytes = [], 0
        for i in range(nf):
            pkt = dev.txn("E", x[i * fs:(i + 1) * fs].astype("<i2").tobytes())[4:]
            nbytes += len(pkt)
            got.append(np.frombuffer(dev.txn("Y", pkt)[4:], "<i2"))
        y = np.concatenate(got)
        rate = 16000 if wide else 8000
        write_wav(out / ("board-%s.wav" % name), y, rate)
        print("WROTE board-%s.wav frames=%d samples=%d kbit_s=%.1f peak=%d" % (name, nf, len(y), nbytes * 8 / (nf * 0.02) / 1000, int(np.max(np.abs(y)))))


main()
