#!/usr/bin/env python3
"""The two values a correct board prints, worked out from the official known-answer files (no Ascon code involved).
  python3 host/expected.py [longest message, default 1024]            prints them
  python3 host/expected.py --check <log> [<log> ...]                  compares board logs (the longest message is read from each)"""
import pathlib, re, sys
A = pathlib.Path(__file__).resolve().parents[1] / "out-work/ascon-c"


def fnv(h, b):
    for x in b:
        h = ((h ^ x) * 16777619) & 0xFFFFFFFF
    return h


def expected(top):
    h = g = 2166136261; n = k = 0
    count = lambda first, size: bytes((first + i) & 255 for i in range(size))
    for c in (A / "crypto_aead/asconaead128/LWC_AEAD_KAT_128_128.txt").read_text().split("\n\n"):
        f = dict(re.findall(r"^(\w+) = ?(\w*)$", c, re.M))
        if "CT" not in f: continue
        pt, ad = bytes.fromhex(f["PT"]), bytes.fromhex(f["AD"])
        assert (len(pt), len(ad)) == divmod(n, 33) and pt == count(0x20, len(pt)) and ad == count(0x30, len(ad))
        assert bytes.fromhex(f["Key"]) == count(0, 16) and bytes.fromhex(f["Nonce"]) == count(16, 16)
        h = fnv(h, bytes.fromhex(f["CT"])); n += 1
    for c in (A / "crypto_hash/asconhash256/LWC_HASH_KAT_128_256.txt").read_text().split("\n\n"):
        f = dict(re.findall(r"^(\w+) = ?(\w*)$", c, re.M))
        if "MD" not in f or k > top: continue
        assert bytes.fromhex(f["Msg"]) == count(0, k)
        g = fnv(g, bytes.fromhex(f["MD"])); k += 1
    return f"ascon aead cases={n} fnv={h:08x} opened={n} refused={n}", f"ascon hash cases={k} fnv={g:08x}"


if "--check" in sys.argv:
    bad = 0
    for p in sys.argv[sys.argv.index("--check") + 1:]:
        t = pathlib.Path(p).read_text(); want = expected(int(re.search(r"max=(\d+)", t)[1]))
        ok = all(w in t for w in want) and "ERROR" not in t and "fb done" in t
        bad += not ok; print("ok  " if ok else "FAIL", p)
    sys.exit(bool(bad))
print("\n".join(expected(int(sys.argv[1]) if len(sys.argv) > 1 else 1024)))
