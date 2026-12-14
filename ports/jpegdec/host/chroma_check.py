#!/usr/bin/env python3
"""Chroma of JPEGDEC at 1/2, 1/4 and 1/8 against libjpeg-turbo and against two models, Mac only.
  chroma_check.py <jd_host_board> <images dir>
JPEGDEC's RGB8888 output and djpeg's (-nosmooth, scaled and full size) are converted to Cb and Cr with the JFIF matrix.
Truth = the exact NxN box average of the full-size chroma (what a scaled decode is meant to give).
Pixels where either decoder's RGB has a channel at 0 or 255 are left out of every figure, because the clamp changes the chroma derived from RGB.
Model A = the 2Nx2N box average of the full-size chroma, each value repeated 2x2 (one chroma sample per 2x2 output pixels: the choice of a decoder that
          IDCTs 4:2:0 chroma at the same size as luma and then repeats it, which is what JPEGDEC does at 1/8 with a 1x1 transform of each chroma block)."""
import io, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image
exe, imgs = sys.argv[1], Path(sys.argv[2])
def jd(name, opts):
    with tempfile.NamedTemporaryFile(suffix=".raw") as f:
        subprocess.run([exe, "dump", name, str(opts), "2", f.name], check=True, capture_output=True)
        raw = open(f.name, "rb").read()
    hdr, _, body = raw.partition(b"\n"); w, h, bpp = map(int, hdr.split())
    return np.frombuffer(body, dtype=np.uint8).reshape(h, w, bpp)[..., :3].astype(float)
def dj(path, scale):
    args = ["djpeg", "-nosmooth", "-rgb"] + (["-scale", f"1/{scale}"] if scale > 1 else [])
    p = subprocess.run(args + [str(path)], check=True, capture_output=True).stdout
    return np.asarray(Image.open(io.BytesIO(p)).convert("RGB")).astype(float)
def cbcr(rgb):
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    return np.stack([-0.168736 * r - 0.331264 * g + 0.5 * b, 0.5 * r - 0.418688 * g - 0.081312 * b], -1)
def box(a, s, h, w):
    ap = np.pad(a, ((0, h * s - a.shape[0]), (0, w * s - a.shape[1]), (0, 0)), mode="edge")
    return ap.reshape(h, s, w, s, a.shape[2]).mean((1, 3))
def modelA(full_c, n, h, w):
    s = 2 * n; hh, ww = (h + 1) // 2, (w + 1) // 2
    m = box(full_c, s, hh, ww)
    return np.repeat(np.repeat(m, 2, 0), 2, 1)[:h, :w]
MASK = None
def setmask(m):
    global MASK; MASK = m
def stats(a, b):
    d = np.abs(a - b)
    if MASK is not None: d = d[MASK]
    return "max %5.1f mean %5.2f" % (d.max(), d.mean())
import builtins
for name in ("tulips", "st_peters", "base_160x120", "rst_odd_157x93", "zebra"):
    path = imgs / f"{name}.jpg"
    full = cbcr(dj(path, 1))
    print(name)
    for n in (2, 4, 8):
        ra, rl = jd(name, n), dj(path, n); a = cbcr(ra); l = cbcr(rl); h, w = a.shape[:2]
        setmask(((ra > 0) & (ra < 255) & (rl > 0) & (rl < 255)).all(-1)[..., None].repeat(2, -1))    # leave out pixels where either decoder clamped a channel: clamping moves chroma
        if l.shape != a.shape: print(f"  1/{n}: size differs ({a.shape} vs {l.shape})"); continue
        t = box(full, n, h, w)
        line = f"  1/{n}: JPEGDEC-libjpeg {stats(a, l)} | truth: JPEGDEC {stats(a, t)} libjpeg {stats(l, t)}"
        if name != "zebra": line += f" | JPEGDEC vs modelA {stats(a, modelA(full, n, h, w))}"
        print(line)
