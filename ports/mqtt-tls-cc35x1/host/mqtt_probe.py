#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host-side stand-in for the board's client, to prove the broker and the test logic before the board runs it. Not the board.
  mqtt_probe.py <cert folder> good|wrongca|reconnect [--interval 30] [--publishes 10] [--port 8883] [--bad-port 8884]
Same steps as mqtt_tls_app.c: TLS 1.2, server certificate check ON (CA = ca.pem only), CONNECT, SUBSCRIBE, one PUBLISH per interval,
back-off 5, 10, 20, 40, then 60 s after a lost connection."""
import argparse, socket, ssl, sys, time

def log(*a): print(time.strftime('%H:%M:%S'), *a, flush=True)
def backoff(a): return 60 if a >= 4 else 5 << a
def s16(s): b = s.encode(); return len(b).to_bytes(2, 'big') + b
def pkt(first, body): return bytes([first, len(body)]) + body

def read_packet(c):
    h = c.recv(1)
    if not h: raise ConnectionError('closed')
    ln = c.recv(1)[0]
    body = b''
    while len(body) < ln:
        d = c.recv(ln - len(body))
        if not d: raise ConnectionError('closed')
        body += d
    return h[0] >> 4, body

def connect(folder, port, host='nbserver.local'):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_verify_locations(f'{folder}/ca.pem'); ctx.check_hostname = True; ctx.verify_mode = ssl.CERT_REQUIRED
    t0 = time.time(); raw = socket.create_connection(('127.0.0.1', port), 5); t1 = time.time()
    c = ctx.wrap_socket(raw, server_hostname=host); t2 = time.time()
    log(f'tls ok version={c.version()} suite={c.cipher()[0]} tcp_ms={int((t1-t0)*1000)} hs_ms={int((t2-t1)*1000)}')
    return c

def session(folder, port, interval, publishes, state):
    c = connect(folder, port); c.settimeout(0.5)
    c.sendall(pkt(0x10, b'\x00\x04MQTT\x04\x02' + (90).to_bytes(2, 'big') + s16('cc35x1-frl')))
    c.settimeout(5); t, b = read_packet(c); log('connack rc=%d' % b[1]); c.settimeout(0.5)
    c.sendall(pkt(0x82, b'\x00\x01' + s16('frl/cc35x1/cmd') + b'\x00'))
    nxt = time.time()
    while True:
        if time.time() >= nxt:
            pl = b'n=%d' % (state['pub'] + 1)
            c.sendall(pkt(0x30, s16('frl/cc35x1/up') + pl)); state['pub'] += 1
            log('published %d of %d' % (state['pub'], publishes)); nxt += interval
            if state['pub'] >= publishes and state['got']:
                c.sendall(b'\xe0\x00'); c.close(); return True
        try: t, b = read_packet(c)
        except socket.timeout: continue
        except (ConnectionError, OSError) as e: log('link lost', type(e).__name__); return False
        if t == 9: log('suback rc=%d' % b[2])
        elif t == 3:
            tl = int.from_bytes(b[:2], 'big'); state['got'] += 1; log('received', b[2:2 + tl].decode(), b[2 + tl:].decode())

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('folder'); ap.add_argument('mode', choices=['good', 'wrongca', 'reconnect'])
    ap.add_argument('--interval', type=float, default=30); ap.add_argument('--publishes', type=int, default=10)
    ap.add_argument('--port', type=int, default=8883); ap.add_argument('--bad-port', type=int, default=8884)
    a = ap.parse_args()
    if a.mode == 'wrongca':
        try: connect(a.folder, a.bad_port); log('wrong_ca result=NOT REFUSED'); return 1
        except ssl.SSLCertVerificationError as e: log('wrong_ca result=refused verify_code=%s' % e.verify_code, '|', e.verify_message); return 0
    state = {'pub': 0, 'got': 0}; tries = 0; done = False
    while not done and tries < 12:
        log('session try=%d' % (tries + 1))
        try: done = session(a.folder, a.port, a.interval, a.publishes, state)
        except (OSError, ssl.SSLError, ConnectionError) as e:
            log('session failed', type(e).__name__); done = False
        if not done:
            w = backoff(tries); tries += 1; log('backoff_s=%d' % w); time.sleep(w)
    log('finished done=%s published=%d received=%d tries=%d' % (done, state['pub'], state['got'], tries + (1 if done else 0)))
    return 0 if done else 1
sys.exit(main())
