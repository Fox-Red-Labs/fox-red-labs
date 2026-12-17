#!/usr/bin/env python3
"""Reads logs/run-sw[1-3].txt and logs/run-hw[1-3].txt and prints the numbers the README quotes."""
import glob, os, re, statistics
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'logs'); CPU = 160e6
for v in ('sw', 'hw'):
    steady, swap, first, flip, wrong, trials = [], [], [], [], [], []
    ok_total = n_total = 0
    for f in sorted(glob.glob(f'{L}/run-{v}[0-9].txt')):
        t = open(f).read()
        m = re.search(r'RESULT \w+: (\d+) of (\d+) checks passed; swap ([\d.]+) s', t); ok_total += int(m.group(1)); n_total += int(m.group(2)); swap.append(float(m.group(3)))
        first += [int(x) for x in re.findall(r'PASS 1 signed v1 boots : \(.1\.0\.0., (\d+)', t)]
        steady += [int(x) for x in re.findall(r'TIMING \w+: boot_go cycles over \d+ resets: min \d+ median (\d+)', t)]
        flip += [int(x) for x in re.findall(r'PASS 3 one flipped bit refused.*?\(.2\.0\.0., (\d+)\)', t)]
        wrong += [int(x) for x in re.findall(r'PASS 4 wrong key refused.*?\(.2\.0\.0., (\d+)\)', t)]
        trials += [(float(a), int(b)) for a, b in re.findall(r'PASS 5\.\d reset ([\d.]+) s after BL start.*?booted \(.2\.0\.0., (\d+)\)', t)]
    st = int(statistics.median(steady)) if steady else 0
    print(f'{v}: {len(steady)} runs, {ok_total} of {n_total} checks passed')
    print(f'  steady boot_go cycles {steady} -> {st} = {st / CPU * 1000:.1f} ms at 160 MHz')
    print(f'  first boot (primary only) cycles {first}')
    print(f'  swap reset-to-boot-line {swap} s')
    print(f'  refusal boot cycles: flipped bit {flip}, wrong key {wrong}')
    inside = [t for t in trials if t[1] > st * 1.05]; after = [t for t in trials if t[1] <= st * 1.05]
    print(f'  resets in the swap trials: {len(trials)}; second boot longer than a steady boot (swap work left): {len(inside)}; swap already done: {len(after)}')
    print(f'  second-boot cycles min {min(c for _, c in trials)} max {max(c for _, c in trials)}')
