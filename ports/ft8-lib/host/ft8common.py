"""Shared helpers for the FT8 port: wav loading, the 12 kHz to RATE decimation, expected-list parsing, band logic."""
import re, wave
import numpy as np

SYMBOL = 0.160
TONE_SPAN = 7 * 6.25 + 6.25  # an FT8 signal spans 8 tones of 6.25 Hz


def load_wav12k(path):
    with wave.open(str(path)) as w:
        assert w.getframerate() == 12000 and w.getnchannels() == 1 and w.getsampwidth() == 2
        return np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(np.float64)


def decimate(x, factor, cutoff_hz, fs_in=12000, taps=255):
    """Windowed-sinc low-pass (Kaiser, beta 8) then keep every factor-th sample. Returns int16."""
    n = np.arange(taps) - (taps - 1) / 2
    fc = cutoff_hz / fs_in
    h = np.sinc(2 * fc * n) * 2 * fc * np.kaiser(taps, 8.0)
    h /= h.sum()
    y = np.convolve(x, h, mode="same")[::factor]
    return np.clip(np.rint(y), -32768, 32767).astype("<i2")


def prepare(path, rate):
    assert 12000 % rate == 0
    return decimate(load_wav12k(path), 12000 // rate, 0.49 * rate)


def parse_expected(txt):
    """upstream list: 'HHMMSS snr dt freq ~ text' -> [(freq, text)]"""
    out = []
    for line in open(txt).read().splitlines():
        if not line.strip():
            continue
        p = line.split()
        out.append((float(p[3]), " ".join(p[5:]) if p[4] == "~" else " ".join(p[4:])))
    return out


def band_edges(fmin, fmax):
    """The monitor keeps bins int(fmin*0.16) .. int(fmax*0.16)+1 (exclusive); a signal is in the band when all 8 tones fall inside."""
    lo = int(fmin * SYMBOL) / SYMBOL
    hi = (int(fmax * SYMBOL) + 1) / SYMBOL
    return lo, hi


def in_band(freq, fmin, fmax):
    lo, hi = band_edges(fmin, fmax)
    return freq >= lo and freq + TONE_SPAN <= hi


def norm(text):
    return re.sub(r"\s+", " ", text.strip())


def same_message(decoded, expected):
    """Upstream's lists come from WSJT-X, which appends a region and country to some CQ lines ('CQ R7IW LN35 EU Russia'). A decoded
    message equals an expected one when it is identical or is the expected text without up to three trailing annotation words."""
    if decoded == expected:
        return True
    e, d = expected.split(), decoded.split()
    return len(e) > len(d) and len(e) - len(d) <= 3 and e[:len(d)] == d and d[0] == "CQ"
