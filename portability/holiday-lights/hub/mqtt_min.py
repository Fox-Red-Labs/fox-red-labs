#!/usr/bin/env python3
"""A small MQTT 3.1.1 client on the standard library, for the lights hub (lights_hub.py --mqtt).

What it does: connect with an optional user, password and last will; publish at QoS 0, retained or not; subscribe at
QoS 0; keep the connection alive with pings; reconnect by itself, calling on_connect again each time.
What it does not do: QoS 1 or 2 publishing, TLS, MQTT 5. Use it on the home network only: the password, if any,
crosses the network unencrypted.

FakeBroker at the end is for tests: one client at a time on a local socket, it records what the client sends.
"""
import select, socket, struct, threading, time


def _str(x):
    b = x if isinstance(x, bytes) else str(x).encode()
    return struct.pack(">H", len(b)) + b


def _packet(first, body=b""):
    n = len(body); out = bytearray([first])
    while True:
        d = n % 128; n //= 128
        out.append(d | (0x80 if n else 0))
        if not n:
            return bytes(out) + body


def _read(sock, n):
    buf = b""
    while len(buf) < n:
        c = sock.recv(n - len(buf))
        if not c:
            raise ConnectionError("connection closed")
        buf += c
    return buf


def _read_packet(sock):
    first = _read(sock, 1)[0]; n = shift = 0
    while True:
        d = _read(sock, 1)[0]; n |= (d & 127) << shift; shift += 7
        if not d & 128:
            break
        if shift > 21:
            raise ConnectionError("bad packet length")
    return first, (_read(sock, n) if n else b"")


def _take(body, pos):
    n, = struct.unpack_from(">H", body, pos)
    return body[pos + 2:pos + 2 + n], pos + 2 + n


class Client:
    def __init__(self, host, port=1883, client_id="lights-hub", user=None, password=None, will=None, keepalive=30,
                 on_connect=None, on_message=None, log=None):
        """will: (topic, payload, retain) the broker publishes if this client vanishes. on_connect(client) runs after
        every connect, so subscriptions go there. on_message(topic, payload_bytes)."""
        self.host, self.port, self.client_id, self.user, self.password = host, port, client_id, user, password
        self.will, self.keepalive, self.on_connect, self.on_message = will, keepalive, on_connect, on_message
        self.log = log or (lambda m: print("mqtt:", m, flush=True))
        self.connected = False
        self.sock = None; self._stop = False; self._tx = threading.Lock(); self._last_tx = 0.0; self._said = None

    def start(self):
        threading.Thread(target=self._run, daemon=True).start()
        return self

    def _connect(self):
        s = socket.create_connection((self.host, self.port), timeout=10)
        flags = 0x02; payload = _str(self.client_id)
        if self.will:
            flags |= 0x04 | (0x20 if self.will[2] else 0); payload += _str(self.will[0]) + _str(self.will[1])
        if self.user is not None:
            flags |= 0x80; payload += _str(self.user)
            if self.password is not None:
                flags |= 0x40; payload += _str(self.password)
        s.sendall(_packet(0x10, _str("MQTT") + bytes([4, flags]) + struct.pack(">H", self.keepalive) + payload))
        first, body = _read_packet(s)
        if first >> 4 != 2 or len(body) < 2 or body[1] != 0:
            s.close()
            raise ConnectionError("the broker refused the connection (code %d)" % (body[1] if len(body) > 1 else -1))
        return s

    def _say(self, m):
        if m != self._said:
            self._said = m; self.log(m)

    def _run(self):
        wait = 1.0
        while not self._stop:
            s = None
            try:
                s = self._connect(); self.sock = s; self._last_tx = last_rx = last_ping = time.time(); self.connected = True; wait = 1.0
                self._say("connected to %s:%d" % (self.host, self.port))
                if self.on_connect:
                    self.on_connect(self)
                while not self._stop:
                    ready, _, _ = select.select([s], [], [], self.keepalive / 4.0)
                    now = time.time()
                    if now - last_rx > self.keepalive * 1.5:
                        raise ConnectionError("no answer from the broker")
                    if now - max(last_ping, min(last_rx, self._last_tx)) > self.keepalive / 2.0:
                        self._send(_packet(0xC0)); last_ping = now     # a broker answers publishes with nothing: ask it
                    if not ready:
                        continue
                    first, body = _read_packet(s); last_rx = time.time()
                    if first >> 4 == 3:
                        qos = (first >> 1) & 3
                        topic, pos = _take(body, 0)
                        if qos:
                            if qos == 1:
                                self._send(_packet(0x40, body[pos:pos + 2]))
                            pos += 2
                        if self.on_message:
                            try:                     # a bad message or a faulty handler must not end the connection loop
                                self.on_message(topic.decode(errors="replace"), body[pos:])
                            except Exception as e:
                                self._say("message on %s not handled: %r" % (topic.decode(errors="replace"), e))
            except (OSError, struct.error) as e:
                if not self._stop:
                    self._say("%s:%d: %s" % (self.host, self.port, e))
            finally:
                self.connected = False
                if s:
                    try: s.close()
                    except OSError: pass
            end = time.time() + wait; wait = min(wait * 2, 30.0)
            while not self._stop and time.time() < end:
                time.sleep(0.1)

    def _send(self, data):
        with self._tx:
            if self.sock is None:
                raise OSError("not connected")
            self.sock.sendall(data); self._last_tx = time.time()

    def publish(self, topic, payload, retain=False):
        """True when the packet was handed to the connection. False when there is none: the caller sends again later."""
        if not self.connected:
            return False
        try:
            self._send(_packet(0x31 if retain else 0x30, _str(topic) + (payload if isinstance(payload, bytes) else str(payload).encode())))
            return True
        except OSError:
            self.connected = False
            try: self.sock.close()
            except OSError: pass
            return False

    def subscribe(self, topic):
        try:
            self._send(_packet(0x82, b"\x00\x01" + _str(topic) + b"\x00"))
        except OSError:
            pass

    def wait(self, seconds=10.0):
        end = time.time() + seconds
        while not self.connected and time.time() < end:
            time.sleep(0.05)
        return self.connected

    def stop(self):
        """A clean goodbye: the broker does not publish the will."""
        self._stop = True
        if self.connected:
            try: self._send(_packet(0xE0))
            except OSError: pass
        try: self.sock.close()
        except (OSError, AttributeError): pass
        self.connected = False


