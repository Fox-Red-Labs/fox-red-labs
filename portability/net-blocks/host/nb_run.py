#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Three runs of the network blocks image on the board: start nb_server.py, reset the board, hold the console
(nb_capture.py), and when the board prints 'NB: done' (or 'NB: server listening': the console shares one UART with the demo's own prints and a line can be lost) check its own HTTP server and mDNS from this computer.
Logs have addresses masked. Usage (from the repository top, HOME_SSID set for masking, the board running the image):
  nb_run.py <probe serial> <cert folder> <log folder> [runs]
The board's address is read from a file under the scratch folder named by NB_SCRATCH (never kept)."""
import os, re, signal, socket, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
CAP = os.path.join(HERE, 'nb_capture.py')
SERVER = os.path.join(HERE, '..', 'server', 'nb_server.py')

def mask(s, ip):
    return s.replace(ip, '<board>') if ip else s

def raw_http(ip, payload, wait=6.0):
    t0 = time.time(); s = socket.create_connection((ip, 80), timeout=4); s.settimeout(wait)
    try:
        if payload: s.sendall(payload)
        data = b''
        while True:
            d = s.recv(2048)
            if not d: break
            data += d
        closed = True
    except socket.timeout:
        closed = False
    except OSError:
        data = data if 'data' in dir() else b''; closed = True   # reset by the board counts as closed
    finally:
        s.close()
    return data.split(b'\r\n', 1)[0].decode('latin1'), closed, time.time() - t0

def host_checks(ip, out):
    def w(line): out.write(line + '\n'); out.flush()
    r = lambda p, **k: raw_http(ip, p, **k)
    st, _, dt = r(b'GET /status HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n'); w('HOST server /status -> %s in %.3f s' % (st, dt))
    st, _, dt = r(b'GET /nothing HTTP/1.1\r\nHost: x\r\n\r\n'); w('HOST server 404 path -> %s' % st)
    st, _, dt = r(b'POST /status HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n'); w('HOST server POST -> %s' % st)
    st, closed, dt = r(b'GET /status HTTP/1.1\r\nX-Pad: ' + b'a' * 900); w('HOST server oversize header -> status=%r closed=%s in %.2f s' % (st, closed, dt))
    st, closed, dt = r(b'GET /sta'); w('HOST server stalled request -> status=%r closed=%s in %.2f s (limit 3 s)' % (st, closed, dt))
    st, _, dt = r(b'GET /status HTTP/1.1\r\nHost: x\r\n\r\n'); w('HOST server still serving -> %s' % st)
    t0 = time.time()
    p = subprocess.Popen(['dns-sd', '-G', 'v4', 'cc35x1.local'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    time.sleep(6); p.send_signal(signal.SIGINT)
    try: txt = p.communicate(timeout=3)[0]
    except Exception: p.kill(); txt = ''
    found = ip in txt
    w('HOST mdns cc35x1.local resolves to the board -> %s (within 6 s)' % found)
    p = subprocess.Popen(['dns-sd', '-B', '_http._tcp', 'local'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    time.sleep(6); p.send_signal(signal.SIGINT)
    try: txt = p.communicate(timeout=3)[0]
    except Exception: p.kill(); txt = ''
    w('HOST mdns _http._tcp lists cc35x1-web -> %s (within 6 s)' % ('cc35x1-web' in txt))

def main():
    probe, certs, logdir = sys.argv[1:4]; runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    scratch = os.environ['NB_SCRATCH']; ipf = os.path.join(scratch, 'board.ip')
    os.makedirs(logdir, exist_ok=True)
    srv = subprocess.Popen([sys.executable, SERVER, certs], stdout=subprocess.DEVNULL)
    time.sleep(1)
    try:
        for n in range(1, runs + 1):
            if os.path.exists(ipf): os.remove(ipf)
            raw = os.path.join(scratch, 'run%d.raw' % n)
            cap = subprocess.Popen([sys.executable, CAP, '--port', '/dev/cu.usbmodem%s1' % probe, '--secs', '170', '--log', raw,
                                    '--reset-serial', probe, '--ip-file', ipf, '--keep-ips'])
            t0 = time.time(); done = False
            while time.time() - t0 < 160 and not done:
                time.sleep(2)
                if os.path.exists(raw): tx = open(raw, errors='replace').read(); done = 'NB: done' in tx or 'reconnect summary' in tx
            ip = open(ipf).read().strip() if os.path.exists(ipf) else ''
            with open(os.path.join(logdir, 'run%d-host-checks.log' % n), 'w') as hc:
                if done and ip: host_checks(ip, hc)
                else: hc.write('HOST checks not run: board did not print NB: done (done=%s)\n' % done)
            cap.wait()
            # masked copy: the board's and the computer's addresses and the network name never reach the kept file
            ips = set(re.findall(r'\b(?:\d{1,3}\.){3}\d{1,3}\b', open(raw, errors='replace').read()))
            txt = open(raw, errors='replace').read()
            keep = [l for l in txt.splitlines() if 'NB: dns' in l and ' ok addr=' in l and '<server>' not in l]   # public names: the answer is the evidence
            for a in sorted(ips, key=len, reverse=True):
                txt = '\n'.join(l if l in keep else l.replace(a, '<board>' if a == ip else ('<server>' if a == os.environ.get('SERVER_IP') else '<ip>')) for l in txt.splitlines())
            txt = re.sub(r'IPv6: [0-9A-Fa-f:]+', 'IPv6: <v6>', txt)
            open(os.path.join(logdir, 'run%d-console.log' % n), 'w').write(txt)
            print('run', n, 'done=', done)
    finally:
        srv.send_signal(signal.SIGTERM)

if __name__ == '__main__':
    main()
