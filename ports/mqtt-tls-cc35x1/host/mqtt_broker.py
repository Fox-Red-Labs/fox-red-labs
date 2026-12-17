#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""A small MQTT 3.1.1 broker over TLS 1.2 for the LP-EM-CC35X1 test (QoS 0 only). Two ports: the real one (certificate from the
board's CA) and one whose certificate comes from another CA (the board must refuse it). After a SUBSCRIBE it sends one message to
the subscriber (the 'receive one' check). Logs lines without the client's address.
  mqtt_broker.py <cert folder> [--bind 127.0.0.1] [--port 8883] [--bad-port 8884]"""
import argparse, socket, ssl, sys, threading, time

def rlen(n):
    out = bytearray()
    while True:
        d = n % 128; n //= 128
        out.append(d | (0x80 if n else 0))
        if not n: return bytes(out)

def read_packet(c):
    h = c.recv(1)
    if not h: return None
    mul, ln = 1, 0
    while True:
        b = c.recv(1)
        if not b: return None
        ln += (b[0] & 0x7F) * mul
        if not b[0] & 0x80: break
        mul *= 128
    body = b''
    while len(body) < ln:
        d = c.recv(ln - len(body))
        if not d: return None
        body += d
    return h[0], body

def log(*a): print(time.strftime('%H:%M:%S'), *a, flush=True)

def serve_client(c, subs, lock, send_after):
    ver = c.version()
    log('client tls', ver, c.cipher()[0])
    me = {'c': c, 'topics': set()}
    try:
        while True:
            pk = read_packet(c)
            if pk is None: log('client closed'); break
            t, body = pk[0] >> 4, pk[1]
            if t == 1:
                c.sendall(b'\x20\x02\x00\x00'); log('CONNECT -> CONNACK 0')
            elif t == 8:
                pid = body[:2]; tl = (body[2] << 8) | body[3]; topic = body[4:4 + tl].decode()
                me['topics'].add(topic)
                with lock: subs.append(me)
                c.sendall(b'\x90\x03' + pid + b'\x00'); log('SUBSCRIBE', topic, '-> SUBACK 0')
                if send_after is not None:
                    def later(topic=topic):
                        time.sleep(send_after)
                        pl = b'hello from broker'; tb = topic.encode()
                        body = len(tb).to_bytes(2, 'big') + tb + pl
                        try: c.sendall(b'\x30' + rlen(len(body)) + body); log('sent one message to subscriber on', topic)
                        except OSError: pass
                    threading.Thread(target=later, daemon=True).start()
            elif t == 3:
                tl = (body[0] << 8) | body[1]; topic = body[2:2 + tl].decode(); pl = body[2 + tl:]
                log('PUBLISH', topic, len(pl), 'bytes', pl[:40].decode(errors='replace'))
            elif t == 12: c.sendall(b'\xd0\x00'); log('PINGREQ -> PINGRESP')
            elif t == 14: log('DISCONNECT'); break
    except (OSError, ssl.SSLError) as e:
        log('client error', type(e).__name__)
    finally:
        with lock:
            if me in subs: subs.remove(me)
        try: c.close()
        except OSError: pass

def listen(folder, name, bind, port, send_after):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(f'{folder}/{name}.pem', f'{folder}/{name}.key')
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind((bind, port)); s.listen(4)
    subs, lock = [], threading.Lock()
    log(f'listening port_tag={name} tls=1.2 cert={name}')
    while True:
        raw, _ = s.accept()
        try: c = ctx.wrap_socket(raw, server_side=True)
        except (ssl.SSLError, OSError) as e:
            log('handshake failed', type(e).__name__, str(e)[:80]); raw.close(); continue
        threading.Thread(target=serve_client, args=(c, subs, lock, send_after), daemon=True).start()

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('folder'); ap.add_argument('--bind', default='127.0.0.1')
    ap.add_argument('--port', type=int, default=8883); ap.add_argument('--bad-port', type=int, default=8884)
    ap.add_argument('--send-after', type=float, default=2.0)
    a = ap.parse_args()
    threading.Thread(target=listen, args=(a.folder, 'bad', a.bind, a.bad_port, a.send_after), daemon=True).start()
    listen(a.folder, 'good', a.bind, a.port, a.send_after)
