"""Drawing helpers shared by the camera games: text sprites, alpha blits, panels, stars, particles and the body puppet.

Everything is drawn with OpenCV and numpy into a BGR canvas (1280x720 on the TV). Text is rendered once per string and
size with Pillow and cached, because Hershey fonts look thin at 3 m. Speed matters more than anything here: the board's
four A53 cores must draw 20 frames a second while the pose model runs, so sprites are made once and blended only inside
their own box (cv2.multiply + cv2.add on uint8, no float frames).
"""
import math
import os
import random

import numpy as np

FONT_PATHS = [
    os.environ.get("CAMGAMES_FONT", ""),
    "/usr/share/fonts/ttf/LiberationSans-Bold.ttf",                 # the board (Edge AI image)
    "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    "/System/Library/Fonts/Supplemental/Arial Rounded Bold.ttf",    # a Mac
    "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
]

WHITE = (255, 255, 255)
INK = (70, 40, 30)               # dark text outline (BGR, a deep navy-brown)
# Player colors, BGR: 1 is warm orange, 2 is bright teal. Bold and far apart, so a child knows which is theirs.
PLAYER = [(40, 150, 255), (200, 200, 30)]
PLAYER_DARK = [(20, 90, 200), (140, 130, 10)]
PARTY = [(80, 80, 255), (40, 190, 255), (60, 230, 120), (255, 180, 60), (230, 110, 230), (80, 230, 255)]

_font_cache = {}
_text_cache = {}


def _font(size):
    from PIL import ImageFont
    if size not in _font_cache:
        f = None
        for p in FONT_PATHS:
            if p and os.path.isfile(p):
                f = ImageFont.truetype(p, size)
                break
        _font_cache[size] = f or ImageFont.load_default()
    return _font_cache[size]


class Sprite:
    """BGR picture with an alpha mask.

    Speed (BeagleY-AI A53s, 2026-11-16): a true per-pixel blend of a 300x400 patch costs 3 ms there, and blending only
    the edge pixels through numpy index lists cost 2.6 ms a text label. So a sprite with a hard edge (text, stars,
    balls, `fast` True) is drawn with three alpha levels using OpenCV only: opaque pixels copied, mid pixels averaged
    50/50 with the scene, faint ones left out. A soft sprite (a soap bubble, a frost band) keeps the true blend."""
    __slots__ = ("pre", "inv", "w", "h", "full", "half", "col", "fast")

    def __init__(self, bgr, alpha):
        import cv2
        a3 = cv2.merge([alpha, alpha, alpha])
        self.pre = cv2.multiply(bgr, a3, scale=1 / 255.0)
        self.inv = 255 - a3
        self.h, self.w = alpha.shape[:2]
        _levels(self, bgr, alpha)


def _levels(sp, bgr, alpha):
    sp.full = (alpha >= 200).astype(np.uint8)
    sp.half = ((alpha >= 70) & (alpha < 200)).astype(np.uint8)
    sp.col = bgr
    mid = ((alpha > 10) & (alpha < 245)).sum()
    sp.fast = mid < 0.35 * max(1, (alpha > 10).sum())        # mostly hard-edged


def sprite_from_rgba(rgba):
    rgba = np.asarray(rgba)
    bgr = np.ascontiguousarray(rgba[:, :, 2::-1])
    return Sprite(bgr, np.ascontiguousarray(rgba[:, :, 3]))


