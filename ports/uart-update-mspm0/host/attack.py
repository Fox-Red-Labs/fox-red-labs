#!/usr/bin/env python3
"""Try to get an image past the signed bootloader. Each try must be refused with the code named, and the good image must still run afterwards.
  python3 host/attack.py --serial <probe serial> --images out-signed --key out-signed/test.key
Run it on a board that already runs a confirmed, signed image (proof.py leaves one). SPDX-License-Identifier: BSD-3-Clause"""
import argparse, os, sys, tempfile
import mspm0_host                         # swaps in the G5187 reset; SIGN_KEY must not be set here
import uu, proof, sign_image
import lms_sign

p = argparse.ArgumentParser(); p.add_argument("--serial", required=True); p.add_argument("--images", default="out-signed"); p.add_argument("--key", required=True)
a = p.parse_args(); os.environ.get("SIGN_KEY") and sys.exit("unset SIGN_KEY: this script signs for itself")
img = {(v, s): open(f"{a.images}/app_v{v}_{s}.bin", "rb").read() for v in (1, 2) for s in "AB"}
other = os.path.join(tempfile.mkdtemp(), "other.key"); lms_sign.keygen(other, 10, 4)
L = uu.Link(a.serial); rs = uu.Resetter(a.serial)


def attempt(name, blob, version, want):
    h = proof.enter_update(L, rs); st = {}
    ok, why = uu.push(L, blob(h), version(h), st)
    got = "accepted" if ok else (why[1] if why[0] != "start" else int.from_bytes(why[1][1][:4], "little") if why[1] else None)
    proof.check(name, got == want, f"answer {got}, expected {want}")
    after = L.request("H"); after = uu.parse_hello(after[1]) if after and after[0] == "h" else None
    proof.check(name + ": the good version is kept", after is not None and after["running_version"] == h["running_version"])
    L.s.write(uu.frame("G")); b = uu.banners(proof.after(L, 1.5))
    proof.check(name + ": and it runs", len(b) >= 1 and b[0].get("hdr") == str(h["running_version"]) and b[0].get("boot") == "confirmed", str(b[:1]))


up = lambda h: h["running_version"] + 1
mine = lambda h: img[2, "AB"[h["target_slot"]]]
flip = lambda b, n: b[:n] + bytes([b[n] ^ 1]) + b[n + 1:]
try:
    attempt("no signature", mine, up, 7)
    attempt("signed with another key", lambda h: sign_image.sign(other, mine(h), up(h)), up, 7)
    good = {}
    def once(h):                          # one good signature, changed in different ways below; the frame and image CRCs are always right
        return good.setdefault((h["target_slot"], up(h)), sign_image.sign(a.key, mine(h), up(h)) if (h["target_slot"], up(h)) not in good else b"")
    attempt("one bit of the program changed, CRC made right again", lambda h: flip(once(h), 1000), up, 7)
    attempt("one bit of the signature changed", lambda h: flip(once(h), len(once(h)) - 100), up, 7)
    attempt("signed image sent under a higher version", once, lambda h: up(h) + 5, 7)
    attempt("image signed for the other slot", lambda h: sign_image.sign(a.key, img[2, "BA"[h["target_slot"]]], up(h)), up, 7)
    attempt("correctly signed image of the version already running", lambda h: sign_image.sign(a.key, mine(h), h["running_version"]), lambda h: h["running_version"], 8)
    attempt("correctly signed older image", lambda h: sign_image.sign(a.key, mine(h), h["running_version"] - 1), lambda h: h["running_version"] - 1, 8)
    h = proof.enter_update(L, rs); ok, why = uu.push(L, once(h), up(h), {})
    proof.check("the same image, unchanged, is accepted", ok, str(why)); b = uu.banners(proof.after(L, 3.5))
    proof.check("and starts as a trial", len(b) >= 1 and b[0].get("hdr") == str(up(h)) and b[0].get("boot") == "trial", str(b[:1]))
finally:
    rs.close()
proof.say("RESULT %s (%d fails)" % ("PASS" if proof.fails == 0 else "FAIL", proof.fails)); sys.exit(proof.fails)
