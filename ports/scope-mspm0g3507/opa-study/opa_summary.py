# SPDX-License-Identifier: BSD-3-Clause
# Reads logs/opa-sweep-run{1,2,3}.txt and logs/opa-static-run{1,2,3}.txt and prints the table used in OPA-COMPRESSION.md. python3 opa_summary.py <logs dir>
import sys, re, statistics
d = sys.argv[1]
def rows(fn, start, stop=None):
    t = open('%s/%s' % (d, fn)).read().split('\n'); out = []; on = False
    for l in t:
        if l.startswith(start): on = True; continue
        if on and stop and l.startswith(stop): break
        if on and '|' in l and re.match(r'^\s*\d', l): out.append(l)
    return out
def stat(vals): return '%.4f (runs %s, spread %.4f)' % (statistics.mean(vals), ' '.join('%.4f' % v for v in vals), max(vals) - min(vals))
print('S2 amplitude sweep, 1 kHz: gain through OPA1 buffer, RRI off then on; direct DAC to ADC for reference')
for amp in (1000, 1250, 1400, 1500, 1600, 1750, 2000):
    g = {0: [], 1: [], 2: []}
    for r in (1, 2, 3):
        for l in rows('opa-sweep-run%d.txt' % r, '== S2', '== S3'):
            f = l.replace('|', ' ').split()
            if int(f[0]) == amp: g[0].append(float(f[1])); g[1].append(float(f[4])); g[2].append(float(f[3]))
    print('amp %4d (peak code %4d): RRI off %s | RRI on %s | direct %s' % (amp, 2048 + amp, stat(g[0]), stat(g[1]), stat(g[2])))
print('S3 offset sweep, amplitude 500: gain (RRI off / RRI on), mean of 3 runs')
for mid in range(2400, 3500, 200):
    a = []; b = []
    for r in (1, 2, 3):
        for l in rows('opa-sweep-run%d.txt' % r, '== S3', '== S4'):
            f = l.replace('|', ' ').split()
            if int(f[0]) == mid: a.append(float(f[1])); b.append(float(f[3]))
    print('mid %4d peak %4d: RRI off %.4f RRI on %.4f' % (mid, mid + 500, statistics.mean(a), statistics.mean(b)))
print('S4 frequency sweep, amplitude 1500: gain and phase through OPA1 (RRI off | RRI on), mean of 3 runs')
for hz in (500, 1000, 5000, 10000, 20000, 24000):
    v = {k: [] for k in 'abcd'}
    for r in (1, 2, 3):
        for l in rows('opa-sweep-run%d.txt' % r, '== S4', '== S5'):
            f = l.replace('|', ' ').split()
            if int(f[0]) == hz: v['a'].append(float(f[1])); v['b'].append(float(f[2])); v['c'].append(float(f[5])); v['d'].append(float(f[6]))
    print('%5d Hz: off gain %.4f phase %.3f | on gain %.4f phase %.3f' % (hz, statistics.mean(v['a']), statistics.mean(v['b']), statistics.mean(v['c']), statistics.mean(v['d'])))
print('S5 sample time, 1 kHz, amplitude 1500: gain through OPA1 (RRI off | RRI on)')
for lab in (' 2 cyc', '20 cyc'):
    a = []; b = []
    for r in (1, 2, 3):
        for l in open('%s/opa-sweep-run%d.txt' % (d, r)):
            if l.startswith(lab): f = l.replace('|', ' ').split(); a.append(float(f[2])); b.append(float(f[5]))
    print('%s: off %.4f on %.4f' % (lab, statistics.mean(a), statistics.mean(b)))
print('Static clip: mean ADC count over DAC codes 3584..4095 (OPA1 buffer, RRI off), per configuration msel_open,gbw_high,sample cycles (ADC clock 5 MHz)')
cols = ['0,1,20', '0,1, 2', '0,0,20', '0,0, 2', '1,1,20', '1,1, 2', '1,0,20', '1,0, 2']
acc = {c: [] for c in cols}; direct = []
for r in (1, 2, 3):
    for l in rows('opa-static-run%d.txt' % r, 'code  |', '== dynamic'):
        f = [x.strip() for x in l.split('|')]
        if int(f[0]) >= 3584:
            direct.append(float(f[1]))
            for i, c in enumerate(cols): acc[c].append(float(f[2 + i]))
for c in cols: print('  %s: %.1f counts (direct DAC path over the same codes: %.1f)' % (c, statistics.mean(acc[c]), statistics.mean(direct)))
print('Gain 2 (RTAP), input inside the range, mean ADC count at DAC code 2047 (expected 4094): RRI off %s, RRI on %s' % (
    [l.split('|')[3].strip() for r in (1,) for l in rows('opa-static-run%d.txt' % r, 'code | input', None) if l.startswith('2047')],
    [l.split('|')[4].strip() for r in (1,) for l in rows('opa-static-run%d.txt' % r, 'code | input', None) if l.startswith('2047')]))