def text(s, size, color=WHITE, stroke=None, stroke_color=INK, shadow=True):
    """A cached text sprite. size in pixels at 1280x720; stroke defaults to size/9 (readable over anything)."""
    key = (s, int(size), color, stroke, stroke_color, shadow)
    sp = _text_cache.get(key)
    if sp is not None:
        return sp
    from PIL import Image, ImageDraw
    size = max(8, int(size))
    stroke = max(2, size // 9) if stroke is None else stroke
    f = _font(size)
    box = f.getbbox(s, stroke_width=stroke)
    pad = stroke + (size // 14 if shadow else 0) + 2
    w, h = box[2] - box[0] + 2 * pad, box[3] - box[1] + 2 * pad
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rgb = (color[2], color[1], color[0])
    srgb = (stroke_color[2], stroke_color[1], stroke_color[0])
    ox, oy = pad - box[0], pad - box[1]
    if shadow:
        off = max(2, size // 14)
        d.text((ox + off, oy + off), s, font=f, fill=srgb + (110,), stroke_width=stroke, stroke_fill=srgb + (110,))
    d.text((ox, oy), s, font=f, fill=rgb + (255,), stroke_width=stroke, stroke_fill=srgb + (255,))
    sp = sprite_from_rgba(img)
    if len(_text_cache) > 600:
        _text_cache.clear()
    _text_cache[key] = sp
    return sp


def blit(frame, sp, x, y, anchor="c"):
    """Blend a sprite into the frame. anchor: c center, tl top-left, t top-center, b bottom-center, l, r, tr."""
    if sp is None:
        return
    x, y = int(x), int(y)
    if anchor == "c":
        x -= sp.w // 2; y -= sp.h // 2
    elif anchor == "t":
        x -= sp.w // 2
    elif anchor == "b":
        x -= sp.w // 2; y -= sp.h
    elif anchor == "l":
        y -= sp.h // 2
    elif anchor == "r":
        x -= sp.w; y -= sp.h // 2
    elif anchor == "tr":
        x -= sp.w
    H, W = frame.shape[:2]
    x0, y0, x1, y1 = max(0, x), max(0, y), min(W, x + sp.w), min(H, y + sp.h)
    if x1 <= x0 or y1 <= y0:
        return
    import cv2
    sx0, sy0 = x0 - x, y0 - y
    roi = frame[y0:y1, x0:x1]
    sl = (slice(sy0, sy0 + (y1 - y0)), slice(sx0, sx0 + (x1 - x0)))
    if sp.fast:
        half = cv2.addWeighted(roi, 0.5, sp.col[sl], 0.5, 0)
        cv2.copyTo(half, sp.half[sl], roi)
        cv2.copyTo(sp.col[sl], sp.full[sl], roi)
        return
    pre = sp.pre[sl]
    inv = sp.inv[sl]
    cv2.add(cv2.multiply(roi, inv, scale=1 / 255.0), pre, dst=roi)


_scaled_cache = {}


def scaled(sp, s):
    """A sprite scaled by s (for pops, bounces and balls coming closer), cached in steps of 2 percent."""
    import cv2
    if abs(s - 1) < 0.02:
        return sp
    q = int(round(s * 50))
    key = (id(sp), q)
    out = _scaled_cache.get(key)
    if out is not None and out[0] is sp:
        return out[1]
    s = q / 50.0
    w, h = max(1, int(sp.w * s)), max(1, int(sp.h * s))
    pre = cv2.resize(sp.pre, (w, h), interpolation=cv2.INTER_LINEAR)
    inv = cv2.resize(sp.inv, (w, h), interpolation=cv2.INTER_LINEAR)
    o = Sprite.__new__(Sprite)
    o.pre, o.inv, o.w, o.h = pre, inv, w, h
    o.full, o.half, o.fast = cv2.resize(sp.full, (w, h), interpolation=cv2.INTER_NEAREST), cv2.resize(sp.half, (w, h), interpolation=cv2.INTER_NEAREST), sp.fast
    o.col = cv2.resize(sp.col, (w, h), interpolation=cv2.INTER_LINEAR)
    if len(_scaled_cache) > 1500:
        _scaled_cache.clear()
    _scaled_cache[key] = (sp, o)
    return o


def label(frame, s, x, y, size, color=WHITE, anchor="c", scale=1.0, stroke_color=INK):
    sp = text(s, size, color, stroke_color=stroke_color)
    blit(frame, scaled(sp, scale) if scale != 1.0 else sp, x, y, anchor)


def panel(frame, x0, y0, x1, y1, color, alpha=0.8, radius=24):
    """Rounded, semi-transparent panel, blended inside its own box only."""
    import cv2
    H, W = frame.shape[:2]
    x0, y0, x1, y1 = int(max(0, x0)), int(max(0, y0)), int(min(W, x1)), int(min(H, y1))
    if x1 <= x0 or y1 <= y0:
        return
    roi = frame[y0:y1, x0:x1]
    layer = roi.copy()
    rounded_rect(layer, 0, 0, x1 - x0 - 1, y1 - y0 - 1, color, radius)
    cv2.addWeighted(layer, alpha, roi, 1 - alpha, 0, roi)


def rounded_rect(img, x0, y0, x1, y1, color, r, thickness=-1):
    import cv2
    x0, y0, x1, y1, r = int(x0), int(y0), int(x1), int(y1), int(max(1, min(r, (x1 - x0) // 2, (y1 - y0) // 2)))
    if thickness < 0:
        cv2.rectangle(img, (x0 + r, y0), (x1 - r, y1), color, -1)
        cv2.rectangle(img, (x0, y0 + r), (x1, y1 - r), color, -1)
        for cx, cy in ((x0 + r, y0 + r), (x1 - r, y0 + r), (x0 + r, y1 - r), (x1 - r, y1 - r)):
            cv2.circle(img, (cx, cy), r, color, -1, cv2.LINE_AA)
    else:
        t = thickness
        cv2.line(img, (x0 + r, y0), (x1 - r, y0), color, t, cv2.LINE_AA)
        cv2.line(img, (x0 + r, y1), (x1 - r, y1), color, t, cv2.LINE_AA)
        cv2.line(img, (x0, y0 + r), (x0, y1 - r), color, t, cv2.LINE_AA)
        cv2.line(img, (x1, y0 + r), (x1, y1 - r), color, t, cv2.LINE_AA)
        for (cx, cy), a in (((x0 + r, y0 + r), 180), ((x1 - r, y0 + r), 270), ((x0 + r, y1 - r), 90), ((x1 - r, y1 - r), 0)):
            cv2.ellipse(img, (cx, cy), (r, r), a, 0, 90, color, t, cv2.LINE_AA)


def vgradient(w, h, top, bottom):
    g = np.linspace(np.array(top, np.float32), np.array(bottom, np.float32), h)[:, None, :]
    return np.ascontiguousarray(np.broadcast_to(g, (h, w, 3)).astype(np.uint8))


def radial_glow(img, cx, cy, r, color, strength=0.6):
    """Soft light spot, for backgrounds made once (slow: not for every frame)."""
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / r
    a = (np.clip(1 - d, 0, 1) ** 2 * strength)[..., None]
    img[:] = (img * (1 - a) + np.array(color, np.float32) * a).astype(np.uint8)


def star_pts(x, y, size, rot=0.0, inner=0.47):
    pts = []
    for i in range(10):
        rr = size if i % 2 == 0 else size * inner
        a = -math.pi / 2 + rot + i * math.pi / 5
        pts.append((x + rr * math.cos(a), y + rr * math.sin(a)))
    return np.array(pts, np.float32)


_STAR_ROT = 24
_STAR_UNIT = np.stack([star_pts(0.0, 0.0, 1.0, i * (2 * math.pi / 5) / _STAR_ROT) for i in range(_STAR_ROT)])   # (24, 10, 2)


def star(img, x, y, size, color, rot=0.0, outline=None):
    """A filled five-point star. The shape comes from 24 precomputed turns (a star repeats every 72 degrees)."""
    import cv2
    i = int(round((rot % (2 * math.pi / 5)) / (2 * math.pi / 5) * _STAR_ROT)) % _STAR_ROT
    p = (_STAR_UNIT[i] * (size * 16) + (x * 16, y * 16)).astype(np.int32)
    cv2.fillPoly(img, [p], color, cv2.LINE_AA, shift=4)
    if outline:
        cv2.polylines(img, [p], True, outline, max(2, int(size / 9)), cv2.LINE_AA, shift=4)


def star_sprite(size, color=(40, 210, 255), outline=WHITE):
    """A gold star with a white rim and a shine, as a sprite (for the score counters)."""
    import cv2
    s = int(size * 2 + 12)
    img = np.zeros((s, s, 3), np.uint8)
    a = np.zeros((s, s), np.uint8)
    c = s / 2
    p = (star_pts(c, c + 1, size, inner=0.5) * 16).astype(np.int32)
    cv2.fillPoly(a, [p], 255, cv2.LINE_AA, shift=4)
    cv2.polylines(a, [p], True, 255, max(3, int(size / 6)), cv2.LINE_AA, shift=4)
    cv2.polylines(img, [p], True, outline, max(3, int(size / 6)), cv2.LINE_AA, shift=4)
    cv2.fillPoly(img, [p], color, cv2.LINE_AA, shift=4)
    q = (star_pts(c - size * 0.12, c - size * 0.12, size * 0.42, inner=0.5) * 16).astype(np.int32)
    light = tuple(min(255, int(v * 0.5 + 128)) for v in color)
    cv2.fillPoly(img, [q], light, cv2.LINE_AA, shift=4)
    return Sprite(img, a)


def ball_sprite(r, colors, rot=0.0, white=WHITE):
    """A beach ball: colored wedges, white rim and a shine. Made once per size and turn."""
    import cv2
    s = int(r * 2 + 8)
    c = s / 2
    img = np.zeros((s, s, 3), np.uint8)
    a = np.zeros((s, s), np.uint8)
    cv2.circle(a, (int(c), int(c)), int(r), 255, -1, cv2.LINE_AA)
    n = len(colors)
    for i in range(n):
        a0 = math.degrees(rot) + i * 360.0 / n
        cv2.ellipse(img, (int(c), int(c)), (int(r), int(r)), 0, a0, a0 + 360.0 / n, colors[i], -1, cv2.LINE_AA)
    cv2.circle(img, (int(c), int(c)), int(r * 0.2), white, -1, cv2.LINE_AA)
    cv2.circle(img, (int(c), int(c)), int(r), white, max(3, int(r * 0.09)), cv2.LINE_AA)
    cv2.ellipse(img, (int(c - r * 0.1), int(c - r * 0.1)), (int(r * 0.62), int(r * 0.62)), 0, 200, 250, white, max(3, int(r * 0.12)), cv2.LINE_AA)
    return Sprite(img, a)


def bubble_sprite(r, color):
    """A see-through soap bubble: tinted body, darker rim, white shine. Alpha is low in the middle, so the scene shows through."""
    import cv2
    s = int(r * 2 + 10)
    c = s / 2
    yy, xx = np.mgrid[0:s, 0:s].astype(np.float32)
    d = np.sqrt((xx - c) ** 2 + (yy - c) ** 2) / r
    inside = d <= 1.0
    a = np.where(inside, 0.28 + 0.55 * np.clip(d, 0, 1) ** 4, 0)               # clear middle, rim catches the light
    img = np.zeros((s, s, 3), np.float32)
    img[:] = color
    # iridescent rim: shift the hue a little toward pink at the top-left and toward cyan at the bottom-right
    tint = np.clip(((xx - c) + (yy - c)) / (2 * r), -1, 1)[..., None]
    img = img * (1 - 0.25 * np.abs(tint)) + np.where(tint > 0, np.array((255, 230, 120), np.float32), np.array((230, 140, 255), np.float32)) * 0.25 * np.abs(tint)
    img = np.clip(img, 0, 255).astype(np.uint8)
    alpha = (np.clip(a, 0, 1) * 255).astype(np.uint8)
    rim = np.zeros((s, s), np.uint8)
    cv2.circle(rim, (int(c), int(c)), int(r), 255, max(3, int(r * 0.06)), cv2.LINE_AA)
    img[rim > 0] = np.minimum(255, img[rim > 0].astype(np.int32) + 40).astype(np.uint8)
    alpha = np.maximum(alpha, (rim * 0.9).astype(np.uint8))
    sh = np.zeros((s, s), np.uint8)
    cv2.ellipse(sh, (int(c), int(c)), (int(r * 0.7), int(r * 0.7)), 0, 205, 255, 255, max(4, int(r * 0.13)), cv2.LINE_AA)
    cv2.circle(sh, (int(c - r * 0.42), int(c - r * 0.5)), max(3, int(r * 0.1)), 255, -1, cv2.LINE_AA)
    img[sh > 0] = WHITE
    alpha = np.maximum(alpha, sh)
    return Sprite(img, alpha)


class Particles:
    """Confetti, stars and dots, kept in numpy arrays (a Python loop over 200 particles cost about 5 ms a frame on the
    board). kind: 'star', 'conf' (spinning rectangle) or 'dot'. Capped so a big party cannot slow the game."""
    KINDS = {"star": 0, "conf": 1, "dot": 2}
    # columns: x y vx vy life size rot vrot gravity color kind
    X, Y, VX, VY, LIFE, SIZE, ROT, VROT, GRAV, COL, KIND = range(11)

    def __init__(self, cap=200, seed=None):
        import random
        self.a = np.zeros((0, 11), np.float32)
        self.cap = cap
        self.rng = random.Random(seed)
        self.colors = []
        self._cidx = {}

    @property
    def p(self):
        return self.a

    def _c(self, col):
        i = self._cidx.get(col)
        if i is None:
            i = self._cidx[col] = len(self.colors)
            self.colors.append(tuple(int(v) for v in col))
        return i

    def add(self, x, y, vx, vy, life, col, size, kind="star", rot=0.0, vrot=0.0, gravity=0.0):
        if len(self.a) >= self.cap:
            return
        row = np.array([[x, y, vx, vy, life, size, rot, vrot, gravity, self._c(col), self.KINDS[kind]]], np.float32)
        self.a = np.concatenate([self.a, row])

    def burst(self, x, y, n=18, speed=(150, 420), colors=PARTY, kind="star", size=(8, 15), life=(0.6, 1.1), gravity=500, up=0.0):
        n = max(0, min(n, self.cap - len(self.a)))
        if n == 0:
            return
        r = self.rng
        rows = []
        for _ in range(n):
            ang = r.uniform(0, 2 * math.pi)
            sp = r.uniform(*speed)
            rows.append([x, y, math.cos(ang) * sp, math.sin(ang) * sp - up, r.uniform(*life), r.uniform(*size), r.uniform(0, 6.28),
                         r.uniform(-8, 8), gravity, self._c(r.choice(colors)), self.KINDS[kind]])
        self.a = np.concatenate([self.a, np.array(rows, np.float32)])

    def rain(self, w, n=60, colors=PARTY, size=(9, 16)):
        n = max(0, min(n, self.cap - len(self.a)))
        r = self.rng
        rows = [[r.uniform(0, w), r.uniform(-120, -10), r.uniform(-60, 60), r.uniform(120, 260), r.uniform(2.5, 4.0), r.uniform(*size),
                 r.uniform(0, 6.28), r.uniform(-7, 7), 60, self._c(r.choice(colors)), 1] for _ in range(n)]
        if rows:
            self.a = np.concatenate([self.a, np.array(rows, np.float32)])

    def update(self, dt):
        a = self.a
        if not len(a):
            return
        a[:, 0] += a[:, 2] * dt
        a[:, 1] += a[:, 3] * dt
        a[:, 3] += a[:, 8] * dt
        a[:, 2] *= (1 - 0.6 * dt)
        a[:, 4] -= dt
        a[:, 6] += a[:, 7] * dt
        self.a = a[(a[:, 4] > 0) & (a[:, 1] < 2000)]

    def draw(self, img):
        """All particles of one colour in one fillPoly call."""
        import cv2
        a = self.a
        if not len(a):
            return
        size = a[:, 5] * np.minimum(1.0, a[:, 4] / 0.25)
        keep = size >= 1
        a, size = a[keep], size[keep]
        if not len(a):
            return
        polys = np.empty((len(a), 10, 2), np.float32)
        kind = a[:, 10].astype(np.int32)
        xy = a[:, None, 0:2]
        st = kind == 0
        if st.any():
            ri = ((a[st, 6] % (2 * math.pi / 5)) / (2 * math.pi / 5) * _STAR_ROT).astype(np.int32) % _STAR_ROT
            polys[st] = _STAR_UNIT[ri] * size[st, None, None] + xy[st]
        cf = kind == 1
        if cf.any():
            rot = a[cf, 6]
            c, sn = np.cos(rot), np.sin(rot)
            s2 = np.abs(np.sin(rot * 1.3)) * 0.8 + 0.2
            sz = size[cf]
            d = np.stack([c * sz, sn * sz], 1)
            e = np.stack([-sn * sz * 0.5 * s2, c * sz * 0.5 * s2], 1)
            quad = np.stack([-d - e, d - e, d + e, -d + e], 1)                  # (n, 4, 2)
            polys[cf] = np.concatenate([quad, np.repeat(quad[:, 3:4], 6, axis=1)], 1) + xy[cf]
        dt_ = kind == 2
        if dt_.any():
            polys[dt_] = _CIRCLE_UNIT10[None] * size[dt_, None, None] + xy[dt_]
        ip = (polys * 16).astype(np.int32)
        ci = a[:, 9].astype(np.int32)
        for c in np.unique(ci):
            cv2.fillPoly(img, list(ip[ci == c]), self.colors[c], cv2.LINE_AA, shift=4)


_CIRCLE_UNIT10 = np.stack([np.cos(np.linspace(0, 2 * np.pi, 10, endpoint=False)), np.sin(np.linspace(0, 2 * np.pi, 10, endpoint=False))], axis=1)
_CIRCLE_UNIT = np.stack([np.cos(np.linspace(0, 2 * np.pi, 12, endpoint=False)), np.sin(np.linspace(0, 2 * np.pi, 12, endpoint=False))], axis=1)


# ---- the body puppet ----------------------------------------------------------------------------------------------------
# COCO keypoints: 0 nose, 1/2 eyes, 3/4 ears, 5/6 shoulders, 7/8 elbows, 9/10 wrists, 11/12 hips, 13/14 knees, 15/16 ankles
LIMBS = [(5, 7), (7, 9), (6, 8), (8, 10), (11, 13), (13, 15), (12, 14), (14, 16)]


def draw_puppet(img, pts, conf, color, dark=None, thick=34, face=True, wobble=None, glow=None, min_conf=0.3, outline=False):
    """Draw a friendly, chunky figure from 17 keypoints in canvas pixels: rounded limbs, a filled body, a big round head
    with a face. pts (17, 2), conf (17,). wobble: optional (dx, dy) per point, for the jelly effect. glow: BGR halo
    colour (the outermost layer); outline: a darker rim between the halo and the body.

    Speed (BeagleY-AI A53s, 2026-11-16, ../../bench/camgames/puppet-bench-board-2026-11-16.log): three anti-aliased layers
    cost 12.5 ms a figure; drawing at half size into a patch and blending it back cost 22 ms (whole-patch pixel work is
    about 10 ns a pixel per operation there). So it draws straight into the frame, limbs as one polyline per arm and leg,
    and only the outermost layer is anti-aliased: its edge is the one against the scene."""
    import cv2
    dark = dark or tuple(int(c * 0.6) for c in color)
    p = np.asarray(pts, np.float32).copy()
    if wobble is not None:
        p += wobble
    ok = np.asarray(conf) >= min_conf
    t = int(max(10, thick))
    P = [(int(v[0]), int(v[1])) for v in p]
    layers = [(glow, t + 18)] if glow else []
    if outline or not glow:
        layers += [(dark, t + 8)]
    layers += [(color, t)]
    torso_ok = ok[5] and ok[6] and ok[11] and ok[12]
    lines = []
    for ch_ in ((5, 7, 9), (6, 8, 10), (11, 13, 15), (12, 14, 16)):
        seg = []
        for i in ch_:
            if not ok[i]:
                break
            seg.append(P[i])
        if len(seg) >= 2:
            lines.append(np.array(seg, np.int32))
    head = None
    if ok[0] or (ok[1] and ok[2]):
        hx, hy = (p[0] if ok[0] else (p[1] + p[2]) / 2)
        sw = abs(p[5][0] - p[6][0]) if (ok[5] and ok[6]) else t * 3
        r = int(max(t * 1.1, min(sw * 0.42, t * 2.6)))
        neck = None
        if ok[5] and ok[6]:
            neck = (int((p[5][0] + p[6][0]) / 2), int((p[5][1] + p[6][1]) / 2))
            hy = min(hy, neck[1] - r * 0.8)
        head = (int(hx), int(hy), r, neck)
    for li, (col, th) in enumerate(layers):
        lt = cv2.LINE_AA if li == 0 else cv2.LINE_8
        if torso_ok:
            poly = np.array([P[5], P[6], P[12], P[11]], np.int32)
            cv2.fillConvexPoly(img, poly, col, lt)
            cv2.polylines(img, [poly], True, col, th, lt)
        elif ok[5] and ok[6]:
            cv2.line(img, P[5], P[6], col, th, lt)
        if lines:
            cv2.polylines(img, lines, False, col, th, lt)
        for i in (9, 10, 15, 16):
            if ok[i]:
                cv2.circle(img, P[i], int(th * 0.62), col, -1, lt)
        if head:
            hx, hy, r, neck = head
            if neck is not None:
                cv2.line(img, (hx, hy), neck, col, th, lt)
            cv2.circle(img, (hx, hy), r + (th - t) // 2, col, -1, cv2.LINE_AA)   # the head's edge always shows
    if head and face:
        hx, hy, r, _ = head
        er = max(3, r // 6)
        for sx in (-1, 1):
            cv2.circle(img, (int(hx + sx * r * 0.36), int(hy - r * 0.12)), er + 2, WHITE, -1, cv2.LINE_AA)
            cv2.circle(img, (int(hx + sx * r * 0.36), int(hy - r * 0.1)), er, (40, 30, 30), -1, cv2.LINE_AA)
        cv2.ellipse(img, (int(hx), int(hy + r * 0.2)), (int(r * 0.38), int(r * 0.28)), 0, 15, 165, (40, 30, 30), max(2, r // 9), cv2.LINE_AA)
        cv2.circle(img, (int(hx - r * 0.55), int(hy + r * 0.2)), max(2, r // 7), (150, 140, 255), -1, cv2.LINE_AA)
        cv2.circle(img, (int(hx + r * 0.55), int(hy + r * 0.2)), max(2, r // 7), (150, 140, 255), -1, cv2.LINE_AA)
