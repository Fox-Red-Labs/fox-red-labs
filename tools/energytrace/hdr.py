"""EnergyTrace HDR stream decoder (LP-XDS110ET and other XDS110 probes with hardware id 0x21 or 0x23).

Follows the decoder in CCStudio 21.0.1's libenergytraceccs (EnergyTrace_LPRF and
DecoderStateMachineLPRF), read from its disassembly on 2026-12-21:
  setup:   0x30 range, 0x31 digital mode, 0x1D [1][stream type][u32 Hz][0]; no supply command
           (hardware id 0x23: 3300 mV, range 0, digital mode 1, 48000 Hz, all fixed)
  calibrate (0x1E code -> i32 ticks, u32 n), loads in order: open (code 0), 2200 ohm (code 4),
           82 ohm (code 1) on range 0 or 36.865 ohm (code 2) on range 1
  stream:  header byte H, type H>>5, sub H&3
           0x21 config (u16 LE Hz); 0x60 analog block (seq, u16 LE byte count, 2 bytes, samples);
           0x61 digital block (seq, u16 LE count, 8-byte samples); 0x62 analog+digital
           (seq, u16 analog count, u16 digital count, data); 0x80 overcurrent; 0xA0-0xA3 pause (seq)
  sample:  4 bytes, 24-bit big-endian two's complement ADC code, then a status byte (unused)
  current: two calibration lines; a carried accumulator turns negative noise into the next sample
  time:    1/256 ms per analog sample (256 kSa/s); first 256 samples after start dropped
"""
import struct

DBL_MAX = 1.7976931348623157e308


def loads(rng):
    """[(ohms, calibrate code)] in the order the library measures them."""
    return [(DBL_MAX, 0), (2200.0, 4), (82.0, 1) if rng == 0 else (36.865, 2)]


def calib_lines(results, mv, rng):
    """results: [(ticks, n)] in loads() order -> [(slope nA per code, offset code), ...]."""
    pts = []
    for (ohms, _), (ticks, n) in zip(loads(rng), results):
        ticks = struct.unpack("<i", struct.pack("<I", ticks & 0xFFFFFFFF))[0]
        pts.append((ticks / n, 0.0 if ohms == DBL_MAX else mv * 1e6 / ohms))
    lines = [[(pts[i + 1][1] - pts[i][1]) / (pts[i + 1][0] - pts[i][0]), pts[i][0]] for i in range(len(pts) - 1)]
    lines[1][1] = lines[0][1] + (4e6 if rng == 0 else 2e7) / lines[0][0]
    return lines, pts


class HdrDecoder:
    """feed() USB chunks; collects currents in nA (one per analog sample) and counts records."""

    def __init__(self, lines, mv):
        self.lines, self.mv = lines, mv
        self.buf = bytearray(); self.acc = 0.0; self.skip = 256
        self.na = []; self.energy = 0.0; self.config_hz = None
        self.counts = {"analog_blocks": 0, "digital_blocks": 0, "both_blocks": 0, "overcurrent": 0,
                       "pause": 0, "config": 0, "bad_bytes": 0, "digital_samples": 0}

    def _sample(self, b0, b1, b2):
        raw = (b0 << 16) | (b1 << 8) | b2
        adc = raw - 0x1000000 if raw > 0x7FFFFF else raw
        slope = self.lines[1][0] if adc > self.lines[1][1] else self.lines[0][0]
        self.acc += adc - self.lines[0][1]
        if self.acc > 0:
            i = int(self.acc * slope) & 0xFFFFFFFF; self.acc = 0.0
        else:
            i = 0
        if self.skip:
            self.skip -= 1; return
        self.na.append(i)
        self.energy += (i / 1000.0) * (self.mv / 1000.0) * (1 / 256000.0) * 10   # 0.1 uJ units, as the library

    def _analog(self, data):
        for k in range(0, len(data) - len(data) % 4, 4):
            self._sample(data[k], data[k + 1], data[k + 2])

    def feed(self, chunk):
        b = self.buf; b += chunk; i = 0
        while i < len(b):
            h = b[i]; t, sub = h >> 5, h & 3
            if t == 1 and sub == 1:
                if i + 3 > len(b): break
                self.config_hz = b[i + 1] | (b[i + 2] << 8); self.counts["config"] += 1; i += 3
            elif t == 3 and sub in (0, 1):
                if i + 4 > len(b): break
                n = b[i + 2] | (b[i + 3] << 8); hdr = 6 if sub == 0 else 4
                if i + hdr + n > len(b): break
                data = bytes(b[i + hdr:i + hdr + n])
                if sub == 0:
                    self._analog(data); self.counts["analog_blocks"] += 1
                else:
                    self.counts["digital_blocks"] += 1; self.counts["digital_samples"] += n // 8
                i += hdr + n
            elif t == 3 and sub == 2:
                if i + 6 > len(b): break
                na = b[i + 2] | (b[i + 3] << 8); nd = b[i + 4] | (b[i + 5] << 8)
                if i + 6 + na + nd > len(b): break
                self._analog(bytes(b[i + 6:i + 6 + na])); self.counts["both_blocks"] += 1
                self.counts["digital_samples"] += nd // 8; i += 6 + na + nd
            elif t == 4 and sub == 0:
                self.counts["overcurrent"] += 1; i += 1
            elif t == 5:
                if i + 2 > len(b): break
                self.counts["pause"] += 1; self.acc = 0.0; self.skip = 0; i += 2
            else:
                self.counts["bad_bytes"] += 1; i += 1
        del b[:i]
