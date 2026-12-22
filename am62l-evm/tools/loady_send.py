#!/usr/bin/env python3
"""Load a file into the AM62L EVM's RAM from the U-Boot prompt over UART A with `loady`, then optionally run it.
Usage: loady_send.py PORT FILE [--addr 0x82000000] [--go] [--log FILE]
  PORT may be a pty for the self-test (see --selftest: lrb on a pty plays U-Boot's receiver).
Needs am62l-evm/tools/uart_boot.py next to it (its Port and ymodem are reused, imported by path).
The board must be at `=> `. At 115200 baud a 100 kB image takes about 10 s."""
import os, sys, time, argparse, importlib.util
here = os.path.dirname(os.path.abspath(__file__))
ub = os.environ.get('UART_BOOT') or os.path.join(os.getcwd(), 'am62l-evm/tools/uart_boot.py')   # run from the repo root
spec = importlib.util.spec_from_file_location('uart_boot', ub); U = importlib.util.module_from_spec(spec); spec.loader.exec_module(U)

def load(p, data, name, addr, go, log):
    p.write(b'\r'); b = p.read(1.0)
    if not b.rstrip().endswith(b'=>'):
        raise SystemExit(f'no U-Boot prompt (got {b[-60:]!r})')
    p.write(f'loady {addr}\r'.encode())
    d = b''; t0 = time.time()
    while b'C' not in d and time.time() - t0 < 10:
        d += p.read(0.5)
    if b'C' not in d:
        raise SystemExit(f'no ymodem ping after loady (got {d[-80:]!r})')
    U.ymodem(p, data, name)
    tail = p.read(2.0).decode('latin1')
    print(tail)
    if f'{len(data):d}' not in tail and f'{len(data):x}' not in tail.lower():
        print('WARNING: U-Boot did not echo the byte count; check `printenv filesize`')
    if go:
        for c in ('dcache flush', 'icache flush', 'dcache off', 'icache off', f'go {addr}'):
            p.write((c + '\r').encode()); out = p.read(1.0 if c != f'go {addr}' else 0.5)
            print(out.decode('latin1'), end='')
if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('port'); ap.add_argument('file'); ap.add_argument('--addr', default='0x82000000')
    ap.add_argument('--go', action='store_true'); ap.add_argument('--log')
    a = ap.parse_args()
    data = open(a.file, 'rb').read()
    load(U.Port(a.port), data, os.path.basename(a.file), a.addr, a.go, a.log)
