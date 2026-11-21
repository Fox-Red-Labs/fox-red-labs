#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Test server for the network building blocks: HTTP :8080, HTTPS :8443 (good cert) and :8444 (cert from another CA),
SNTP on UDP :12300. Usage: nb_server.py <cert folder from make_certs.sh>. Stop with Ctrl-C.
Paths: /time, /zero (empty body), /bytes/N, /cut (closes early), /chunked, /stall (never answers), else 404."""
import socket, ssl, struct, sys, threading, time
D = sys.argv[1]
NTP_OFF = 2208988800

def handle(c):
    try:
        c.settimeout(5); buf = b''
        while b'\r\n\r\n' not in buf:
            d = c.recv(1024)
            if not d: return
            buf += d
        path = buf.split(b' ')[1].decode()
        def send(status, body=b'', extra=''):
            c.sendall(('HTTP/1.1 %s\r\nConnection: close\r\nContent-Length: %d\r\n%s\r\n' % (status, len(body), extra)).encode() + body)
        if path == '/time': send('200 OK', str(int(time.time() * 1000)).encode())
        elif path == '/zero': send('200 OK')
        elif path.startswith('/bytes/'): send('200 OK', bytes(range(256)) * (int(path[7:]) // 256) + bytes(range(int(path[7:]) % 256)))
        elif path == '/cut': c.sendall(b'HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\nshort')
        elif path == '/chunked': c.sendall(b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n')
        elif path == '/stall': time.sleep(8)
        else: send('404 Not Found')
    except Exception:
        pass
    finally:
        try: c.close()
        except Exception: pass

def serve(port, cert=None):
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('0.0.0.0', port)); s.listen(8)
    ctx = None
    if cert:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain('%s/%s.pem' % (D, cert), '%s/%s.key' % (D, cert))
    while True:
        c, _ = s.accept()
        if ctx:
            try: c = ctx.wrap_socket(c, server_side=True)
            except Exception: continue
        threading.Thread(target=handle, args=(c,), daemon=True).start()

def sntp(port):
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(('0.0.0.0', port))
    while True:
        d, a = u.recvfrom(512)
        if len(d) < 48: continue
        t = time.time() + NTP_OFF; s = int(t); f = int((t - s) * 2**32)
        r = bytearray(48); r[0] = (0 << 6) | (4 << 3) | 4; r[1] = 2; r[2] = 6
        r[24:32] = d[40:48]; r[16:24] = struct.pack('>II', s, f); r[32:40] = struct.pack('>II', s, f); r[40:48] = struct.pack('>II', s, f)
        u.sendto(bytes(r), a)

for args in [(8080,), (8443, 'good'), (8444, 'bad')]:
    threading.Thread(target=serve, args=args, daemon=True).start()
threading.Thread(target=sntp, args=(12300,), daemon=True).start()
print('nb_server up: http 8080, https 8443/8444, sntp 12300', flush=True)
while True: time.sleep(3600)
