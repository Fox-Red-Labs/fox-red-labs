#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Render each holiday-lights mode to an animated GIF: a 50-pixel strip above a 24-pixel ring.

usage: gif.py <preview binary> <outdir>
Pixels are drawn as the light the LED makes: the engine's data values are already gamma-corrected for the LED, which
is linear in light, so each value is converted to the screen's sRGB before it is drawn. Default engine settings
(brightness 100, cap 50), so the GIFs show what a builder sees on a default install.
"""
import math, subprocess, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FPS, SECONDS = 20, 10
W, H = 720, 300
BG = (14, 14, 18)
MODES = [
    ("warm", ["mode warm"], 1, 3),
    ("candy", ["mode candy"], 1, SECONDS),
    ("twinkle", ["mode twinkle"], 1, SECONDS),
    ("snow", ["mode snow"], 1, SECONDS),
    ("chase", ["mode chase"], 1, SECONDS),
    ("rainbow", ["mode rainbow"], 1, SECONDS),
    ("breathe", ["mode breathe"], 1, SECONDS),
    ("candle", ["mode candle"], 1, SECONDS),
    ("countdown", ["mode countdown", "date 2026-12-08"], 1, 6),
    ("party", ["mode party"], 1, SECONDS),
    ("colors", ["mode colors"], 1, SECONDS),
    # the schedule wrapper: candy cane, on from 17:00 to 23:00, the clock set to 22:58 and run 12x fast, so the
    # string goes dark at 23:00 about 10 s in
    ("schedule", ["mode candy", "sched 17:00 23:00", "time 22:58"], 12, SECONDS + 4),
]

def srgb(v):
    x = v / 255.0
    return int(round(255 * (x ** (1 / 2.2))))

def frames(binary, count, secs, warp, cmds):
    raw = subprocess.run([binary, str(count), str(FPS), str(secs), str(warp), *cmds], check=True, capture_output=True).stdout
    n = FPS * secs
    assert len(raw) == n * count * 3, (len(raw), n, count)
    return [[(raw[(f * count + i) * 3], raw[(f * count + i) * 3 + 1], raw[(f * count + i) * 3 + 2]) for i in range(count)] for f in range(n)]

def layout():
    pts = []
    for i in range(50):                                      # strip, left to right, pixel 0 first
        pts.append((("strip", i), 46 + i * 13.0, 70))
    cx, cy, r = W / 2, 205, 70
    for i in range(24):                                      # ring, pixel 0 at the top, clockwise
        a = -math.pi / 2 + 2 * math.pi * i / 24
        pts.append((("ring", i), cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts

def draw(strip, ring, label, extra=""):
    glow = Image.new("RGB", (W, H), (0, 0, 0))
    gd = ImageDraw.Draw(glow)
    pts = layout()
    cols = {("strip", i): strip[i] for i in range(50)}
    cols.update({("ring", i): ring[i] for i in range(24)})
    for key, x, y in pts:
        c = tuple(srgb(v) for v in cols[key])
        gd.ellipse([x - 11, y - 11, x + 11, y + 11], fill=c)
    glow = glow.filter(ImageFilter.GaussianBlur(7))
    img = Image.new("RGB", (W, H), BG)
    img = Image.blend(img, Image.new("RGB", (W, H), (0, 0, 0)), 0)
    from PIL import ImageChops
    img = ImageChops.add(img, glow)
    d = ImageDraw.Draw(img)
    d.line([(46, 70), (46 + 49 * 13.0, 70)], fill=(40, 40, 46), width=1)
    for key, x, y in pts:
        c = tuple(srgb(v) for v in cols[key])
        d.ellipse([x - 5.5, y - 5.5, x + 5.5, y + 5.5], fill=(c if max(c) > 0 else (28, 28, 34)), outline=(60, 60, 68))
    d.text((12, 8), label, fill=(190, 190, 200), font=ImageFont.load_default(size=16))
    if extra:
        d.text((12, H - 24), extra, fill=(150, 150, 160), font=ImageFont.load_default(size=13))
    return img

def main():
    binary, outdir = sys.argv[1], Path(sys.argv[2])
    outdir.mkdir(parents=True, exist_ok=True)
    for name, cmds, warp, secs in MODES:
        s = frames(binary, 50, secs, warp, cmds)
        r = frames(binary, 24, secs, warp, cmds)
        note = "default install: brightness 100, cap 50 percent; 50-pixel string above, 24-pixel ring below"
        imgs = [draw(s[f], r[f], name, note) for f in range(len(s))]
        pick = imgs[:: max(1, len(imgs) // 12)]
        sheet = Image.new("RGB", (W, H * len(pick)))
        for k, im in enumerate(pick): sheet.paste(im, (0, k * H))
        pal = sheet.quantize(colors=192, method=Image.Quantize.MEDIANCUT)
        qs = [im.quantize(palette=pal, dither=Image.Dither.NONE) for im in imgs]
        out = outdir / f"{name}.gif"
        qs[0].save(out, save_all=True, append_images=qs[1:], duration=1000 // FPS, loop=0, optimize=False, disposal=1)
        print(out, out.stat().st_size // 1024, "kB", len(qs), "frames")

main()
