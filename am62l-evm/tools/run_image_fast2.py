#!/usr/bin/env python3
"""run_image_fast.py plus a fast YMODEM: U-Boot `loady ADDR BAUD` switches the console to BAUD for the transfer
(the console is an FTDI FT4232H, the SoC UART runs from 48 MHz: 3000000 and 1500000 divide exactly), and the
sender waits for each ACK byte instead of for 30 ms of silence. Same log format as run_image_fast.py.
Usage (repo root): python3 -I run_image_fast2.py PORT IMAGE.bin LOG [--listen S] [--reset-cmd CMD] [--catch S]
  [--baud 3000000] [--addr 0x82000000] [--until REGEX]
--until: stop listening REGEX-match + 0.5 s early (the image still reboots on its own schedule).
The log header adds `# load ymodem@BAUD (...)` and, at the end, `# timing catch X s, load Y s, listen Z s`."""
import os, sys, time, argparse, hashlib, subprocess, re, select, struct, fcntl, termios
BQ = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, BQ)
import run_image_fast as F          # catch(), cmd()
U = F.L.U                           # uart_boot: Port, frame, crc16, IOSSIOSPEED
SOH, STX, EOT, ACK, NAK, CAN = 1, 2, 4, 6, 0x15, 0x18

def setbaud(p, baud):
    termios.tcdrain(p.fd)
    fcntl.ioctl(p.fd, U.IOSSIOSPEED, struct.pack('i', baud))

def getc(p, timeout):
    if select.select([p.fd], [], [], timeout)[0]:
        return os.read(p.fd, 1)
    return b''

def wait_for(p, want, timeout):
    """Read until one of the bytes in `want` arrives; return it (b'' on timeout)."""
    end = time.time() + timeout; seen = b''
    while time.time() < end:
        c = getc(p, max(0.0, end - time.time()))
        if not c: break
        seen += c
        if c in want: return c, seen
    return b'', seen

def send(p, pkt, tries=10):
    for _ in range(tries):
        p.write(pkt)
        c, seen = wait_for(p, (bytes([ACK]), bytes([NAK]), bytes([CAN])), 2.0)
        if c == bytes([ACK]): return
        if c == bytes([CAN]): raise RuntimeError('receiver cancelled')
    raise RuntimeError('block not acknowledged')

def ymodem_fast(p, data, name):
    send(p, U.frame(0, f'{name}\0{len(data)}\0'.encode(), 128))
    wait_for(p, (b'C',), 0.05)                   # U-Boot's receiver sends no prompt 'C' here until its 2 s timeout; go on
    for i in range(0, len(data), 1024):
        send(p, U.frame(i // 1024 + 1, data[i:i + 1024], 1024))
    for _ in range(10):                          # EOT (U-Boot may NAK the first)
        p.write(bytes([EOT]))
        c, _ = wait_for(p, (bytes([ACK]), bytes([NAK])), 1.0)
        if c == bytes([ACK]): break
    wait_for(p, (b'C',), 1.0)
    send(p, U.frame(0, b'', 128), tries=2)       # end of batch

def loady(p, data, name, addr, baud):
    """Returns a note. Leaves the console at 115200 and U-Boot at its prompt."""
    p.write(b'\r'); out = p.read(0.3)
    if not out.rstrip().endswith(b'=>'): raise RuntimeError(f'no prompt before loady: {out[-60:]!r}')
    p.write(f'loady {addr} {baud}\r'.encode())
    c, seen = wait_for(p, (b'.',), 2.0)          # "## Switch baudrate to N bps and press ENTER ..."
    if b'Switch baudrate' not in seen: raise RuntimeError(f'no baud switch prompt: {seen[-80:]!r}')
    time.sleep(0.05); setbaud(p, baud); time.sleep(0.05)
    p.write(b'\r')
    c, seen = wait_for(p, (b'C',), 3.0)
    if c != b'C': raise RuntimeError(f'no ymodem ping at {baud}: {seen[-60:]!r}')
    ymodem_fast(p, data, name)
    # "## Total Size = 0x... = N Bytes" then "## Switch baudrate to 115200 bps and press ESC ..."
    end = time.time() + 3; tail = b''
    while time.time() < end and b'press ESC' not in tail:
        tail += p.read(0.1)
    time.sleep(0.05); setbaud(p, 115200); time.sleep(0.05)
    p.write(b'\x1b')
    tail2 = p.read(0.5)
    t = (tail + tail2).decode('latin1')
    m = re.search(r'Total Size\s*=\s*0x([0-9a-fA-F]+)', t)
    if not m or int(m.group(1), 16) != len(data):
        raise RuntimeError('size not echoed: ' + ' '.join(t.split())[-160:])
    return f'{len(data)} B echoed'

def run(a):
    p = U.Port(a.port); data = open(a.image, 'rb').read(); p.read(0.3)
    t0 = time.time(); how = None
    caught = b''
    if a.catch:
        ok, caught = F.catch(p, a.catch)
        if ok: how = 'catch'
    if not how:
        if a.reset_cmd and subprocess.run(a.reset_cmd, shell=True).returncode != 0: sys.exit(3)
        ok, seen = F.catch(p, 90)
        if not ok: sys.exit('no U-Boot prompt in 90 s; last bytes: %r' % seen[-120:])
        how = 'reset-cmd'
    tcatch = time.time() - t0
    log = open(a.log, 'w')
    def w(s): log.write(s); log.flush()
    w(f'# image {os.path.basename(a.image)} {len(data)} bytes sha256 {hashlib.sha256(data).hexdigest()}\n# {time.strftime("%Y-%m-%d %H:%M:%S")} addr {a.addr}\n')
    w(f'# reached U-Boot by {how}\n')
    if caught:
        txt = caught.decode('latin1').replace(' ', '')
        for key in ('FRLRB', 'BL1:', 'U-Boot SPL', 'Hit any key'):
            w(f'# catch saw {key!r}: {key.replace(" ", "") in txt}\n')
        w(f'# catch last bytes {caught[-60:]!r}\n')
    t1 = time.time()
    note = loady(p, data, os.path.basename(a.image), a.addr, a.baud)
    tload = time.time() - t1
    w(f'# load ymodem@{a.baud} ({tload:.1f} s, {note})\n')
    for c in ('dcache flush', 'icache flush', 'dcache off', 'icache off'):
        p.write((c + '\r').encode()); p.read(0.3)
    p.write(f'go {a.addr}\r'.encode()); tgo = time.time(); w('# go sent\n')
    buf = b''; stop = None; rx = re.compile(a.until.encode()) if a.until else None
    while time.time() - tgo < a.listen and (stop is None or time.time() < stop):
        d = p.read(0.1)
        if not d: continue
        buf += d
        while b'\n' in buf:
            line, buf = buf.split(b'\n', 1)
            w(f'[{time.time() - tgo:8.3f}] ' + line.decode('latin1').rstrip('\r') + '\n')
            if rx and stop is None and rx.search(line): stop = time.time() + 0.5
    if buf: w(f'[{time.time() - tgo:8.3f}] ' + buf.decode('latin1') + '\n')
    w('# end of listen window\n')
    w(f'# timing catch {tcatch:.1f} s, load {tload:.1f} s, listen {time.time() - tgo:.1f} s\n')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('port'); ap.add_argument('image'); ap.add_argument('log')
    ap.add_argument('--listen', type=float, default=60); ap.add_argument('--reset-cmd'); ap.add_argument('--catch', type=float)
    ap.add_argument('--baud', type=int, default=3000000); ap.add_argument('--addr', default='0x82000000')
    ap.add_argument('--until')
    run(ap.parse_args())
