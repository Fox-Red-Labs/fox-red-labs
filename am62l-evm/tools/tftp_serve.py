#!/usr/bin/env python3
"""Read-only TFTP server for loading Zephyr images into the AM62L EVM from U-Boot (`tftpboot`), instead of YMODEM
over the 115200-baud console (about 20 s per 80 kB; TFTP takes well under a second on the bench LAN).
Usage: tftp_serve.py ROOT [--port 69] [--bind 0.0.0.0]
Serves files under ROOT only (no writes, no paths outside ROOT, no symlinks out). RFC 1350 with the blksize (RFC 2348)
and tsize (RFC 2349) options U-Boot asks for. On macOS 10.14 and later a normal user may bind port 69.
One transfer at a time is enough for one board; each request gets its own socket (the TFTP TID).
Log: one line per request on stdout."""
import os, socket, struct, argparse, time

RRQ, WRQ, DATA, ACK, ERROR, OACK = 1, 2, 3, 4, 5, 6

def err(sock, addr, code, msg):
    sock.sendto(struct.pack('!HH', ERROR, code) + msg.encode() + b'\0', addr)

def parse_rrq(pkt):
    parts = pkt[2:].split(b'\0')
    name, mode = parts[0].decode('latin1'), parts[1].decode('latin1').lower()
    opts = {}
    for i in range(2, len(parts) - 1, 2):
        if parts[i]:
            opts[parts[i].decode('latin1').lower()] = parts[i + 1].decode('latin1')
    return name, mode, opts

def safe_path(root, name):
    p = os.path.realpath(os.path.join(root, name.lstrip('/')))
    return p if p.startswith(root + os.sep) and os.path.isfile(p) else None

def send_file(client, path, opts):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(1.0)
    data = open(path, 'rb').read()
    blk = 512; oack = {}
    if 'blksize' in opts:
        blk = max(8, min(int(opts['blksize']), 65464)); oack['blksize'] = str(blk)
    if 'tsize' in opts:
        oack['tsize'] = str(len(data))
    if 'timeout' in opts:
        oack['timeout'] = opts['timeout']
    def xfer(pkt, want):
        for _ in range(8):
            s.sendto(pkt, client)
            try:
                while True:
                    r, a = s.recvfrom(1024)
                    if a != client: continue
                    op, = struct.unpack('!H', r[:2])
                    if op == ERROR: return False
                    if op == ACK and struct.unpack('!H', r[2:4])[0] == want: return True
            except socket.timeout:
                continue
        return False
    if oack:
        pkt = struct.pack('!H', OACK) + b''.join(k.encode() + b'\0' + v.encode() + b'\0' for k, v in oack.items())
        if not xfer(pkt, 0):
            s.close(); return False
    n = 1; off = 0
    while True:
        chunk = data[off:off + blk]
        if not xfer(struct.pack('!HH', DATA, n & 0xFFFF) + chunk, n & 0xFFFF):
            s.close(); return False
        off += blk; n += 1
        if len(chunk) < blk:
            s.close(); return True

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('root'); ap.add_argument('--port', type=int, default=69)
    ap.add_argument('--bind', default='0.0.0.0')
    a = ap.parse_args(); root = os.path.realpath(a.root)
    srv = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); srv.bind((a.bind, a.port))
    print(f'tftp_serve: {root} on {a.bind}:{a.port}', flush=True)
    while True:
        pkt, client = srv.recvfrom(1024)
        if len(pkt) < 4: continue
        op, = struct.unpack('!H', pkt[:2])
        if op == WRQ:
            err(srv, client, 2, 'read-only server'); print(f'{time.strftime("%T")} {client[0]} WRQ refused', flush=True); continue
        if op != RRQ: continue
        try:
            name, _mode, opts = parse_rrq(pkt)
        except Exception:
            err(srv, client, 4, 'bad request'); continue
        path = safe_path(root, name)
        if not path:
            err(srv, client, 1, 'file not found'); print(f'{time.strftime("%T")} {client[0]} {name}: not found', flush=True); continue
        t0 = time.time(); ok = send_file(client, path, opts)
        print(f'{time.strftime("%T")} {client[0]} {name} {os.path.getsize(path)} B blksize={opts.get("blksize", 512)} '
              f'{"ok" if ok else "FAILED"} {time.time() - t0:.2f} s', flush=True)

if __name__ == '__main__':
    main()
