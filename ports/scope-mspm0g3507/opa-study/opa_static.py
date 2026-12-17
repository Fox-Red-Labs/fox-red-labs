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
import itertools
cfgs = list(itertools.product((0, 1), (1, 0), (20, 2)))     # (msel_open, gbw_high, sample cycles)
codes = list(range(2816, 4096, 64)) + [4095]
res = {}
cmd('S 0'); cmd('K 10')
for (mo, gb, sc) in cfgs:
    cmd('U %d' % mo); cmd('B %d' % gb); set_rri(0); cmd('W %d' % sc); cmd('C 13')
    for code in codes:
        cmd('D %d' % code); res[(mo, gb, sc, code)] = point('static msel_open=%d gbw_high=%d scomp=%d code=%d' % (mo, gb, sc, code), 4)[2]
cmd('U 0'); cmd('B 1'); cmd('W 20'); cmd('C 0')
for code in codes:
    cmd('D %d' % code); res[('direct', code)] = point('static direct code=%d' % code, 4)[2]
print('static transfer, mean ADC count; columns: msel_open,gbw_high,sample_cycles')
print('code  | direct | ' + ' | '.join('%d,%d,%2d' % c for c in cfgs))
for code in codes:
    print('%5d | %6.1f | ' % (code, res[('direct', code)]) + ' | '.join('%7.1f' % res[c + (code,)] for c in cfgs))
print('== dynamic: 1 kHz, amplitude 1500 codes, centre 2048, gain = recovered / swing')
cmd('S 1'); cmd('D 2048'); cmd('A 1500'); cmd('K 10')
for (mo, gb, sc) in cfgs:
    cmd('U %d' % mo); cmd('B %d' % gb); set_rri(0); cmd('W %d' % sc); cmd('C 13')
    m, p, d = point('dyn msel_open=%d gbw_high=%d scomp=%d' % (mo, gb, sc))
    print('msel_open=%d gbw_high=%d sample=%2d cyc : gain %.4f phase %.3f' % (mo, gb, sc, m / 1500.0, p))
cmd('U 0'); cmd('B 1'); cmd('W 20'); cmd('C 13'); set_rri(0)
print('== gain 2 (N-mux RTAP): the input stays inside the 2.2 V range while the output goes to the rail; mean ADC count against DAC code')
cmd('S 0'); cmd('G 1')
gcodes = list(range(1400, 2048, 32)) + [2047]
g2 = {}
for rri in (0, 1):
    set_rri(rri); cmd('C 13')
    for code in gcodes:
        cmd('D %d' % code); g2[(rri, code)] = point('gain2 rri=%d code=%d' % (rri, code), 4)[2]
print('code | input V (3.3 V) | output expected 2x | rri0 | rri1')
for code in gcodes:
    print('%4d | %.3f | %6.1f | %7.1f | %7.1f' % (code, code * 3.3 / 4096, 2 * code, g2[(0, code)], g2[(1, code)]))
cmd('G 0'); set_rri(0)
print('DONE')
