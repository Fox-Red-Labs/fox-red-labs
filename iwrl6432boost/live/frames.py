"""Build the radar's byte stream from a saved decoded run (runs/*.json), for tests with no radar.

The saved runs hold what radar_live.decode() read from a live board, not the bytes. This writes them back in the
layout radar_live reads: TLV 1 (points, float), 309 (track id of each point), 308 (tracks, 112 bytes) and 315.
So a test built on it checks the path after decoding, not the byte layout."""
import json, os, struct

import radar_live as rl


def encode(f):
    tls = []
    pts = f.get("points") or []
    if pts:
        tls.append((1, b"".join(struct.pack("<4f", *p[:4]) for p in pts)))
        tls.append((309, bytes((p[5] if len(p) > 5 and p[5] is not None else 255) for p in pts)))
    trks = f.get("tracks") or []
    if trks:
        tls.append((308, b"".join(struct.pack("<I9f", t["id"], t["x"], t["y"], t.get("z", 0), t.get("vx", 0),
                                              t.get("vy", 0), 0, 0, 0, 0) + b"\0" * 68
                                  + struct.pack("<f", t.get("conf", 0)) for t in trks)))
    tls.append((315, bytes([f.get("presence") or 0, 0])))
    body = b"".join(struct.pack("<II", t, len(p)) + p for t, p in tls)
    return rl.HDR.pack(rl.MAGIC, 0x05040001, rl.HDR.size + len(body), 0xA6432, f["frame"], 0, len(pts),
                       len(tls), 0) + body


def saved_runs(folder):
    """Yield (name, frames) for every recorded run and every phase of a recorded setup."""
    for n in sorted(os.listdir(folder)):
        if not n.endswith(".json"):
            continue
        d = json.load(open(os.path.join(folder, n)))
        if "frames" in d:
            if not isinstance(d["frames"], list):
                continue  # a summary that only counts frames (empty_soak.py)
            yield n[:-5], d["frames"]
            continue
        for phase in ("empty", "walk", "door", "seat"):
            if phase in d:
                yield f"{n[:-5]}-{phase}", d[phase]
