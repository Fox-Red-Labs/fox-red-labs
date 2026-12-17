#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Board proof for the scope example: no wire, the DAC makes the signals. One process holds the probe's serial port open for the whole run.
   python3 measure.py <probe serial> <run number> <out dir>
Writes <out dir>/run<N>.txt (every measured number, one per line) and, for run 1, a CSV of a sine, a square and a ramp capture.
Standard library only (termios serial through scope_read.py); matplotlib is used for PNGs only if it is already installed."""
import math, os, sys, time, statistics
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scope_read as sr

serial_no, run, outdir = sys.argv[1], int(sys.argv[2]), sys.argv[3]
os.makedirs(outdir, exist_ok=True)
out = open(os.path.join(outdir, 'run%d.txt' % run), 'w')

def say(s=''):
    print(s); out.write(s + '\n'); out.flush()

class Dev:
    def __init__(self):
        self.fd = sr.open_port('/dev/cu.usbmodem%s1' % serial_no, 921600); self.p = sr.Parser()
    def _read(self, timeout, stop, on_frames=None):
        import select
        t_end = time.time() + timeout
        while time.time() < t_end:
            r, _, _ = select.select([self.fd], [], [], 0.01)
            if r:
                new = self.p.feed(os.read(self.fd, 65536))
                if on_frames and new:
                    on_frames(new)
            if stop():
                return
        raise RuntimeError('timeout; text so far: %r' % bytes(self.p.text[-200:]))
    def cmd(self, c, timeout=3.0):
        if c.startswith('V '):                      # the first V after a reset is sometimes not applied (Unknown why); a second one always is, so every V is sent twice
            self.cmd1(c, timeout)
        return self.cmd1(c, timeout)
    def cmd1(self, c, timeout=3.0):
        self.p.text.clear(); os.write(self.fd, (c + '\n').encode())
        self._read(timeout, lambda: b'OK\n' in self.p.text or b'ERR\n' in self.p.text)
        t = bytes(self.p.text).decode(errors='replace')
        if 'ERR' in t.split():
            raise RuntimeError('ERR for %r' % c)
        return t
    retries = 0
    def capture(self, decim=1, timeout=4.0):
        for attempt in range(4):
            try: return self.capture1(decim, timeout)
            except RuntimeError as e:
                if 'OVERWRITTEN' not in str(e): raise
                Dev.retries += 1                    # the CPU scan fell behind the ring; the window is dropped and the capture asked for again
        raise RuntimeError('OVERWRITTEN four times')
    def capture1(self, decim=1, timeout=4.0):
        self.p.text.clear(); t0 = time.time(); os.write(self.fd, ('C %d\n' % decim).encode())
        cap = sr.Capture()
        def on_frames(g):
            for h, w in g:
                cap.add(h, w)
        self._read(timeout, lambda: b'OK\n' in self.p.text or b'TIMEOUT' in self.p.text or b'OVERWRITTEN' in self.p.text, on_frames)
        t_host = time.time() - t0
        t = bytes(self.p.text).decode(errors='replace')
        if not cap.complete:
            raise RuntimeError('no capture: %r (errors %r)' % (t, cap.errors))
        if cap.errors:
            raise RuntimeError('capture errors %r' % cap.errors)
        tx = dict(kv.split('=') for l in t.split('\n') if l.startswith('TX ') for kv in l.split()[1:])
        return cap, {k: int(v) for k, v in tx.items()}, t_host
    def reset(self):
        os.write(self.fd, b'R\n'); time.sleep(0.8)
        self.p.text.clear(); self.p.buf.clear()
        os.write(self.fd, b'I\n'); t = self.cmd('I'); return t

def kv(line):
    return {k: int(v) for k, v in (x.split('=') for x in line.split()[1:])}

# ---------- fitting ----------
def fit3(x, fn):
    """least squares x ~ a cos(2 pi fn n) + b sin(2 pi fn n) + c; returns amplitude, phase, offset, residual rms"""
    n = len(x); w = 2 * math.pi * fn
    cs = [math.cos(w * i) for i in range(n)]; sn = [math.sin(w * i) for i in range(n)]
    scc = sum(c * c for c in cs); sss = sum(s * s for s in sn); scs = sum(c * s for c, s in zip(cs, sn)); sc = sum(cs); ss = sum(sn)
    sx = sum(x); sxc = sum(v * c for v, c in zip(x, cs)); sxs = sum(v * s for v, s in zip(x, sn))
    m = [[scc, scs, sc], [scs, sss, ss], [sc, ss, n]]; r = [sxc, sxs, sx]
    # solve 3x3 by Cramer's rule
    def det(a): return (a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]))
    d = det(m)
    sol = []
    for k in range(3):
        mk = [row[:] for row in m]
        for i in range(3): mk[i][k] = r[i]
        sol.append(det(mk) / d)
    a, b, c = sol
    res = math.sqrt(sum((v - (a * cc + b * s + c)) ** 2 for v, cc, s in zip(x, cs, sn)) / n)
    return math.hypot(a, b), math.atan2(-b, a), c, res

def fit4(x, fn0, span=0.004):
    lo, hi = fn0 * (1 - span), fn0 * (1 + span); g = (math.sqrt(5) - 1) / 2
    a, b = lo, hi; c = b - g * (b - a); d = a + g * (b - a)
    fc, fd = fit3(x, c)[3], fit3(x, d)[3]
    for _ in range(28):
        if fc < fd: b, d, fd = d, c, fc; c = b - g * (b - a); fc = fit3(x, c)[3]
        else: a, c, fc = c, d, fd; d = a + g * (b - a); fd = fit3(x, d)[3]
    f = (a + b) / 2
    return (f,) + fit3(x, f)

def col(cap, c): return [r[c] for r in cap.rows]

dev = Dev()
say('# run %d, %s' % (run, time.strftime('%Y-%m-%d')))
say(dev.reset().strip().replace(serial_no, '<serial>'))

def setup(bits, cyc, period):
    dev.cmd('A %d 1 %d %d' % (bits, cyc, period))
    t = dev.cmd('Q'); q = kv([l for l in t.split('\n') if l.startswith('Q ')][0]); return q

# ---------- 1. real sample rate ----------
say('## sample rate: the timer paces the ADC (TIMG0, 25 ns ticks); the trip rate is the ring (2,048 frames) round-trip time against SysTick (80 MHz), 64 trips')
say('## each rate is checked against a signal of known frequency: the 100 kHz DAC sine (10 cycles of a 100-point table at 1 Msps) is fitted over the 256-frame window (6 to 25 cycles) and its fitted frequency must come out at 100,000 Hz within 0.3 percent')
dev.cmd('V 0 10 100 1000 2048'); dev.cmd('T 0 2048 0 20 64 192')
rates = {}
for bits, cyc, per in [(12, 20, 80), (12, 2, 40), (12, 2, 30), (12, 2, 24), (12, 2, 20), (12, 2, 16), (12, 2, 14), (12, 2, 12), (12, 2, 10), (10, 2, 20), (8, 1, 20), (8, 1, 12), (8, 1, 8)]:
    try: q = setup(bits, cyc, per)
    except Exception as e: say('RATE bits=%d sample_cycles=%d period=%d no rate figure (%s)' % (bits, cyc, per, str(e)[:40])); continue
    try:
        dev.cmd('T 0 %d 0 %d 64 192' % (2048 >> (12 - bits), 20 >> (12 - bits)))
        cap, tx, th = dev.capture(); x = col(cap, 0)
        fn, amp, ph, off, res = fit4(x, 100000.0 / q['sps_per_ch'], 0.01)
        f_fit = fn * q['sps_per_ch']; ok = abs(f_fit / 100000.0 - 1) < 0.003 and res < 0.2 * amp
        say('RATE bits=%d sample_cycles=%d period_ticks=%d sps=%d trip_cycles_min=%d max=%d | capture fit: f=%.1f Hz residual_rms=%.2f counts amplitude=%.0f window=%d %s' % (
            bits, cyc, per, q['sps_per_ch'], q['min'], q['max'], f_fit, res, amp, len(x), 'VALID' if ok else 'NOT VALID'))
        if ok: rates[(bits, cyc, per)] = q['sps_per_ch']
    except Exception as e:
        say('RATE bits=%d sample_cycles=%d period_ticks=%d sps=%d trip_cycles_min=%d max=%d | no capture: %s' % (bits, cyc, per, q['sps_per_ch'], q['min'], q['max'], str(e).split(chr(39))[1] if chr(39) in str(e) else str(e)[:40]))
fs_max = max(rates.values())
say('RATE highest valid: %d samples per second' % fs_max)

# ---------- 2. trigger jitter ----------
say('## trigger jitter: 20 kHz DAC sine, 1,500 codes, 12-bit, 1 Msps (2 clocks sample time), rising edge at 2,048, hysteresis 100')
q = setup(12, 2, 40); fs1 = q['sps_per_ch']; dev.cmd('V 0 2 100 1500 2048'); dev.cmd('T 0 2048 0 100 100 400')
fracs, errs, idxs, hostt = [], [], set(), []
for i in range(150):
    cap, tx, th = dev.capture()
    d = cap.desc; x = col(cap, 0); ti = d['trig_index']
    idxs.add(ti)
    frac = d['frac_q8'] / 256.0
    c_chip = ti - 1 + frac
    pts = list(range(ti - 3, ti + 3)); mx = sum(pts) / 6; my = sum(x[p] for p in pts) / 6
    sl = sum((p - mx) * (x[p] - my) for p in pts) / sum((p - mx) ** 2 for p in pts)
    c_host = mx + (2048 - my) / sl
    fracs.append(frac); errs.append(c_chip - c_host); hostt.append(th)
    assert x[ti - 1] < 2048 <= x[ti], 'trigger frame is not the first at or past the level'
say('JITTER captures=%d trigger_index_values=%s (the trigger frame is always frame %d of the window)' % (len(fracs), sorted(idxs), sorted(idxs)[0]))
say('JITTER crossing position inside the trigger interval (frac): mean=%.3f std=%.3f min=%.3f max=%.3f samples  (a free-running sampler would give 0.500, 0.289)' % (
    statistics.mean(fracs), statistics.pstdev(fracs), min(fracs), max(fracs)))
say('JITTER chip interpolation minus host line fit: mean=%.4f std=%.4f max_abs=%.4f samples' % (statistics.mean(errs), statistics.pstdev(errs), max(abs(e) for e in errs)))
say('JITTER sample interval = %.3f us' % (1e6 / fs1))

# ---------- 3. highest sine frequency within 1 dB ----------
fs = rates[(12, 2, 20)]
say('## amplitude against frequency at %d samples per second: DAC table of 100 points at 1 Msps holding m cycles (f = m x 10 kHz), amplitude 1,000 codes, 12-bit' % fs)
setup(12, 2, 20); dev.cmd('T 0 2048 0 100 64 448')
resp = []
for m in [1, 2, 3, 4, 5, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34, 36, 38, 40]:
    dev.cmd('V 0 %d 100 1000 2048' % m); time.sleep(0.02)
    cap, tx, th = dev.capture()
    x = col(cap, 0); f_nom = 1e6 * m / 100.0
    fn, amp, ph, off, res = fit4(x, f_nom / fs)
    resp.append((m, f_nom, amp, fn * fs, res))
a_ref = resp[0][2]
best = None
say('f_hz  amp_counts  ratio_dB  sinc_dB(staircase)  corrected_dB  fit_f_hz  dac_rate_est_hz  residual_rms')
for m, f, amp, ffit, res in resp:
    db = 20 * math.log10(amp / a_ref); sinc = 20 * math.log10(math.sin(math.pi * f / 1e6) / (math.pi * f / 1e6)) if f else 0.0
    say('FREQ %7d %8.2f %7.2f %7.2f %7.2f %9.0f %9.0f %6.2f' % (f, amp, db, sinc, db - sinc, ffit, ffit * 100.0 / m, res))
    if db >= -1.0: best = f
say('FREQ highest tested frequency within 1 dB of the 10 kHz reading: %d Hz (raw); the staircase of the 1 Msps DAC alone reaches -1 dB at about 257,000 Hz' % best)

# ---------- 4. ENOB ----------
q = setup(12, 20, 80); fs = q['sps_per_ch']
say('## effective number of bits from a sine fit: DAC straight to ADC channel 0, 5 kHz (200-point table), 1,900 codes, 12-bit, 0.5 us sample time, %d samples per second, 1,000 frames' % fs)
dev.cmd('V 0 1 200 1900 2048'); dev.cmd('T 0 2048 0 100 100 900')
enobs, amps, ress = [], [], []
for i in range(20):
    cap, tx, th = dev.capture()
    x = col(cap, 0)
    fn, amp, ph, off, res = fit4(x, 5000.0 / fs, 0.003)
    sinad = 20 * math.log10((amp / math.sqrt(2)) / res)
    enob = (sinad - 1.76 + 20 * math.log10(4096 / (2 * amp))) / 6.02
    enobs.append(enob); amps.append(amp); ress.append(res)
say('ENOB captures=%d amplitude=%.1f counts residual_rms=%.3f counts (mean) SINAD=%.2f dB ENOB mean=%.3f median=%.3f min=%.3f max=%.3f bits' % (
    len(enobs), statistics.mean(amps), statistics.mean(ress), 20 * math.log10((statistics.mean(amps) / math.sqrt(2)) / statistics.mean(ress)),
    statistics.mean(enobs), statistics.median(enobs), min(enobs), max(enobs)))
q = setup(12, 2, 40); fs2 = q['sps_per_ch']; dev.cmd('T 0 2048 0 100 100 900')
cap, tx, th = dev.capture(); x = col(cap, 0)
fn, amp, ph, off, res = fit4(x, 5000.0 / fs2, 0.003)
say('ENOB at 1 Msps, 2 clocks sample time (one capture): residual_rms=%.3f counts' % res)

# ---------- 5. UART transfer ----------
say('## UART transfer of one buffer at 921,600 baud (chip: first byte pushed to FIFO empty and shifter idle; host: command sent to last frame read)')
setup(12, 20, 80); dev.cmd('V 0 2 100 1500 2048')
for pre, post, dec in [(256, 768, 1), (256, 768, 4), (100, 100, 1)]:
    dev.cmd('T 0 2048 0 100 %d %d' % (pre, post))
    ts, hs = [], []
    for i in range(5):
        cap, tx, th = dev.capture(dec); ts.append(tx['us']); hs.append(th)
    say('UART nch=1 frames_in_window=%d decim=%d bytes=%d chip_us min=%d max=%d  host_s min=%.3f  effective_bytes_per_s=%d' % (
        pre + post, dec, tx['bytes'], min(ts), max(ts), min(hs), tx['bytes'] * 1e6 / statistics.mean(ts)))

# ---------- 6. square, ramp, 8 bit, falling edge ----------
say('## signal shapes through the ADC')
q = setup(12, 2, 40); fs = q['sps_per_ch']; dev.cmd('T 0 2048 0 100 100 400')
dev.cmd('V 1 2 100 1000 2048'); cap, tx, th = dev.capture(); x = col(cap, 0)
if run == 1: sr.write_csv(cap, os.path.join(outdir, 'capture-square.csv')); sr.write_png(cap, os.path.join(outdir, 'capture-square.png'))
s = sorted(x); lo = statistics.median(s[:len(s) // 4]); hi = statistics.median(s[-len(s) // 4:])
say('SQUARE 20 kHz, DAC 1,048 and 3,048: ADC plateaus (median of lowest and highest quarter) %.1f and %.1f counts, difference %.1f (expected about %.1f)' % (lo, hi, hi - lo, 2000 * 0.9978))
dev.cmd('V 2 1 100 1500 2048'); cap, tx, th = dev.capture(); x = col(cap, 0)
if run == 1: sr.write_csv(cap, os.path.join(outdir, 'capture-ramp.csv')); sr.write_png(cap, os.path.join(outdir, 'capture-ramp.png'))
i0 = next(i for i, v in enumerate(x) if v > 700); i1 = next(i for i in range(i0, len(x)) if x[i] > 3400)
n = i1 - i0 + 1; mx = (i0 + i1) / 2; my = sum(x[i0:i1 + 1]) / n
slope = sum((i - mx) * (x[i] - my) for i in range(i0, i1 + 1)) / sum((i - mx) ** 2 for i in range(i0, i1 + 1))
rms = math.sqrt(sum((x[i] - (my + slope * (i - mx))) ** 2 for i in range(i0, i1 + 1)) / n)
say('RAMP 10 kHz, DAC 548 to 3,548 in 100 steps of 30 codes: ADC slope %.2f counts per us (expected %.2f), residual rms about the line %.1f counts (a 30-code staircase alone is 8.7)' % (
    slope * fs / 1e6, 30 * 0.9978, rms))
dev.cmd('V 0 2 100 1500 2048'); cap, tx, th = dev.capture(); x = col(cap, 0)
if run == 1: sr.write_csv(cap, os.path.join(outdir, 'capture-sine.csv')); sr.write_png(cap, os.path.join(outdir, 'capture-sine.png'))
q = setup(8, 1, 80); dev.cmd('V 0 2 100 1500 2048'); dev.cmd('T 0 128 0 8 100 300'); cap, tx, th = dev.capture(); x = col(cap, 0)
say('EIGHT-BIT mean %.1f (expect 2,037 / 16 = 127.3) min %d max %d (expect about 34 and 221), rate %d' % (statistics.mean(x), min(x), max(x), q['sps_per_ch']))
setup(12, 2, 40); dev.cmd('T 0 3000 1 100 100 400')
cap, tx, th = dev.capture()
say('FALLING edge at 3,000 on a 20 kHz sine: trigger frame value %d, frame before %d (expect value <= 3000 < previous)' % (cap.rows[cap.desc['trig_index']][0], cap.rows[cap.desc['trig_index'] - 1][0]))
say('capture retries after OVERWRITTEN: %d' % Dev.retries)
say('DONE')
