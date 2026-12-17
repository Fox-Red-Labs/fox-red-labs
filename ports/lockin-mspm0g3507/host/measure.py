#!/usr/bin/python3
# Drives the lock-in self-test firmware over the probe's serial port and writes the raw lines to a log.
# usage: measure.py <probe serial> <run number>    (the port is /dev/cu.usbmodem<probe serial>1; one process holds it open)
# The probe serial is an argument; it is never written into the log.
import sys, time, serial

serial_no, run = sys.argv[1], sys.argv[2]
log = open('logs/run%s.txt' % run, 'w')
ser = serial.Serial('/dev/cu.usbmodem%s1' % serial_no, 115200, timeout=2)

def out(s):
    log.write(s + '\n'); log.flush()

def cmd(c):
    ser.write((c + '\n').encode())
    t0 = time.time()
    while time.time() - t0 < 5:
        l = ser.readline().decode(errors='replace').strip()
        if l in ('OK', 'ERR'):
            out('> %s -> %s' % (c, l))
            if l == 'ERR': raise SystemExit('command refused: ' + c)
            return
    raise SystemExit('no answer to ' + c)

def windows(label, n):
    out('## ' + label)

    ser.write(('M %d\n' % n).encode())
    got, done = 0, False
    t0 = time.time()
    while time.time() - t0 < 60 + n:
        l = ser.readline().decode(errors='replace').strip()
        if not l: continue
        if l == 'OK': continue
        out(l)
        if l == 'DONE': done = True; break
    if not done: raise SystemExit('no DONE for ' + label)

# reset the chip: a new start-up for every run
ser.reset_input_buffer()
ser.write(b'R\n'); time.sleep(2.0)
ser.reset_input_buffer()
ser.write(b'I\n'); time.sleep(0.3)
out('## start of run %s' % run)
out(ser.read(400).decode(errors='replace').strip())

W = int(sys.argv[3]) if len(sys.argv) > 3 else 40

def setup(**kw):
    order = ['C', 'G', 'D', 'A', 'K', 'P', 'S']
    for k in order:
        if k in kw: cmd('%s %d' % (k, kw[k]))

# A. frequency sweep, OPA1 buffer path (chan 13), mid 2048, swing 1500 codes
for k in (5, 10, 20, 50, 100, 200):
    setup(C=13, G=0, D=2048, A=1500, K=k, P=0, S=1)
    windows('A freq chan=13 gain=0 k=%d amp=1500 mid=2048 offs=0' % k, W)
# A2. same on the direct DAC -> ADC channel 0 at three frequencies
for k in (10, 50, 200):
    setup(C=0, G=0, D=2048, A=1500, K=k, P=0, S=1)
    windows('A2 freq chan=0 gain=0 k=%d amp=1500 mid=2048 offs=0' % k, W)
# B. amplitude sweep at two frequencies, both paths
for ch in (13, 0):
    for k in (10, 100):
        for a in (100, 300, 600, 1000, 1250, 1500):
            setup(C=ch, G=0, D=2048, A=a, K=k, P=0, S=1)
            windows('B amp chan=%d gain=0 k=%d amp=%d mid=2048 offs=0' % (ch, k, a), W)
# C. known digital phase offsets
for p in (0, 45000, 90000, 180000, -90000, -45000):
    setup(C=13, G=0, D=2048, A=1500, K=10, P=p, S=1)
    windows('C phase chan=13 gain=0 k=10 amp=1500 mid=2048 offs=%d' % p, W)
# D. noise floor, stimulus off
for (ch, g, mid) in ((13, 0, 2048), (0, 0, 2048), (13, 5, 100), (13, 3, 400)):
    setup(C=ch, G=g, D=mid, A=0, K=10, P=0, S=0)
    windows('D noise chan=%d gain=%d mid=%d stim=off' % (ch, g, mid), 3 * W)
# E. gain steps, same DAC swing for both gains of a pair
for (mid, amp, gl) in ((400, 25, (0, 1, 2, 3)), (200, 12, (2, 3, 4)), (100, 6, (3, 4, 5))):
    for g in gl:
        setup(C=13, G=g, D=mid, A=amp, K=10, P=0, S=1)
        windows('E gain chan=13 gain=%d k=10 amp=%d mid=%d offs=0' % (g, amp, mid), W)
setup(C=13, G=0, D=2048, A=1000, K=10, P=0, S=1)
out('## end of run %s' % run)
