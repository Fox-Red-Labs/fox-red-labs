#!/usr/bin/python3
# Reads logs/run1..3.txt and prints the tables used in the README. Pure Python, no board. usage: analyze.py [logs dir]
import sys, re, math, os, collections
d = sys.argv[1] if len(sys.argv) > 1 else 'logs'
LSB_UV = 3.3e6 / 4096          # microvolts per ADC count if VDD = 3.300 V (not measured)
runs = {}
for r in (1, 2, 3):
    p = os.path.join(d, 'run%d.txt' % r)
    if not os.path.exists(p): continue
    sec = collections.OrderedDict(); cur = None
    for l in open(p):
        l = l.rstrip('\n')
        if l.startswith('## '): cur = l[3:]; sec[cur] = []
        elif l.startswith('W ') and cur:
            f = l.split(); sec[cur].append(dict(mag=int(f[2]) / 256.0, ph=int(f[3]) / 1000.0, i=int(f[4]) / 256.0, q=int(f[5]) / 256.0,
                dc=int(f[6]) / 256.0, var=int(f[7]) / 256.0, imean=int(f[8]), imax=int(f[9])))
    runs[r] = sec
def mean(x): return sum(x) / len(x)
def sd(x):
    m = mean(x); return math.sqrt(sum((v - m) ** 2 for v in x) / (len(x) - 1))
def kv(label):
    return dict(re.findall(r'(\w+)=(-?\d+)', label))
def wrap(a):
    while a > 180: a -= 360
    while a < -180: a += 360
    return a
def stats(label, key):
    vals = [mean([w[key] for w in runs[r][label]]) for r in runs]
    return vals
def pr(*a): print(*a)

labels = list(runs[1].keys())
pr('== A, A2: frequency sweep (amp 1500 DAC codes). Per run: mean amplitude / swing, mean phase, window-to-window sd of phase (deg)')
pr('%-34s %9s %9s %9s | %10s %10s %10s | %8s %8s %8s | %s' % ('point', 'gain r1', 'gain r2', 'gain r3', 'phase r1', 'phase r2', 'phase r3', 'sd r1', 'sd r2', 'sd r3', 'phase spread across runs (deg)'))
for lb in labels:
    if lb[:2] in ('A ', 'A2'):
        k = kv(lb); amp = int(k['amp'])
        g = [mean([w['mag'] for w in runs[r][lb]]) / amp for r in runs]
        p = [mean([wrap(w['ph']) for w in runs[r][lb]]) for r in runs]
        s = [sd([wrap(w['ph']) for w in runs[r][lb]]) for r in runs]
        pr('%-34s %9.5f %9.5f %9.5f | %10.4f %10.4f %10.4f | %8.4f %8.4f %8.4f | %.4f' % (lb.split(' amp')[0], *g, *p, *s, max(p) - min(p)))
pr()
pr('== B: amplitude sweep. gain = mean amplitude / DAC swing (3 runs); spread = max - min of the three run means')
for lb in labels:
    if lb.startswith('B '):
        k = kv(lb); amp = int(k['amp'])
        g = [mean([w['mag'] for w in runs[r][lb]]) / amp for r in runs]
        ph = [mean([wrap(w['ph']) for w in runs[r][lb]]) for r in runs]
        pr('%-48s %9.5f %9.5f %9.5f  spread %.5f   phase %.4f %.4f %.4f' % (lb.split(' mid')[0], *g, max(g) - min(g), *ph))
pr()
pr('== C: known digital phase offset P; reading minus (P - 90 deg), per run (deg)')
for lb in labels:
    if lb.startswith('C '):
        k = kv(lb); P = int(k['offs']) / 1000.0
        e = [wrap(mean([wrap(w['ph'] - (P - 90.0)) for w in runs[r][lb]])) for r in runs]
        pr('P=%8.1f deg  error r1 %.4f r2 %.4f r3 %.4f' % (P, *e))
pr()
pr('== D: noise floor, stimulus off. raw rms (counts) = sqrt(variance); lock-in amplitude mean (counts); both in microvolts at 3.3 V/4096')
for lb in labels:
    if lb.startswith('D '):
        rm = [math.sqrt(mean([w['var'] for w in runs[r][lb]])) for r in runs]
        la = [mean([w['mag'] for w in runs[r][lb]]) for r in runs]
        dc = [mean([w['dc'] for w in runs[r][lb]]) for r in runs]
        pr('%-40s rms %.3f %.3f %.3f cnt (%.0f uV) | lock-in mean %.4f %.4f %.4f cnt (%.1f uV) | dc %.1f' % (lb.split(' stim')[0], *rm, mean(rm) * LSB_UV, *la, mean(la) * LSB_UV, mean(dc)))
pr()
pr('== E: OPA gain steps. amplitude (counts) per run and consecutive ratio')
byset = collections.OrderedDict()
for lb in labels:
    if lb.startswith('E '):
        k = kv(lb); byset.setdefault((k['mid'], k['amp']), []).append((int(k['gain']), lb))
nominal = [1, 2, 4, 8, 16, 32]
for (mid, amp), lst in byset.items():
    pr('stimulus mid=%s amp=%s' % (mid, amp))
    prev = None
    for g, lb in lst:
        a = [mean([w['mag'] for w in runs[r][lb]]) for r in runs]
        line = '  gain idx %d (%2dx): amplitude %.2f %.2f %.2f' % (g, nominal[g], *a)
        if prev:
            ratio = [x / y for x, y in zip(a, prev[1])]
            nom = nominal[g] / nominal[prev[0]]
            line += '   ratio to idx %d: %.4f %.4f %.4f (nominal %g, error %+.2f%% %+.2f%% %+.2f%%)' % (prev[0], *ratio, nom, *[(x / nom - 1) * 100 for x in ratio])
        pr(line); prev = (g, a)
pr()
pr('== ISR cost (CPU cycles at 80 MHz), all windows of all runs')
im = [w['imean'] for r in runs for lb in runs[r] for w in runs[r][lb]]
ix = [w['imax'] for r in runs for lb in runs[r] for w in runs[r][lb]]
pr('mean per sample: min %d max %d; worst single sample (window end): max %d, min %d' % (min(im), max(im), max(ix), min(ix)))
