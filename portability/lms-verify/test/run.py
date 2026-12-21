#!/usr/bin/env python3
"""Host tests of the LMS check. No board. Needs a C compiler.
  python3 test/run.py [--mbedtls <mbedtls>/tests/suites/test_suite_lms.data]     adds signatures made by pyhsslms, hash-sigs and hsslms
SPDX-License-Identifier: BSD-3-Clause"""
import pathlib, re, subprocess, sys, tempfile
T = pathlib.Path(__file__).resolve().parent; sys.path.insert(0, str(T.parent / "host"))
import lms_sign as L


def mbedtls_cases(text):
    """(name, message, signature, key, must pass) of each lms_verify_test line. They are plain LMS; HSS adds a 4-byte level word to both."""
    name = ""
    for l in text.splitlines():
        m = re.fullmatch(r'lms_verify_test:"(.*?)":"(.*?)":"(.*?)":(.*)', l)
        if m:
            yield name, bytes.fromhex(m[1]), bytes(4) + bytes.fromhex(m[2]), L.u32(1) + bytes.fromhex(m[3]), m[4] == "0"
        elif l and not l.startswith("#") and ":" not in l:
            name = l


def main():
    d = pathlib.Path(tempfile.mkdtemp()); cli = d / "cli"; fails = 0
    subprocess.run(["cc", "-O2", "-std=c99", "-Wall", "-Wextra", "-Wconversion", "-fsanitize=undefined", "-fno-sanitize-recover=all", str(T / "cli.c"), str(T.parent / "lms_verify.c"), "-o", str(cli)], check=True)
    subprocess.run(["cc", "-O3", "-std=c99", str(T / "cli.c"), str(T.parent / "lms_verify.c"), "-o", str(d / "fast")], check=True)

    def c(pub, msg, sig, *more):
        for n, v in (("p", pub), ("m", msg), ("s", sig)):
            (d / n).write_bytes(v)
        return subprocess.run([d / "fast" if more else cli, d / "p", d / "m", d / "s", *more], capture_output=True, text=True).stdout.strip()

    def say(name, ok, note=""):
        nonlocal fails; fails += not ok; print(("ok   " if ok else "FAIL ") + name + (": " + note if note else ""))
    for w in (4, 8, 1, 2):
        k = L.new_key(5, w); t = L.tree(k); pub = L.public(k, t[1])
        good = all(c(pub, m, s) == "1" and L.verify(pub, m, s) for q in (0, 1, 17, 31) for m in [bytes(range(q * 7 % 256)) * 3] for s in [L.signature(k, t, q, m)])
        say(f"height 5, W={w}: four leaves accepted", good)
        m = b"firmware"; s = L.signature(k, t, 9, m); r = c(pub, m, s, "flip"); say(f"height 5, W={w}: every bit flipped and two wrong lengths", r.endswith("accepted 0"), r)
        k2 = L.new_key(5, w); say(f"height 5, W={w}: another key refused", c(L.public(k2, L.tree(k2)[1]), m, s) == "0")
    top, low = L.new_key(5, 4), L.new_key(5, 8); tt, tl = L.tree(top), L.tree(low); m = b"two levels"; inner = L.public(low, tl[1])[4:]
    pub = L.u32(2) + L.public(top, tt[1])[4:]; s = L.u32(1) + L.signature(top, tt, 3, inner)[4:] + inner + L.signature(low, tl, 8, m)[4:]
    say("HSS with two levels accepted", c(pub, m, s) == "1"); say("HSS with two levels: a changed lower key refused", c(pub, m, s.replace(inner, inner[:-1] + bytes([inner[-1] ^ 1]))) == "0")
    if "--mbedtls" in sys.argv:
        for name, m, s, pub, good in mbedtls_cases(pathlib.Path(sys.argv[sys.argv.index("--mbedtls") + 1]).read_text()):
            say(name + (" accepted" if good else " refused"), c(pub, m, s) == ("1" if good else "0"))
    print("FAILED" if fails else "ALL OK"); return fails


if __name__ == "__main__":
    sys.exit(main())