class FakeBroker:
    """Tests only. Listens on 127.0.0.1 at a free port; .connects, .published and .subs record what clients sent."""
    def __init__(self):
        self.srv = socket.socket(); self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0)); self.srv.listen(4); self.port = self.srv.getsockname()[1]
        self.connects, self.published, self.subs, self.conn = [], [], [], None
        threading.Thread(target=self._accept, daemon=True).start()

    def _accept(self):
        while True:
            try:
                c, _ = self.srv.accept()
            except OSError:
                return
            threading.Thread(target=self._serve, args=(c,), daemon=True).start()

    def _serve(self, c):
        try:
            while True:
                first, body = _read_packet(c); kind = first >> 4
                if kind == 1:
                    _, pos = _take(body, 0); flags = body[pos + 1]; pos += 4
                    info = dict(keepalive=struct.unpack_from(">H", body, pos - 2)[0], will=None, user=None, password=None)
                    cid, pos = _take(body, pos); info["client_id"] = cid.decode()
                    if flags & 0x04:
                        t, pos = _take(body, pos); m, pos = _take(body, pos); info["will"] = (t.decode(), m.decode(), bool(flags & 0x20))
                    if flags & 0x80:
                        u, pos = _take(body, pos); info["user"] = u.decode()
                    if flags & 0x40:
                        p, pos = _take(body, pos); info["password"] = p.decode()
                    self.connects.append(info); self.conn = c; c.sendall(_packet(0x20, b"\x00\x00"))
                elif kind == 3:
                    t, pos = _take(body, 0); self.published.append((t.decode(), body[pos:].decode(), bool(first & 1)))
                elif kind == 8:
                    t, _ = _take(body, 2); self.subs.append(t.decode()); c.sendall(_packet(0x90, body[:2] + b"\x00"))
                elif kind == 12:
                    c.sendall(_packet(0xD0))
                elif kind == 14:
                    return
        except (OSError, struct.error, IndexError):
            pass
        finally:
            c.close()

    def send(self, topic, payload):
        self.conn.sendall(_packet(0x30, _str(topic) + payload.encode()))

    def drop(self):
        try:
            self.conn.shutdown(socket.SHUT_RDWR)    # wakes a thread blocked reading it (on Linux, close alone does not)
        except OSError:
            pass
        self.conn.close()

    def last(self, topic):
        for t, p, r in reversed(self.published):
            if t == topic:
                return p
        return None

    def wait(self, cond, seconds=3.0):
        end = time.time() + seconds
        while time.time() < end:
            if cond():
                return True
            time.sleep(0.01)
        return bool(cond())

    def close(self):
        self.srv.close()
        try: self.conn.close()
        except (OSError, AttributeError): pass
