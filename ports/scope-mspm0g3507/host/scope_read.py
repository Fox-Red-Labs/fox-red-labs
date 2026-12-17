#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Read scope frames from the LP-MSPM0G3507 scope example (or from a file), check every CRC, write a CSV and, when matplotlib is already
installed, a PNG. Standard library only: the serial port is opened with termios and held open by this one process.

  python3 scope_read.py --port /dev/cu.usbmodem<probe serial>1 --send "C" --out capture        one capture: sends the command, reads the frames
  python3 scope_read.py --file raw.bin --out capture                                           frames saved earlier (every byte the port gave)

Frame format: see scope/scope.h. The parser looks for A5 5A, checks the length and the CRC-16/CCITT-FALSE, and on any failure moves one byte
on and looks again, so text lines and damaged frames between frames are skipped and counted, never trusted."""
import argparse, os, select, struct, sys, termios, time

SYNC = b'\xa5\x5a'
F_DESC, F_TRIG, F_LAST = 1, 2, 8


def crc16(data, crc=0xFFFF):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def frame_length(buf, p):
    """Length of the frame that starts at buf[p], or None when the header says something impossible. Needs 14 bytes."""
    nch, nsamp, wps, flags = buf[p + 4], buf[p + 5], buf[p + 6], buf[p + 7]
    if nch == 0 or nch > 8 or wps != 1:
        return None
    if flags & F_DESC:
        return 14 + nch + 15 + 2 - 0 if nsamp == 0 else None
    return 14 + 2 * nch * nsamp + 2


class Parser:
    """Feed bytes in any chunk size; frames() yields (header dict, payload words or descriptor dict) for every frame whose CRC is good."""
    def __init__(self):
        self.buf = bytearray(); self.skipped = 0; self.crc_errors = 0; self.frames_ok = 0; self.text = bytearray()

    def feed(self, data):
        self.buf += data
        out = []
        while True:
            p = self.buf.find(SYNC)
            if p < 0:
                keep = 1 if self.buf.endswith(SYNC[:1]) else 0       # a lone A5 at the end may be half a sync
                self._drop(len(self.buf) - keep); break
            if p:
                self._drop(p)
            if len(self.buf) < 14:
                break
            n = frame_length(self.buf, 0)
            if n is None:
                self._drop(1); continue
            if len(self.buf) < n:
                break
            body = bytes(self.buf[2:n - 2])
            want = self.buf[n - 2] | (self.buf[n - 1] << 8)
            if crc16(body) != want:
                self.crc_errors += 1; self._drop(1); continue
            f = bytes(self.buf[:n]); del self.buf[:n]
            self.frames_ok += 1
            out.append(decode(f))
        return out

    def _drop(self, n):
        if n <= 0:
            return
        self.skipped += n
        for b in self.buf[:n]:
            if 32 <= b < 127 or b in (10, 13):
                self.text.append(b)
        del self.buf[:n]


def decode(f):
    seq, nch, nsamp, wps, flags = struct.unpack_from('<HBBBB', f, 2)
    idx, drops = struct.unpack_from('<IH', f, 8)
    h = dict(seq=seq, nch=nch, nsamp=nsamp, flags=flags, idx=idx, drops=drops)
    if flags & F_DESC:
        p = 14 + nch
        mode, decim, trig_index = struct.unpack_from('<BHH', f, p)
        rate_hz, bits, frac_q8, window, trig_ch, edge = struct.unpack_from('<IBBHBB', f, p + 5)
        h.update(mode=mode, decim=decim, trig_index=trig_index, rate_hz=rate_hz, bits=bits, frac_q8=frac_q8, window=window,
                 trig_ch=trig_ch, edge=edge)
        return h, None
    return h, list(struct.unpack_from('<%dH' % (nch * nsamp), f, 14))


class Capture:
    def __init__(self):
        self.desc = None; self.rows = []; self.complete = False; self.errors = []; self.last_seq = None; self.drops = 0

    def add(self, h, words):
        if self.last_seq is not None and h['seq'] != (self.last_seq + 1) & 0xFFFF:
            self.errors.append('sequence jumped from %d to %d' % (self.last_seq, h['seq']))
        self.last_seq = h['seq']
        if h['flags'] & F_DESC:
            self.desc = h; self.rows = []; self.complete = False; return
        if self.desc is None:
            self.errors.append('data frame before a descriptor'); return
        if h['idx'] != len(self.rows):
            self.errors.append('frame starts at %d, expected %d' % (h['idx'], len(self.rows)))
        n = h['nch']
        for i in range(h['nsamp']):
            self.rows.append(words[i * n:(i + 1) * n])
        self.drops = h['drops']
        if h['flags'] & F_LAST:
            self.complete = True
            if len(self.rows) != self.desc['window']:
                self.errors.append('window is %d frames, descriptor said %d' % (len(self.rows), self.desc['window']))

    def time_us(self, i):
        """Time of row i in microseconds, 0 at the trigger crossing (the interpolated position between the frame before the trigger frame and it)."""
        d = self.desc
        step = d['decim'] * 1e6 / d['rate_hz']
        return (i - (d['trig_index'] - 1 + d['frac_q8'] / 256.0)) * step


def open_port(path, baud=921600):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = termios.IGNPAR; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
    a[4] = a[5] = baud                                   # macOS takes the number itself as the speed
    a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, a)
    termios.tcflush(fd, termios.TCIOFLUSH)
    return fd


def read_for(fd, seconds, parser, raw=None, stop=None):
    """Read from fd until `seconds` pass or stop(parser_output) is true. Returns the frames seen, in order."""
    t_end = time.time() + seconds; seen = []
    while time.time() < t_end:
        r, _, _ = select.select([fd], [], [], 0.02)
        if not r:
            continue
        data = os.read(fd, 65536)
        if raw is not None:
            raw += data
        got = parser.feed(data); seen += got
        if stop and stop(got):
            break
    return seen


def write_csv(cap, path):
    d = cap.desc
    with open(path, 'w') as f:
        f.write('# rate_hz=%d decim=%d bits=%d trig_ch=%d edge=%s trig_index=%d frac_q8=%d window=%d drops=%d\n' %
                (d['rate_hz'], d['decim'], d['bits'], d['trig_ch'], 'falling' if d['edge'] else 'rising', d['trig_index'], d['frac_q8'], d['window'], cap.drops))
        f.write('index,time_us,' + ','.join('ch%d' % c for c in range(d['nch'])) + '\n')
        for i, r in enumerate(cap.rows):
            f.write('%d,%.3f,%s\n' % (i, cap.time_us(i), ','.join(str(v) for v in r)))


def write_png(cap, path):
    try:
        import matplotlib
        matplotlib.use('Agg')
        import matplotlib.pyplot as plt
    except Exception:
        return False
    d = cap.desc
    t = [cap.time_us(i) for i in range(len(cap.rows))]
    fig, ax = plt.subplots(figsize=(9, 4))
    for c in range(d['nch']):
        ax.plot(t, [r[c] for r in cap.rows], marker='.', ms=3, lw=0.8, label='ch%d' % c)
    ax.set_xlabel('time from trigger (us)'); ax.set_ylabel('ADC counts (%d-bit)' % d['bits']); ax.grid(True, alpha=0.3); ax.legend()
    fig.tight_layout(); fig.savefig(path, dpi=110); plt.close(fig)
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--port'); ap.add_argument('--baud', type=int, default=921600)
    ap.add_argument('--send', default='C', help='command line to send before reading (default C)')
    ap.add_argument('--file', help='read frames from a file of raw bytes instead of a port')
    ap.add_argument('--out', default='capture', help='output prefix: <prefix>.csv and, with matplotlib installed, <prefix>.png')
    ap.add_argument('--timeout', type=float, default=5.0)
    a = ap.parse_args()
    p = Parser(); cap = Capture(); raw = bytearray()
    if a.file:
        data = open(a.file, 'rb').read(); frames = p.feed(data)
    elif a.port:
        fd = open_port(a.port, a.baud)
        try:
            os.write(fd, (a.send + '\n').encode())
            frames = read_for(fd, a.timeout, p, raw, stop=lambda g: any(h['flags'] & F_LAST for h, _ in g))
        finally:
            os.close(fd)
    else:
        ap.error('give --port or --file')
    for h, w in frames:
        cap.add(h, w)
    print('frames ok %d, crc errors %d, bytes skipped %d, sequence/length problems %d' % (p.frames_ok, p.crc_errors, p.skipped, len(cap.errors)))
    for e in cap.errors:
        print('  ' + e)
    if not cap.complete:
        print('no complete capture'); return 1
    write_csv(cap, a.out + '.csv'); print('wrote %s.csv (%d frames of %d channels)' % (a.out, len(cap.rows), cap.desc['nch']))
    print('wrote %s.png' % a.out if write_png(cap, a.out + '.png') else 'matplotlib not installed: no PNG')
    return 0


if __name__ == '__main__':
    sys.exit(main())
