#!/usr/bin/env python3
"""Drives the MCUboot port on an LP-MSPM33C321A over the back-channel UART and the XDS110 probe. One run = setup, boot v1, take v2,
refuse a flipped bit, refuse a wrong key, then reset the board at random points inside a swap. Prints one line per check and a pass count.
  python3 host/mcuboot_test.py --probe <serial> --variant sw|hw [--trials 8] [--seed N] [--timing-only]
Needs pyserial and the build output in out/ (build.sh). The serial port stays open for the whole run."""
import argparse, os, random, re, statistics, subprocess, sys, time
import serial

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); OUT = os.path.join(ROOT, 'out')
PRIMARY, SECONDARY = '0x10010000', '0x10030000'
XDSRESET = [p for p in ('/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset',) if os.path.exists(p)][0]

class Rig:
    def __init__(self, probe):
        self.probe = probe
        self.port = serial.Serial(f'/dev/cu.usbmodem{probe}1', 115200, timeout=0.05)
        self.t0 = time.time(); self.checks = []; self.reopens = 0
    def log(self, s): print(f'[{time.time() - self.t0:7.1f}] {s}', flush=True)
    def reset(self):
        subprocess.run([XDSRESET, '-s', self.probe, '-a', 'toggle', '-d', '50'], check=True, capture_output=True)
        return time.time()
    def load(self, *pairs):
        r = subprocess.run([os.path.join(HERE, 'ccs.sh'), self.probe, 'load', *pairs], capture_output=True, text=True)
        if r.returncode: raise SystemExit('load failed: ' + r.stdout + r.stderr)
    def drain(self):
        self.port.reset_input_buffer()
    def capture(self, until, timeout):
        """Read lines (with arrival times) until the regex `until` has matched a line or timeout; returns the lines."""
        end = time.time() + timeout; buf = b''; lines = []
        while time.time() < end:
            try:
                buf += self.port.read(256)
            except serial.SerialException:      # the probe's serial port can drop for a moment around a target reset: reopen it
                self.reopens += 1; time.sleep(0.5)
                for _ in range(20):
                    try: self.port.close(); self.port.open(); break
                    except (serial.SerialException, OSError): time.sleep(0.5)
            while b'\n' in buf:
                ln, buf = buf.split(b'\n', 1)
                s = ln.decode(errors='replace').strip()
                if s: lines.append((time.time(), s))
                if s and re.search(until, s): return lines
        return lines
    def check(self, name, ok, detail=''):
        self.checks.append(ok); self.log(('PASS ' if ok else 'FAIL ') + name + (' : ' + detail if detail else ''))

def boot_line(lines):
    for t, s in lines:
        m = re.match(r'BL boot slot=0x([0-9a-f]+) ver=(\d+\.\d+\.\d+)\+\d+ boot_go_cycles=(\d+) hash=(\w+)', s)
        if m: return t, m.group(2), int(m.group(3)), m.group(4)
    return None

