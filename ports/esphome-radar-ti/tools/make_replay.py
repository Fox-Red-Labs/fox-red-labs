#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Re-encode the lab's recorded IWRL6432BOOST people-tracker walks into the byte stream the firmware sends.

  make_replay.py <walk.json> <out.bin> <expected.csv>
  make_replay.py --all          both walks of 2026-11-03 into tests/data/

Source: iwrl6432boost/live/runs/2026-11-03-walk-v1.json and -v2.json (recorded from a live board; track values are
rounded to 3 decimals by the recorder, and the recorder did not keep z velocity, acceleration or covariance, which are
written as 0). The bytes are NOT captured from a radar. Each frame is built here from the recorded tracks and points
in the layout that components/ti_mmwave_tracker/tracker_core.h reads, so a layout mistake common to this tool and the
parser would pass every check. Each frame carries the TLVs a real people-tracking frame carries: 1 (points), 7 (point
side info), 301 (compressed points), 308 (tracks, 112 bytes each), 309 (target index), 315 (presence, 2 bytes) and
319 (quick-eval parameters, 313 bytes; lengths of 315 and 319 as in iwrl6432boost/captures/2026-10-10-shipped-uart-60s.bin).
The frame is padded to a multiple of 32 bytes with NON-ZERO bytes (the SDK pads from an array it does not clear), and
the header fields version, platform and subframe are made up (the parser reads only length, frame number and numTLVs).
expected.csv holds what a correct parser must read back: frame,count,then id x y per target (sorted by id, as the
parser stores them), written from the JSON, not from the C++.
"""
import json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
MAGIC = bytes([2, 1, 4, 3, 6, 5, 8, 7])
VERSION, PLATFORM, SUBFRAME = 0x05040001, 0xA6432, 0xFFFFFFFF


def track(t):
    rec = struct.pack("<I9f", t["id"], t["x"], t["y"], t["z"], t["vx"], t["vy"], 0, 0, 0, 0)
    return rec + b"\0" * 64 + struct.pack("<f", 0.0) + struct.pack("<f", t["conf"])


def tlv(t, p):
    return struct.pack("<II", t, len(p)), p


def pad_bytes(n, k):
    # non-zero, deterministic, never 0x02 (so no byte pair can start a magic word)
    return bytes((((0xA5 + 7 * (i + k)) & 0xFF) | 0x10) for i in range(n))


def frame(n, pts, trks):
    tls = []
    if pts:
        tls.append(tlv(1, b"".join(struct.pack("<4f", x, y, z, d) for x, y, z, d, *_ in pts)))
        tls.append(tlv(7, b"".join(struct.pack("<hh", 100 + 7 * i, 30) for i in range(len(pts)))))
        tls.append(tlv(301, struct.pack("<ffffHH", 0.01, 0.01, 0.1, 0.1, len(pts), 0)
                       + b"".join(struct.pack("<hhhhBB", int(x * 100), int(y * 100), int(z * 100), int(d * 100), 40, 6)
                                  for x, y, z, d, *_ in pts)))
    if trks:
        tls.append(tlv(308, b"".join(track(t) for t in trks)))
    if pts:
        tls.append(tlv(309, bytes([255] * len(pts))))
    tls.append(tlv(315, bytes([1 if trks else 0, 1 if trks else 0])))
    tls.append(tlv(319, b"\0" * 312 + b"\1"))
    tl = b"".join(h + p for h, p in tls)
    total = 40 + len(tl)
    pad = -total % 32
    total += pad
    hdr = MAGIC + struct.pack("<8I", VERSION, total, PLATFORM, n, 0, len(pts), len(tls), SUBFRAME)
    return hdr + tl + pad_bytes(pad, n)


def convert(src, out_bin, out_csv):
    d = json.load(open(src))
    out, rows = bytearray(), []
    for f in d["frames"]:
        trks = sorted(f["tracks"], key=lambda t: t["id"])
        out += frame(f["frame"], f["points"], trks)
        rows.append("%d,%d" % (f["frame"], len(trks)) + "".join(",%d,%.3f,%.3f" % (t["id"], t["x"], t["y"]) for t in trks))
    open(out_bin, "wb").write(out)
    open(out_csv, "w").write("\n".join(rows) + "\n")
    return len(d["frames"]), len(out)


if __name__ == "__main__":
    if sys.argv[1:] == ["--all"]:
        root = os.path.abspath(os.path.join(HERE, "../../.."))
        os.makedirs(os.path.join(HERE, "../tests/data"), exist_ok=True)
        for v in ("v1", "v2"):
            n, sz = convert(os.path.join(root, "iwrl6432boost/live/runs/2026-11-03-walk-%s.json" % v),
                            os.path.join(HERE, "../tests/data/walk-%s-tracks.bin" % v),
                            os.path.join(HERE, "../tests/data/walk-%s-tracks.csv" % v))
            print("walk-%s: %d frames, %d bytes" % (v, n, sz))
    elif len(sys.argv) == 4:
        print(convert(*sys.argv[1:]))
    else:
        sys.exit(__doc__)
