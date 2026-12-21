#!/usr/bin/env python3
"""The signed bootloader's last step with a large image: how long it takes, then resets spread over it (signature check, header write, restart).
  python3 host/signed_end.py --serial <probe serial> --images out-signed/big --key out-signed/test.key [--resets 20]
After every reset a good image must start: the old confirmed one, or the new one as a trial. SPDX-License-Identifier: BSD-3-Clause"""
import argparse, os, re, sys, threading, time
os.environ["KEEP_CONSOLE"] = "1"     # the banner can arrive while the host still waits for a reply frame
import mspm0_host
import uu, proof, sign_image

p = argparse.ArgumentParser(); p.add_argument("--serial", required=True); p.add_argument("--images", required=True); p.add_argument("--key", required=True); p.add_argument("--resets", type=int, default=20)
a = p.parse_args(); img = {s: open(f"{a.images}/app_v2_{s}.bin", "rb").read() for s in "AB"}
L = uu.Link(a.serial); rs = uu.Resetter(a.serial); signed = {}


def send(delay=None):
    """One update. delay: seconds after the end frame at which the board is reset. Returns (header version, accepted, seconds in all, seconds in the end step)."""
    h = proof.enter_update(L, rs); k = (h["target_slot"], h["running_version"] + 1); st = {}; mark = {}
    if k not in signed:
        signed[k] = sign_image.sign(a.key, img["AB"[k[0]]], k[1])
        h = proof.enter_update(L, rs)                  # signing takes a second or two: ask again

    def on_ack(n):
        mark[n] = time.time()
        if n == -2 and delay is not None:
            threading.Timer(delay, rs.reset).start(); st["abort"] = True
    t0 = time.time(); ok, why = uu.push(L, signed[k], k[1], st, on_ack=on_ack); t1 = time.time()
    return h["running_version"], k[1], ok, t1 - t0, t1 - mark[-2], len(signed[k])


try:
    for n in range(3):
        old, new, ok, total, end, size = send(); b = uu.banners(proof.after(L, 4.0))
        proof.check(f"update {n + 1}", ok and bool(b) and b[0].get("boot") == "trial", f"{size} bytes with signature, {total:.3f} s in all, {end:.3f} s from the end frame to the answer, sig_us={b[0].get('sig_us') if b else None}")
    took = end; kept = 0
    for n in range(a.resets):
        d = (took + 0.08) * n / (a.resets - 1) - 0.0
        old, new, ok, *_ = send(max(0.0, d)); lines = proof.after(L, 2.6 if n % 2 else 1.4); m = [x for x in (re.search(r"hdr=(\d+) slot=. boot=(\S+)", l) for _, l in lines) if x]; got = {"hdr": m[-1][1], "boot": m[-1][2]} if m else {}   # the start of the line may be cut off
        good = (got.get("hdr"), got.get("boot")) in ((str(old), "confirmed"), (str(new), "trial")); kept += got.get("hdr") == str(old)
        proof.check(f"reset asked for {d:.3f} s after the end frame", good, f"version {got.get('hdr')} {got.get('boot')} (old {old}, new {new})")
    proof.say(f"old image kept {kept} times, new image started {a.resets - kept} times")
finally:
    rs.close()
proof.say("RESULT %s (%d fails)" % ("PASS" if proof.fails == 0 else "FAIL", proof.fails)); sys.exit(proof.fails)