def run(rig, variant, trials, rnd):
    img = os.path.join(OUT, 'img'); bl = os.path.join(OUT, f'bl-{variant}', 'bl.bin')
    rig.log(f'setup: bootloader {variant}, v1 in the primary slot')
    rig.load('0x10000000', bl, PRIMARY, f'{img}/v1.bin')
    rig.drain(); t_reset = rig.reset(); L = rig.capture(r'APP v\d tick 2', 15)
    b = boot_line(L); ticks = sum(1 for _, s in L if s.startswith('APP v1 tick'))
    rig.check('1 signed v1 boots', bool(b) and b[1] == '1.0.0' and ticks >= 3, f'{b[1:] if b else None}, {ticks} ticks')
    cyc_first = b[2] if b else 0

    rig.log('update: signed v2 written to the secondary slot')
    rig.load(SECONDARY, f'{img}/v2.bin')
    rig.drain(); t_reset = rig.reset(); L = rig.capture(r'APP v\d tick 2', 40)
    b = boot_line(L); start = next((t for t, s in L if s.startswith('BL start')), None)
    swap_s = (b[0] - start) if (b and start) else None
    v2 = bool(b) and b[1] == '2.0.0' and any(s.startswith('APP v2') for _, s in L)
    rig.check('2 bootloader takes signed v2 (swap)', v2, f'{b[1:] if b else None}, reset to BL boot line {swap_s:.2f} s' if swap_s else str(L[-3:]))
    rig.drain(); rig.reset(); L = rig.capture(r'APP v\d tick 1', 15); b2 = boot_line(L)
    rig.check('2b v2 still runs after the next reset, no second swap', bool(b2) and b2[1] == '2.0.0' and b2[2] < (b[2] if b else 0), f'boot_go {b2[2] if b2 else None} cycles against {b[2] if b else None} with the swap')
    steady_cycles = b2[2] if b2 else None

    for name, f, num in (('3 one flipped bit refused, v2 keeps running', 'v2-bitflip.bin', 3), ('4 wrong key refused, v2 keeps running', 'v2-wrongkey.bin', 4)):
        rig.log(f'update: {f} written to the secondary slot')
        rig.load(SECONDARY, f'{img}/{f}')
        rig.drain(); rig.reset(); L = rig.capture(r'APP v\d tick 1', 30)
        b = boot_line(L); err = [s for _, s in L if s.startswith('BL err')]
        ok = bool(b) and b[1] == '2.0.0' and any(s.startswith('APP v2') for _, s in L) and any('not valid' in s for s in err)
        rig.check(name, ok, f'{b[1:3] if b else None}, errors: {err}')
        rig.drain(); rig.reset(); L = rig.capture(r'APP v\d tick 1', 15); b = boot_line(L)
        rig.check(name.split(',')[0][:2] + 'b next reset: still v2, nothing swapped', bool(b) and b[1] == '2.0.0', str(b[1:3] if b else None))

    swap_s = swap_s or 3.0
    rig.log(f'reset during the swap: {trials} trials, reset at a random point in 0.05 to {swap_s:.1f} s after the first reset')
    for k in range(trials):
        rig.load(PRIMARY, f'{img}/v1.bin', SECONDARY, f'{img}/v2.bin')
        rig.drain(); t0 = rig.reset()
        delay = rnd.uniform(0.05, swap_s)
        L = rig.capture(r'NEVER', delay)
        seen_start = [t for t, s in L if s.startswith('BL start')]
        t_int = rig.reset()
        phase = f'{t_int - seen_start[0]:.2f} s after BL start' if seen_start else 'before BL start printed'
        L2 = rig.capture(r'APP v\d tick 2', 40); b = boot_line(L2); fail = [s for _, s in L2 if 'FAIL' in s]
        extra = ''
        if not b:      # a hang is a failure; try one more reset to see whether the chip recovers, and say so
            rig.drain(); rig.reset(); L3 = rig.capture(r'APP v\d tick 2', 40); b = boot_line(L3); extra = ' (needed another reset)'
        ok = bool(b) and b[1] in ('1.0.0', '2.0.0') and not fail and not extra
        rig.check(f'5.{k + 1} reset {phase}: a bootable image comes up', ok, f'delay {delay:.2f} s, booted {b[1:3] if b else None}{extra}')
        rig.drain(); rig.reset(); L4 = rig.capture(r'APP v\d tick 1', 15); b4 = boot_line(L4)
        rig.check(f'5.{k + 1}b after the swap finishes the image is v2', bool(b4) and b4[1] == '2.0.0', str(b4[1:3] if b4 else None))
    return steady_cycles, cyc_first, swap_s

def timing(rig, variant, n=10):
    """Boot time with the signature check: n resets of the steady state (v2 in the primary slot, nothing to swap)."""
    cycles = []
    for _ in range(n):
        rig.drain(); rig.reset(); L = rig.capture(r'APP v\d tick 0', 10); b = boot_line(L)
        if b: cycles.append(b[2])
    rig.log(f'TIMING {variant}: boot_go cycles over {len(cycles)} resets: min {min(cycles)} median {int(statistics.median(cycles))} max {max(cycles)}')
    return cycles

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--probe', required=True); ap.add_argument('--variant', choices=['sw', 'hw'], required=True)
    ap.add_argument('--trials', type=int, default=8); ap.add_argument('--seed', type=int, default=int(time.time()))
    ap.add_argument('--timing-only', action='store_true')
    a = ap.parse_args(); rnd = random.Random(a.seed)
    rig = Rig(a.probe); rig.log(f'variant {a.variant}, seed {a.seed}')
    if a.timing_only:
        timing(rig, a.variant); sys.exit(0)
    steady, first, swap_s = run(rig, a.variant, a.trials, rnd)
    cyc = timing(rig, a.variant)
    ok = sum(1 for c in rig.checks if c)
    rig.log(f'RESULT {a.variant}: {ok} of {len(rig.checks)} checks passed; swap {swap_s:.2f} s')
    if rig.reopens: rig.log(f'the serial port was reopened {rig.reopens} times')
    sys.exit(0 if ok == len(rig.checks) else 1)
