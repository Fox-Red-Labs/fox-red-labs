#!/usr/bin/env python3
"""Make an LMS key and sign files with it (RFC 8554, HSS with one level, SHA-256). Python standard library only. SPDX-License-Identifier: BSD-3-Clause
  lms_sign.py keygen <key file> [--height 5|10|15] [--w 1|2|4|8]     writes <key file> (secret) and <key file>.pub (60 bytes)
  lms_sign.py sign   <key file> <message file> <signature file>      uses up one of the key's 2^height signatures
  lms_sign.py verify <public key file> <message file> <signature file>
THE STATE MATTERS: each leaf may sign once. Signing twice with one leaf lets others forge signatures. The key file holds the next leaf number; it is written
and flushed to disk before the signature is made. Never copy a key file, restore it from a backup or keep it in version control."""
import argparse, fcntl, hashlib, json, os, secrets, struct, sys
P = {1: 265, 2: 133, 4: 67, 8: 34}; LS = {1: 7, 2: 6, 4: 4, 8: 0}; OT = {1: 1, 2: 2, 4: 3, 8: 4}; LT = {5: 5, 10: 6, 15: 7}
H = lambda *a: hashlib.sha256(b"".join(a)).digest()
u32 = lambda v: struct.pack(">I", v); u16 = lambda v: struct.pack(">H", v)


def digits(Q, w):
    s = sum((1 << w) - 1 - (b >> j & (1 << w) - 1) for b in Q for j in range(0, 8, w)) << LS[w]
    b = Q + u16(s)
    return [b[i * w // 8] >> (8 - w - i * w % 8) & (1 << w) - 1 for i in range(P[w])]


def chain(I, q, i, x, a, b):
    for j in range(a, b):
        x = H(I, u32(q), u16(i), bytes([j]), x)
    return x


def secret(k, q, i):                                                          # RFC 8554 Appendix A
    return H(k["I"], u32(q), u16(i), b"\xff", k["seed"])


def leaf(k, q):
    K = H(k["I"], u32(q), b"\x80\x80", *(chain(k["I"], q, i, secret(k, q, i), 0, (1 << k["w"]) - 1) for i in range(P[k["w"]])))
    return H(k["I"], u32((1 << k["h"]) + q), b"\x82\x82", K)


def tree(k):
    n = 1 << k["h"]; t = [b""] * n + [leaf(k, q) for q in range(n)]
    for r in range(n - 1, 0, -1):
        t[r] = H(k["I"], u32(r), b"\x83\x83", t[2 * r], t[2 * r + 1])
    return t


def public(k, root):
    return u32(1) + u32(LT[k["h"]]) + u32(OT[k["w"]]) + k["I"] + root


def signature(k, t, q, msg):
    C = secrets.token_bytes(32); Q = H(k["I"], u32(q), b"\x81\x81", C, msg); r = (1 << k["h"]) + q; path = []
    y = [chain(k["I"], q, i, secret(k, q, i), 0, a) for i, a in enumerate(digits(Q, k["w"]))]
    while r > 1:
        path.append(t[r ^ 1]); r >>= 1
    return u32(0) + u32(q) + u32(OT[k["w"]]) + C + b"".join(y) + u32(LT[k["h"]]) + b"".join(path)


def verify(pub, msg, sig):
    h = {v: a for a, v in LT.items()}[struct.unpack(">I", pub[4:8])[0]]; w = {v: a for a, v in OT.items()}[struct.unpack(">I", pub[8:12])[0]]; I = pub[12:28]
    if len(sig) != 4 + 40 + 32 * P[w] + 4 + 32 * h or sig[:4] != u32(0) or sig[8:12] != u32(OT[w]) or sig[44 + 32 * P[w]:48 + 32 * P[w]] != u32(LT[h]):
        return False
    q = struct.unpack(">I", sig[4:8])[0]
    if q >> h:
        return False
    Q = H(I, u32(q), b"\x81\x81", sig[12:44], msg); y = [sig[44 + 32 * i:76 + 32 * i] for i in range(P[w])]; path = sig[48 + 32 * P[w]:]
    x = H(I, u32((1 << h) + q), b"\x82\x82", H(I, u32(q), b"\x80\x80", *(chain(I, q, i, y[i], a, (1 << w) - 1) for i, a in enumerate(digits(Q, w))))); r = (1 << h) + q
    for i in range(h):
        s = path[32 * i:32 * i + 32]; x = H(I, u32(r >> 1), b"\x83\x83", *((s, x) if r & 1 else (x, s))); r >>= 1
    return x == pub[28:]


def new_key(h, w):
    return {"h": h, "w": w, "I": secrets.token_bytes(16), "seed": secrets.token_bytes(32)}


def keygen(path, h, w):
    k = new_key(h, w); t = tree(k)
    d = {"warning": "secret; one signature per leaf; never copy or restore this file", "h": h, "w": w, "I": k["I"].hex(), "seed": k["seed"].hex(), "root": t[1].hex(), "next": 0}
    with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f:   # never overwrites a key
        json.dump(d, f)
    open(path + ".pub", "wb").write(public(k, t[1]))


def sign(path, msg):
    with open(path, "r+") as f:
        fcntl.flock(f, fcntl.LOCK_EX)                                          # two signers at once must not take the same leaf
        d = json.load(f); q = d["next"]
        if q >= 1 << d["h"]:
            sys.exit("this key has no signatures left: make a new one")
        d["next"] = q + 1; f.seek(0); json.dump(d, f); f.truncate(); f.flush(); os.fsync(f.fileno())
        getattr(fcntl, "F_FULLFSYNC", None) and fcntl.fcntl(f, fcntl.F_FULLFSYNC)
    k = {"h": d["h"], "w": d["w"], "I": bytes.fromhex(d["I"]), "seed": bytes.fromhex(d["seed"])}; t = tree(k)
    if t[1].hex() != d["root"]:
        sys.exit("key file damaged: the tree does not give its root")
    s = signature(k, t, q, msg)
    return s, q, (1 << d["h"]) - q - 1


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); c = p.add_subparsers(dest="c", required=True)
    g = c.add_parser("keygen"); g.add_argument("key"); g.add_argument("--height", type=int, default=10, choices=LT); g.add_argument("--w", type=int, default=4, choices=P)
    for n in ("sign", "verify"):
        g = c.add_parser(n); g.add_argument("key"); g.add_argument("message"); g.add_argument("signature")
    a = p.parse_args()
    if a.c == "keygen":
        keygen(a.key, a.height, a.w); print(f"{a.key} (secret), {a.key}.pub; {1 << a.height} signatures")
    elif a.c == "sign":
        s, q, left = sign(a.key, open(a.message, "rb").read()); open(a.signature, "wb").write(s); print(f"signed with leaf {q}, {len(s)} bytes, {left} signatures left")
    else:
        ok = verify(open(a.key, "rb").read(), open(a.message, "rb").read(), open(a.signature, "rb").read()); print("OK" if ok else "BAD"); sys.exit(not ok)


if __name__ == "__main__":
    main()
