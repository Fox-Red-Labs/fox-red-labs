#!/usr/bin/env python3
"""Checks the Mac build's pixels against an independent decoder: Pillow (libjpeg-turbo). The reference itself is what is on trial here, so the board is not involved.
   check_pillow.py <jd_host_board binary> [--json out.json]
Full size: JPEGDEC with RGB8888 output (and with RGB565, expanded to 8 bits) against Pillow's decode, largest per-channel difference and mean difference.
Scaled: against Pillow's own scaled decode (libjpeg DCT scaling through Image.draft), because that is the nearest independent decoder; the two do not use the
same scaling method, so a larger difference there is the scaling methods differing, not an error."""
import json, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image
exe = sys.argv[1]; here = Path(__file__).resolve().parent.parent; imgs = here / "images"
def dump(name, opts, pix):
    with tempfile.NamedTemporaryFile(suffix=".raw") as f:
        subprocess.run([exe, "dump", name, str(opts), str(pix), f.name], check=True, capture_output=True)
        raw = open(f.name, "rb").read()
    hdr, _, body = raw.partition(b"\n"); w, h, bpp = map(int, hdr.split())
    return np.frombuffer(body, dtype=np.uint8).reshape(h, w, bpp)
def pillow(name, scale, mode):
    im = Image.open(imgs / f"{name}.jpg")
    if scale > 1: im.draft(mode, ((im.width + scale - 1) // scale, (im.height + scale - 1) // scale))
    return np.asarray(im.convert(mode)).astype(int), im.size
def djpeg(name, scale, mode):   # the same libjpeg-turbo, driven by its command-line tool with the plain chroma upsampling JPEGDEC uses (-nosmooth)
    args = ["djpeg", "-nosmooth"] + (["-scale", f"1/{scale}"] if scale > 1 else []) + ([] if mode == "RGB" else ["-grayscale"])
    p = subprocess.run(args + [str(imgs / f"{name}.jpg")], check=True, capture_output=True).stdout
    return np.asarray(Image.open(__import__("io").BytesIO(p)).convert(mode)).astype(int)
out = []
for name, mode in (("tulips", "RGB"), ("st_peters", "RGB"), ("zebra", "RGB"), ("base_160x120", "RGB"), ("rst_odd_157x93", "RGB"), ("grey_160x120", "L")):
    for scale in (1, 2, 4, 8):
        opts = 0 if scale == 1 else scale
        ref, sz = pillow(name, scale, mode)
        if mode == "RGB":
            a = dump(name, opts, 2)[..., :3].astype(int)   # RGB8888
            r565 = dump(name, opts, 0)
            v = r565[..., 0].astype(int) | (r565[..., 1].astype(int) << 8)
            e = np.stack([((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31], axis=-1)
        else:
            a = dump(name, opts, 3)[..., 0].astype(int); e = None
        row = {"image": name, "scale": scale, "size": [int(ref.shape[1]), int(ref.shape[0])], "jpegdec_size": [int(a.shape[1]), int(a.shape[0])]}
        if a.shape == ref.shape:
            d = np.abs(a - ref); row.update(max_diff=int(d.max()), mean_diff=round(float(d.mean()), 3))
            if e is not None: d5 = np.abs(e - ref); row.update(max_diff_565=int(d5.max()), mean_diff_565=round(float(d5.mean()), 3))
        else:
            row["note"] = "Pillow draft cannot reduce to this size"
        dj = djpeg(name, scale, mode)
        if dj.shape == a.shape:
            dd = np.abs(a - dj); row.update(max_diff_djpeg_nosmooth=int(dd.max()), mean_diff_djpeg_nosmooth=round(float(dd.mean()), 3))
        out.append(row); print(json.dumps(row))
if "--json" in sys.argv: Path(sys.argv[sys.argv.index("--json") + 1]).write_text(json.dumps(out, indent=1) + "\n")
