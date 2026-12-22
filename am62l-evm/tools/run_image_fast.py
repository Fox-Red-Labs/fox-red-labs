#!/usr/bin/env python3
"""Faster run_image.py for the AM62L EVM bench queue (same log format, run steps only; what a test measures is unchanged).
Usage (repo root, so loady_send finds am62l-evm/tools/uart_boot.py):
  python3 -I run_image_fast.py PORT IMAGE.bin LOG [--listen S] [--reset-cmd CMD] [--catch S] [--tftp SERVERIP NAME]
    [--ethact NAME] [--addr 0x82000000]
1. Reach U-Boot. --catch S: send a space every 100 ms for up to S seconds, to stop the autoboot that follows the
   previous image's own reboot (the -rb images reboot at listen + 5 s; a watchdog image is reset by its test), without
   the trip through Linux. No prompt in S s, or a Linux login seen: run --reset-cmd (zreset.sh: wait for Linux ssh,
   systemctl reboot) and catch again for 90 s. Without --catch: --reset-cmd first, as run_image.py does.
2. Load. --tftp: `setenv autoload no; dhcp`, `tftpboot ADDR NAME` from SERVERIP (am62l-evm/tools/tftp_serve.py), then
   `crc32 ADDR SIZE` must equal the host's zlib CRC-32 of the file. Any failure: YMODEM over the console (loady_send).
3. dcache/icache flush and off, `go ADDR`, log every console byte with seconds since go for --listen seconds.
The log header adds `# reached U-Boot by catch|reset-cmd` and `# load tftp|ymodem (...)`.
Exit 0 when go was sent. Exit 3 when the reset command failed (zreset.sh NEEDS YOU)."""
import os, sys, time, argparse, hashlib, subprocess, zlib, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import loady_send as L

def catch(p, secs):
    p.write(b'\x03'); time.sleep(0.2)          # Ctrl-C: stops a U-Boot command still running (e.g. dhcp retries)
    t0 = time.time(); seen = b''
    while time.time() - t0 < secs:
        p.write(b' '); seen += p.read(0.1)
        if seen.rstrip().endswith(b'=>'):
            return True, seen
        if b'login:' in seen[-200:]:
            return False, seen
    return False, seen

def cmd(p, c, wait=1.0, until=b'=>'):
    p.write((c + '\r').encode()); out = b''; t0 = time.time()
    while time.time() - t0 < wait:
        out += p.read(0.2)
        if out.rstrip().endswith(until) and time.time() - t0 > 0.3:
            break
    return out.decode('latin1')

def tftp_load(p, data, server, name, addr, ethact):
    if ethact:
        cmd(p, f'setenv ethact {ethact}')
    cmd(p, 'setenv autoload no'); out = cmd(p, 'dhcp', 20)
    if 'DHCP client bound' not in out:
        return False, 'dhcp: ' + ' '.join(out.split())[-160:]
    cmd(p, f'setenv serverip {server}')
    out = cmd(p, f'tftpboot {addr} {name}', 30)
    m = re.search(r'Bytes transferred = (\d+)', out)
    if not m or int(m.group(1)) != len(data):
        return False, 'tftpboot: ' + ' '.join(out.split())[-160:]
    out = cmd(p, f'crc32 {addr} {len(data):x}', 5)
    want = f'{zlib.crc32(data) & 0xffffffff:08x}'
    if want not in out.lower():
        return False, f'crc32 mismatch (host {want}): ' + ' '.join(out.split())[-120:]
    return True, f'{len(data)} B from {server}, crc32 {want} matches'

def run(p, image, logpath, listen, reset_cmd, catch_s, tftp, ethact, addr):
    data = open(image, 'rb').read(); p.read(0.3)
    how = None
    if catch_s:
        ok, _ = catch(p, catch_s)
        if ok: how = 'catch'
    if not how:
        if reset_cmd:
            r = subprocess.run(reset_cmd, shell=True)
            if r.returncode != 0:
                sys.exit(3)
        ok, seen = catch(p, 90)
        if not ok:
            sys.exit('no U-Boot prompt in 90 s; last bytes: %r' % seen[-120:])
        how = 'reset-cmd'
    log = open(logpath, 'w')
    def w(s): log.write(s); log.flush()
    w(f'# image {os.path.basename(image)} {len(data)} bytes sha256 {hashlib.sha256(data).hexdigest()}\n# {time.strftime("%Y-%m-%d %H:%M:%S")} addr {addr}\n')
    w(f'# reached U-Boot by {how}\n')
    loaded = False
    if tftp:
        loaded, note = tftp_load(p, data, tftp[0], tftp[1], addr, ethact)
        w(f'# load tftp ({note})\n' if loaded else f'# tftp failed, falling back to ymodem ({note})\n')
        if not loaded:
            ok, _ = catch(p, 30)                   # back to a clean => before loady
            if not ok:
                sys.exit('no U-Boot prompt after the tftp attempt')
    if not loaded:
        t0 = time.time(); L.load(p, data, os.path.basename(image), addr, False, None)
        w(f'# load ymodem ({time.time() - t0:.1f} s)\n')
    for c in ('dcache flush', 'icache flush', 'dcache off', 'icache off'):
        p.write((c + '\r').encode()); p.read(0.5)
    p.write(f'go {addr}\r'.encode()); tgo = time.time(); w('# go sent\n')
    buf = b''
    while time.time() - tgo < listen:
        d = p.read(0.2)
        if not d: continue
        buf += d
        while b'\n' in buf:
            line, buf = buf.split(b'\n', 1)
            w(f'[{time.time() - tgo:8.3f}] ' + line.decode('latin1').rstrip('\r') + '\n')
    if buf: w(f'[{time.time() - tgo:8.3f}] ' + buf.decode('latin1') + '\n')
    w('# end of listen window\n')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('port'); ap.add_argument('image'); ap.add_argument('log')
    ap.add_argument('--listen', type=float, default=60); ap.add_argument('--reset-cmd'); ap.add_argument('--catch', type=float)
    ap.add_argument('--tftp', nargs=2, metavar=('SERVERIP', 'NAME')); ap.add_argument('--ethact')
    ap.add_argument('--addr', default='0x82000000')
    a = ap.parse_args()
    run(L.U.Port(a.port), a.image, a.log, a.listen, a.reset_cmd, a.catch, a.tftp, a.ethact, a.addr)
