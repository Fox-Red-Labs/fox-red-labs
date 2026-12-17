# SPDX-License-Identifier: BSD-3-Clause
# OPA compression study driver. Run with a Python that has pyserial: /usr/bin/python3 opa_sweep.py <probe serial> <log file> [quick]
# Holds the probe's serial port open for the whole run. Writes every raw window line to the log and prints a summary table.
import sys, time, serial

port = '/dev/cu.usbmodem%s1' % sys.argv[1]
logf = open(sys.argv[2], 'w')
quick = len(sys.argv) > 3
s = serial.Serial(port, 115200, timeout=0.05)

def readlines(until, timeout):
    t0 = time.time(); buf = b''; out = []
    while time.time() - t0 < timeout:
        buf += s.read(4096)
        while b'\n' in buf:
            ln, buf = buf.split(b'\n', 1)
            ln = ln.decode(errors='replace').strip()
            if ln: out.append(ln)
            if ln in until or ln.startswith('ERR'): return out
    raise RuntimeError('timeout waiting for %r, got %r' % (until, out[-3:]))

def cmd(c, until=('OK',), timeout=3):
    s.write((c + '\n').encode())
    return readlines(until, timeout)

def set_rri(v):
    cmd('E %d' % v)
    line = ' '.join(cmd('I'))
    assert 'rri_reg=%d' % v in line, 'RRI did not stick: ' + line

def reset():
    s.reset_input_buffer(); s.write(b'R\n')
    readlines(('opa-study ready',), 5); time.sleep(0.3); s.reset_input_buffer()
def meas(n):
    s.write(('M %d\n' % n).encode())
    ls = readlines(('DONE',), 3 + n * 0.02)
    rows = [l.split() for l in ls if l.startswith('W ')]
    for l in ls: logf.write(l + '\n')
    return rows

def point(label, n=6):
    rows = meas(n)
    mag = [int(r[2]) / 256.0 for r in rows]; ph = [int(r[3]) / 1000.0 for r in rows]; dc = [int(r[6]) / 256.0 for r in rows]
    m = sum(mag) / len(mag); p = sum(ph) / len(ph); d = sum(dc) / len(dc)
    logf.write('# %s mag=%.3f phase=%.3f dc=%.3f\n' % (label, m, p, d))
    return m, p, d

def setup(chan, rri, scomp=None):
    cmd('C %d' % chan); set_rri(rri)
    if scomp: cmd('W %d' % scomp)

reset(); time.sleep(0.2); s.reset_input_buffer()
res = {}
codes = list(range(0, 4096, 128 if quick else 64)) + [4095]
print('== S1 static transfer: mean ADC count against DAC code, stimulus off')
cmd('S 0'); cmd('K 10')
for rri in (0, 1):
    for chan in (13, 0):
        setup(chan, rri)
        for code in codes:
            cmd('D %d' % code)
            m, p, d = point('S1 rri=%d chan=%d code=%d' % (rri, chan, code), 4)
            res[('S1', rri, chan, code)] = d
print('code   | direct rri0  opa rri0  err0 | direct rri1  opa rri1  err1')
for code in codes:
    a0 = res[('S1', 0, 0, code)]; b0 = res[('S1', 0, 13, code)]; a1 = res[('S1', 1, 0, code)]; b1 = res[('S1', 1, 13, code)]
    print('%5d  | %8.1f %8.1f %6.1f | %8.1f %8.1f %6.1f' % (code, a0, b0, b0 - a0, a1, b1, b1 - a1))

print('== S2 amplitude sweep at 1 kHz, centre 2048: gain = amplitude / DAC swing')
cmd('S 1'); cmd('D 2048'); cmd('K 10')
amps = [250, 500, 750, 1000, 1250, 1400, 1500, 1600, 1750, 2000]
for rri in (0, 1):
    for chan in (13, 0):
        setup(chan, rri)
        for a in amps:
            cmd('A %d' % a); m, p, d = point('S2 rri=%d chan=%d amp=%d' % (rri, chan, a)); res[('S2', rri, chan, a)] = (m / a, p)
print('amp   | opa rri0 gain  phase | direct rri0 gain | opa rri1 gain  phase | direct rri1 gain')
for a in amps:
    o0 = res[('S2', 0, 13, a)]; d0 = res[('S2', 0, 0, a)]; o1 = res[('S2', 1, 13, a)]; d1 = res[('S2', 1, 0, a)]
    print('%5d | %.4f %8.3f | %.4f | %.4f %8.3f | %.4f' % (a, o0[0], o0[1], d0[0], o1[0], o1[1], d1[0]))

print('== S3 offset sweep: amplitude 500 codes at 1 kHz, centre moved')
cmd('A 500')
mids = list(range(800, 3500, 200))
for rri in (0, 1):
    for chan in (13, 0):
        setup(chan, rri)
        for mid in mids:
            cmd('D %d' % mid); m, p, d = point('S3 rri=%d chan=%d mid=%d' % (rri, chan, mid)); res[('S3', rri, chan, mid)] = (m / 500.0, p)
print('mid   | opa rri0 gain | direct rri0 gain | opa rri1 gain | direct rri1 gain   (peak code = mid+500)')
for mid in mids:
    print('%5d | %.4f | %.4f | %.4f | %.4f' % (mid, res[('S3', 0, 13, mid)][0], res[('S3', 0, 0, mid)][0], res[('S3', 1, 13, mid)][0], res[('S3', 1, 0, mid)][0]))

print('== S4 frequency sweep at amplitude 1500 codes, centre 2048')
cmd('D 2048'); cmd('A 1500')
ks = [5, 10, 20, 50, 100, 200, 240]
for rri in (0, 1):
    for chan in (13, 0):
        setup(chan, rri)
        for k in ks:
            cmd('K %d' % k); m, p, d = point('S4 rri=%d chan=%d k=%d' % (rri, chan, k)); res[('S4', rri, chan, k)] = (m / 1500.0, p)
print('f_Hz  | opa rri0 gain phase | direct rri0 gain phase | opa rri1 gain phase | direct rri1 gain phase')
for k in ks:
    print('%5d | %.4f %7.3f | %.4f %7.3f | %.4f %7.3f | %.4f %7.3f' % ((k * 100,) + res[('S4', 0, 13, k)] + res[('S4', 0, 0, k)] + res[('S4', 1, 13, k)] + res[('S4', 1, 0, k)]))

print('== S5 ADC sample time (ADC clock 5 MHz: 2 cycles = 0.4 us, 20 cycles = 4 us), 1 kHz, amplitude 1500')
cmd('K 10')
for scomp in (2, 20):
    for rri in (0, 1):
        for chan in (13, 0):
            setup(chan, rri, scomp); m, p, d = point('S5 scomp=%d rri=%d chan=%d' % (scomp, rri, chan)); res[('S5', scomp, rri, chan)] = (m / 1500.0, p)
print('sample | opa rri0 | direct rri0 | opa rri1 | direct rri1')
for scomp in (2, 20):
    print('%2d cyc | %.4f %7.3f | %.4f | %.4f %7.3f | %.4f' % ((scomp,) + res[('S5', scomp, 0, 13)] + (res[('S5', scomp, 0, 0)][0],) + res[('S5', scomp, 1, 13)] + (res[('S5', scomp, 1, 0)][0],)))
cmd('W 20'); set_rri(0); cmd('C 13')
print('DONE')
