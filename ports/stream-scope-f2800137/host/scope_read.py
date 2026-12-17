#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Read, check and record the frames sent by scope.c.

  scope_read.py <port> [--baud 921600] [--seconds 10] [--csv out.csv] [--check-ramp 0] [--stats]
  scope_read.py --file capture.bin ...                      decode a recorded byte stream instead of a port
  example commands (board/main.c): --start DEC NCH | --arm DEC NCH | --stop | --rate-period N | --query

Frame layout is in scope/scope.h. Checks: 16-bit frame sequence (lost frames), CRC-16/CCITT-FALSE (bad frames),
the chip's cumulative drop counter, sample numbers, and with --check-ramp N that channel N steps by the decimation each sample.
Only the Python standard library and pyserial (for a port) are needed.
"""
import argparse
import struct
import sys
import time

SYNC = b"\xA5\x5A"
HDR = 14
T_U16, T_S16, T_U32, T_S32, T_F32 = 1, 2, 3, 4, 5
TYPE_WORDS = {T_U16: 1, T_S16: 1, T_U32: 2, T_S32: 2, T_F32: 2}
TYPE_FMT = {T_U16: "<H", T_S16: "<h", T_U32: "<I", T_S32: "<i", T_F32: "<f"}
F_DESC, F_TRIG, F_USER, F_LAST = 1, 2, 4, 8


def crc16(data, crc=0xFFFF):
    """CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final xor."""
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def pack_frame(seq, nch, nsamp, wps, flags, idx, drops, payload):
    """Build a frame the way scope_pack_frame() does (payload is bytes)."""
    body = struct.pack("<HBBBBIH", seq & 0xFFFF, nch, nsamp, wps, flags, idx & 0xFFFFFFFF, drops & 0xFFFF) + payload
    return SYNC + body + struct.pack("<H", crc16(body))


class Frame:
    __slots__ = ("seq", "nch", "nsamp", "wps", "flags", "idx", "drops", "payload")

    def __init__(self, seq, nch, nsamp, wps, flags, idx, drops, payload):
        self.seq, self.nch, self.nsamp, self.wps, self.flags, self.idx, self.drops, self.payload = \
            seq, nch, nsamp, wps, flags, idx, drops, payload

    @property
    def is_desc(self): return bool(self.flags & F_DESC)

    @property
    def is_user(self): return bool(self.flags & F_USER)

    def payload_len(self):
        if self.is_desc:
            return self.nch + 1 + 2 + 2
        if self.is_user:
            return 2 * self.nsamp
        return 2 * self.nsamp * self.wps


class Parser:
    """Turns a byte stream into frames; resynchronises on the sync word after a bad CRC or garbage."""

    def __init__(self):
        self.buf = bytearray()
        self.skipped = 0          # bytes thrown away while looking for a frame
        self.bad_crc = 0

    def feed(self, data):
        self.buf += data
        out = []
        buf = self.buf
        while True:
            i = buf.find(SYNC)
            if i < 0:
                keep = 1 if buf.endswith(SYNC[:1]) else 0
                self.skipped += len(buf) - keep
                del buf[:len(buf) - keep]
                break
            if i:
                self.skipped += i
                del buf[:i]
            if len(buf) < HDR:
                break
            seq, nch, nsamp, wps, flags, idx, drops = struct.unpack_from("<HBBBBIH", buf, 2)
            f = Frame(seq, nch, nsamp, wps, flags, idx, drops, b"")
            n = HDR + f.payload_len() + 2
            if len(buf) < n:
                break
            if crc16(bytes(buf[2:n - 2])) != struct.unpack_from("<H", buf, n - 2)[0]:
                self.bad_crc += 1
                self.skipped += 1
                del buf[:1]
                continue
            f.payload = bytes(buf[HDR:n - 2])
            del buf[:n]
            out.append(f)
        return out


def parse_desc(f):
    """Descriptor payload: types, mode, decimation, trigger index."""
    types = list(f.payload[:f.nch])
    mode = f.payload[f.nch]
    decim, trig_idx = struct.unpack_from("<HH", f.payload, f.nch + 1)
    return {"types": types, "mode": mode, "decim": decim, "trig_idx": trig_idx, "wps": f.wps}


_FMT_CACHE = {}


def decode_samples(f, types):
    """Rows of values for a data frame, one tuple per sample."""
    key = tuple(types)
    st = _FMT_CACHE.get(key)
    if st is None:
        st = _FMT_CACHE[key] = struct.Struct("<" + "".join(TYPE_FMT[t][1] for t in types))
    return list(st.iter_unpack(f.payload))


def user_words(f):
    return list(struct.unpack("<%dH" % f.nsamp, f.payload))


class Session:
    """Collects frames and keeps the checks."""

    def __init__(self, keep=True, ramp=()):
        """keep: store every sample (False: only count, for long runs). ramp: channels checked as counters while decoding."""
        self.keep = keep
        self.ramp = tuple(ramp)
        self.ramp_missing = self.ramp_repeated = self.ramp_other = 0      # sums over the checked channels
        self.ramp_by = {c: [0, 0, 0] for c in self.ramp}                   # per channel: missing, repeated, other
        self.nsamples = 0
        self._ramp_last = {}
        self.parser = Parser()
        self.types = None
        self.desc = None
        self.frames = 0
        self.data_frames = 0
        self.samples = []          # (idx, row)
        self.users = []
        self.captures = []         # triggered: list of (trig_idx, [rows])
        self._cap = None
        self.last_seq = None
        self.lost_frames = 0
        self.dup_frames = 0
        self.drops_seen = 0
        self._last_drops = None
        self.drops_last = 0        # the chip's own cumulative drop count in the newest frame
        self.sample_gaps = 0       # frames whose first sample number does not follow the previous frame
        self._next_idx = None
        self.t_first = None
        self.t_last = None
        self.bytes_in = 0

    def feed(self, data, t=None):
        self.bytes_in += len(data)
        for f in self.parser.feed(data):
            self.add(f, t)

    def add(self, f, t=None):
        if t is not None:
            if self.t_first is None:
                self.t_first = t
            self.t_last = t
        if self.last_seq is not None:
            gap = (f.seq - self.last_seq - 1) & 0xFFFF
            if gap == 0:
                pass
            elif gap < 0x8000:
                self.lost_frames += gap
            else:
                self.dup_frames += 1
        self.last_seq = f.seq
        self.frames += 1
        if self._last_drops is not None:
            self.drops_seen += (f.drops - self._last_drops) & 0xFFFF
        self._last_drops = f.drops
        self.drops_last = f.drops
        if f.is_user:
            self.users.append(user_words(f))
            return
        if f.is_desc:
            d = parse_desc(f)
            if d != self.desc or d["mode"] == 1:      # a repeat of the same free-run descriptor is not a restart
                self._next_idx = None
                self._ramp_last = {}
            self.desc = d
            self.types = d["types"]
            if self.desc["mode"] == 1:
                self._cap = (self.desc["trig_idx"], [])
            return
        if self.types is None:
            return                                  # joined mid-stream before a descriptor: cannot decode yet
        self.data_frames += 1
        if self._next_idx is not None and f.idx != self._next_idx:
            self.sample_gaps += 1
        self._next_idx = f.idx + f.nsamp
        rows = decode_samples(f, self.types)
        self.nsamples += len(rows)
        for c in self.ramp:
            mod = 1 << (16 * TYPE_WORDS[self.types[c]]); step = self.desc["decim"]; last = self._ramp_last.get(c)
            for r in rows:
                if last is not None:
                    d = (r[c] - last) % mod
                    if d == step: pass
                    elif d == 0: self.ramp_repeated += 1; self.ramp_by[c][1] += 1
                    elif d % step == 0 and d > step: self.ramp_missing += d // step - 1; self.ramp_by[c][0] += d // step - 1
                    else: self.ramp_other += 1; self.ramp_by[c][2] += 1
                last = r[c]
            self._ramp_last[c] = last
        if not self.keep:
            return
        if f.flags & F_TRIG and self._cap is not None:
            self._cap[1].extend(rows)
            if f.flags & F_LAST:
                self.captures.append(self._cap)
                self._cap = None
        else:
            for k, r in enumerate(rows):
                self.samples.append((f.idx + k, r))

    def result(self):
        return {"frames": self.frames, "data_frames": self.data_frames, "lost_frames": self.lost_frames,
                "dup_frames": self.dup_frames, "bad_crc": self.parser.bad_crc, "skipped_bytes": self.parser.skipped,
                "samples": self.nsamples, "dropped_samples": self.drops_last, "sample_gaps": self.sample_gaps,
                "captures": len(self.captures)}


def ramp_check(values, step, bits):
    """values: successive samples of a counter that should rise by step each time. Returns (missing, repeated, other)."""
    mod = 1 << bits
    missing = repeated = other = 0
    for a, b in zip(values, values[1:]):
        d = (b - a) % mod
        if d == step:
            continue
        if d == 0:
            repeated += 1
        elif d % step == 0 and d > step:
            missing += d // step - 1
        else:
            other += 1
    return missing, repeated, other


def write_csv(path, sess):
    with open(path, "w") as fh:
        n = len(sess.types) if sess.types else 0
        cols = ",".join("ch%d" % i for i in range(n))
        if sess.captures:            # triggered: one row per sample, 0 is the trigger sample
            fh.write("capture,from_trigger," + cols + "\n")
            for c, (trig_idx, rows) in enumerate(sess.captures):
                for k, row in enumerate(rows):
                    fh.write("%d,%d,%s\n" % (c, k - trig_idx, ",".join(repr(v) if isinstance(v, float) else str(v) for v in row)))
            return
        fh.write("sample," + cols + "\n")
        for idx, row in sess.samples:
            fh.write("%d,%s\n" % (idx, ",".join(repr(v) if isinstance(v, float) else str(v) for v in row)))


def stats_lines(sess):
    out = []
    if not sess.samples or not sess.types:
        return ["no samples"]
    for c in range(len(sess.types)):
        vals = [r[c] for _, r in sess.samples]
        mean = sum(vals) / len(vals)
        sd = (sum((v - mean) ** 2 for v in vals) / len(vals)) ** 0.5
        out.append("ch%d type %d: n %d min %s max %s mean %.3f sd %.3f" % (c, sess.types[c], len(vals), min(vals), max(vals), mean, sd))
    return out


# ---- the example's command channel (board/main.c) ----

def command(op, a=0, b=0):
    body = bytes([0x5A, ord(op)]) + struct.pack("<HH", a & 0xFFFF, b & 0xFFFF)
    return body + bytes([sum(body) & 0xFF])


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", nargs="?")
    ap.add_argument("--file")
    ap.add_argument("--baud", type=int, default=921600)
    ap.add_argument("--seconds", type=float, default=10.0)
    ap.add_argument("--csv")
    ap.add_argument("--stats", action="store_true")
    ap.add_argument("--check-ramp", type=int, metavar="CH", help="channel that should rise by the decimation each sample")
    ap.add_argument("--start", nargs=2, type=int, metavar=("DEC", "NCH"))
    ap.add_argument("--arm", nargs=2, type=int, metavar=("DEC", "NCH"))
    ap.add_argument("--stop", action="store_true")
    ap.add_argument("--rate-period", type=int, metavar="N", help="ePWM period register: interrupt rate = 120 MHz / (N + 1)")
    args = ap.parse_args(argv)
    sess = Session()
    if args.file:
        sess.feed(open(args.file, "rb").read())
    elif args.port:
        import serial
        ser = serial.Serial(args.port, args.baud, timeout=0.05)
        if args.stop or args.start or args.arm:
            ser.write(command("X")); time.sleep(0.3); ser.reset_input_buffer()
        if args.rate_period:
            ser.write(command("P", args.rate_period))
        if args.start:
            ser.write(command("S", *args.start))
        if args.arm:
            ser.write(command("A", *args.arm))
        end = time.monotonic() + args.seconds
        while time.monotonic() < end:
            d = ser.read(8192)
            if d:
                sess.feed(d, time.monotonic())
        ser.close()
    else:
        ap.error("give a port or --file")
    r = sess.result()
    print("frames %(frames)d (data %(data_frames)d) lost %(lost_frames)d repeated %(dup_frames)d bad-crc %(bad_crc)d skipped-bytes %(skipped_bytes)d "
          "samples %(samples)d dropped-by-chip %(dropped_samples)d frame-start-gaps %(sample_gaps)d captures %(captures)d" % r)
    if args.csv:
        write_csv(args.csv, sess)
    if args.stats:
        print("\n".join(stats_lines(sess)))
    if args.check_ramp is not None and sess.samples:
        t = sess.types[args.check_ramp]
        miss, rep, oth = ramp_check([row[args.check_ramp] for _, row in sess.samples], sess.desc["decim"], 16 * TYPE_WORDS[t])
        print("ramp ch%d step %d: missing %d repeated %d other %d over %d samples" % (args.check_ramp, sess.desc["decim"], miss, rep, oth, len(sess.samples)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
