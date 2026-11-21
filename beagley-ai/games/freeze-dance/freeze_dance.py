"""Freeze Dance: dance while the music plays; when it stops, freeze like a statue.

Dancing fills each player's dance meter (a star every few seconds of moving). When the music stops there is a short
grace time, then each player's pose is taken as their statue; moving away from it by more than WOBBLE_DEV torso lengths
makes their figure wobble like jelly with a "Wobble!" and a boing. Nobody is ever out: at the end of each freeze, a
player who stayed still gets a statue star, a wobbly one just gets a laugh. Music is generated (common/sound.music).

Threshold (2026-11-15, ../../bench/camgames/motion-noise-mac-2026-11-15.log): the deviation of a 3-frame median pose
from the statue pose was at most 0.061 torso lengths for a re-noised still frame and at least 0.156 for 95 % of moving
samples in a clip of a child and an adult playing. 0.15 leaves room for a child who sways a little.
"""
import math

import numpy as np

from common import gfx, sound
from common.app import Game
from common.players import (L_WR, NOSE, R_WR, body_from_angles, median_pose, pose_dev, to_px)

WOBBLE_DEV = 0.15        # torso lengths away from the statue pose
DANCE_MOTION = 0.45      # torso lengths per second counts as dancing (a still person: 0.26 median per frame; generous on purpose)
GRACE = 0.9              # seconds after the music stops before anyone can wobble
ICE = (255, 230, 170)    # BGR, pale ice blue


class FreezeDance(Game):
    title = "Freeze Dance"
    how = ("Dance when the music plays!", "Freeze like a statue when it stops!")
    title_color = (200, 110, 255)
    celebrate_text = "Super dancing!"
    music = None

    def __init__(self, w, h, seed=None):
        super().__init__(w, h, seed)
        self.phase = "dance"
        self.phase_t = 0.0
        self.phase_len = 6.0
        self.meter = [0.0, 0.0]
        self.ref = {}
        self.wobble_t = [0.0, 0.0]
        self.wobbled = [False, False]
        self.last_dev = [0.0, 0.0]
        self.rounds = 0
        self.music_now = "music0"
        self.beat = 0.5          # 120 beats a minute
        self._tiles = None

    def sounds(self):
        return {"music0": sound.music(16, 120, seed=1), "music1": sound.music(16, 120, seed=2, key=2),
                "music2": sound.music(16, 120, seed=3, key=-3),
                "freeze": np.concatenate([sound.slide(900, 220, 0.3), sound.beep(1320, 0.25, 0.35)]),
                "wobble": sound.boing(), "statue": sound.arpeggio([783.99, 1046.5, 1318.5, 1568.0], step=0.07, dur=0.4),
                "groovy": sound.sparkle(4)}

    # --- background: a stage with spotlights and a tiled floor, made once ---
    def make_background(self):
        import cv2
        w, h, k = self.w, self.h, self.k
        bg = gfx.vgradient(w, h, (90, 20, 60), (150, 40, 110))
        for x, col in ((0.18, (255, 120, 200)), (0.5, (120, 220, 255)), (0.82, (255, 200, 120))):
            gfx.radial_glow(bg, x * w, h * 0.05, h * 0.75, col, 0.28)
        self.floor_y = int(h * 0.74)
        cv2.rectangle(bg, (0, self.floor_y), (w, h), (70, 20, 50), -1)
        # floor tiles in perspective: rows get taller toward the viewer
        self._tiles = []
        rows, cols = 4, 10
        ys = [self.floor_y + (h - self.floor_y) * (i / rows) ** 1.4 for i in range(rows + 1)]
        for r in range(rows):
            for c in range(cols):
                def X(y, cc):
                    spread = 0.75 + 0.5 * (y - self.floor_y) / (h - self.floor_y)
                    return w / 2 + (cc / cols - 0.5) * w * spread * 1.15
                pts = np.array([(X(ys[r], c), ys[r]), (X(ys[r], c + 1), ys[r]), (X(ys[r + 1], c + 1), ys[r + 1]), (X(ys[r + 1], c), ys[r + 1])], np.float32)
                self._tiles.append(pts)
                col = (110, 40, 90) if (r + c) % 2 else (90, 30, 75)
                cv2.fillConvexPoly(bg, (pts * 16).astype(np.int32), col, cv2.LINE_AA, shift=4)
                cv2.polylines(bg, [(pts * 16).astype(np.int32)], True, (140, 60, 120), max(1, int(2 * k)), cv2.LINE_AA, shift=4)
        return bg

    # --- rules ---
    def start(self, players):
        self.rounds = 0
        self.meter = [0.0, 0.0]
        self._dance(first=True)

    def _dance(self, first=False):
        self.phase, self.phase_t = "dance", 0.0
        self.phase_len = 6.0 if first else self.rng.uniform(5.0, 10.0)
        self.music_now = "music%d" % (self.rounds % 3)
        self.events.append("music")

    def _freeze(self):
        self.phase, self.phase_t = "freeze", 0.0
        self.phase_len = GRACE + self.rng.uniform(2.4, 3.6)
        self.ref = {}
        self.wobble_t = [0.0, 0.0]
        self.wobbled = [False, False]
        self.events += ["music_stop", "freeze"]
        self.rounds += 1
        for _ in range(26):                                   # snowflakes drifting down while frozen
            self.parts.add(self.rng.uniform(0, self.w), self.rng.uniform(-80, 0), self.rng.uniform(-30, 30), self.rng.uniform(60, 140),
                           self.phase_len, (255, 245, 225), self.rng.uniform(5, 10) * self.k, "star", self.rng.uniform(0, 6), 0.5)

    def end(self):
        self.events.append("music_stop")

    def update(self, dt, players, frac):
        self.phase_t += dt
        for s in range(2):
            self.wobble_t[s] = max(0.0, self.wobble_t[s] - dt)
        present = players.present()
        if self.phase == "dance":
            for pl in present:
                if pl.motion > DANCE_MOTION:
                    self.meter[pl.slot] += dt * (0.25 + 0.25 * min(1.0, pl.motion / 1.5))     # a star every 2 to 4 s of dancing
                    if pl.new and self.rng.random() < 0.6:
                        for wi in (L_WR, R_WR):
                            if pl.kp[wi][2] > 0.3:
                                self.parts.burst(pl.kp[wi][0] * self.w, pl.kp[wi][1] * self.h, n=1, kind="star", speed=(40, 120),
                                                 size=(6 * self.k, 11 * self.k), life=(0.4, 0.7), gravity=200)
                if self.meter[pl.slot] >= 1.0:
                    self.meter[pl.slot] = 0.0
                    x, y = self._head(pl)
                    self.star_for(pl.slot, x, y, sound="groovy")
                    side = -1 if x < self.w / 2 else 1                 # beside the head, clear of the DANCE! banner
                    self.say(self.rng.choice(["Groovy!", "Nice moves!", "Wow!", "Dance star!"]), x + side * 170 * self.k, max(y, 260 * self.k),
                             gfx.PLAYER[pl.slot], 52)
            if self.phase_t >= self.phase_len and frac < 0.98:
                self._freeze()
        else:
            if self.phase_t >= GRACE:
                for pl in present:
                    s = pl.slot
                    if len(pl.hist) < 3:
                        continue
                    cur = median_pose(pl.hist[-3:])
                    if s not in self.ref:
                        self.ref[s] = cur
                        continue
                    if not pl.new:
                        continue
                    d = pose_dev(self.ref[s], cur, pl.torso)
                    self.last_dev[s] = d
                    if d > WOBBLE_DEV and self.wobble_t[s] <= 0:
                        self.wobble_t[s] = 1.0
                        self.wobbled[s] = True
                        self.ref[s] = cur              # they get a fresh statue; wobbling again needs another move
                        x, y = self._head(pl)
                        self.say(self.rng.choice(["Wobble!", "Wiggle!", "Jelly!"]), x, y - 100 * self.k, (120, 200, 255), 64)
                        self.events.append("wobble")
            if self.phase_t >= self.phase_len:
                for pl in present:
                    x, y = self._head(pl)
                    if pl.slot in self.ref and not self.wobbled[pl.slot]:
                        self.star_for(pl.slot, x, y, sound="statue")
                        self.parts.burst(x, y, n=16, kind="star", colors=[ICE, (255, 255, 255)], size=(8 * self.k, 14 * self.k))
                        self.say("Statue star!", x, y - 100 * self.k, ICE, 56, stroke_color=(140, 90, 40))
                    elif self.wobbled[pl.slot]:
                        self.say("Jelly legs!", x, y - 100 * self.k, (150, 220, 255), 50)
                self._dance()

    def _head(self, pl):
        kp = pl.kp
        if kp[NOSE][2] > 0.3:
            return kp[NOSE][0] * self.w, kp[NOSE][1] * self.h
        c = pl.center()
        return c[0] * self.w, c[1] * self.h

    # --- drawing ---
    def draw(self, frame, players):
        import cv2
        k = self.k
        beat_ph = (self.phase_t % self.beat) / self.beat
        if self.phase == "dance" and self._tiles:
            # light up a few floor tiles on each beat
            n = int(self.phase_t / self.beat)
            r = (n * 7919) % 97
            for i in range(5):
                pts = self._tiles[(r + i * 13) % len(self._tiles)]
                col = gfx.PARTY[(n + i) % len(gfx.PARTY)]
                f = 1 - beat_ph
                c = tuple(int(90 + (v - 90) * f) for v in col)
                cv2.fillConvexPoly(frame, (pts * 16).astype(np.int32), c, cv2.LINE_AA, shift=4)
        frozen = self.phase == "freeze"
        for pl in players.present():
            pts, conf = to_px(pl.kp, self.w, self.h)
            wob = None
            s = pl.slot
            if frozen and self.wobble_t[s] > 0:
                a = self.wobble_t[s]
                ph = np.arange(17) * 0.7 + self.t * 22
                wob = np.stack([np.sin(ph) * 16 * k * a, np.cos(ph * 1.3) * 10 * k * a], axis=1)
            col, dark = gfx.PLAYER[s], gfx.PLAYER_DARK[s]
            glow = (255, 255, 255)
            if frozen and self.phase_t >= GRACE and self.wobble_t[s] <= 0:
                col = tuple(int(c * 0.6 + 255 * 0.4) for c in col)      # frosted: their own color, lighter
                dark = (230, 170, 90)                                    # with an ice-blue rim
                glow = (255, 250, 235)
            bounce = 0.0 if frozen else -abs(math.sin(math.pi * beat_ph)) * 10 * k
            pts = pts + np.array([0, bounce], np.float32)
            gfx.draw_puppet(frame, pts, conf, col, dark, thick=max(14 * self.k, pl.torso * self.h * 0.27), glow=glow, wobble=wob)
            if not frozen:
                self._meter(frame, pl)
        if frozen:
            self._frost(frame)
            sc = 1.0 + 0.4 * max(0.0, 1 - self.phase_t / 0.25)
            gfx.label(frame, "FREEZE!", self.w / 2, 130 * k, 120 * k, ICE, scale=sc, stroke_color=(160, 90, 30))
        else:
            sc = 1.0 + 0.08 * (1 - beat_ph)
            gfx.label(frame, "DANCE!", self.w / 2, 130 * k, 110 * k, (200, 110, 255), scale=sc)
            for i, x in enumerate((self.w / 2 - 290 * k, self.w / 2 + 290 * k)):
                self._note(frame, x, 130 * k - 14 * k * math.sin(math.pi * ((beat_ph + 0.5 * i) % 1.0)), 30 * k, gfx.PARTY[(i * 3 + int(self.phase_t / self.beat)) % 6])

    def _meter(self, frame, pl):
        """A small ring over the head that fills while dancing; full = a star."""
        import cv2
        x, y = self._head(pl)
        y -= (pl.torso * self.h * 0.9 + 40 * self.k)
        r = int(26 * self.k)
        cv2.circle(frame, (int(x), int(y)), r + 6, (255, 255, 255), -1, cv2.LINE_AA)
        cv2.ellipse(frame, (int(x), int(y)), (r, r), -90, 0, 360 * min(1.0, self.meter[pl.slot]), gfx.PLAYER[pl.slot], int(12 * self.k), cv2.LINE_AA)
        gfx.star(frame, x, y, 12 * self.k, (40, 210, 255))

    def _note(self, frame, x, y, s, col):
        import cv2
        cv2.ellipse(frame, (int(x - s * 0.3), int(y + s * 0.6)), (int(s * 0.42), int(s * 0.32)), -20, 0, 360, col, -1, cv2.LINE_AA)
        cv2.line(frame, (int(x + s * 0.08), int(y + s * 0.55)), (int(x + s * 0.08), int(y - s * 0.7)), col, max(3, int(s * 0.16)), cv2.LINE_AA)
        cv2.line(frame, (int(x + s * 0.08), int(y - s * 0.7)), (int(x + s * 0.6), int(y - s * 0.35)), col, max(3, int(s * 0.16)), cv2.LINE_AA)

    def _frost(self, frame):
        """An icy rim around the screen, blended in four bands only (not the whole frame)."""
        if getattr(self, "_frost_sp", None) is None:
            self._frost_sp = self._make_frost()
        for sp, x, y in self._frost_sp:
            gfx.blit(frame, sp, x, y, "tl")

    def _make_frost(self):
        """Icicles along the top, a frosty rim and snowflakes in the corners: hard-edged shapes, so the blit is cheap."""
        import cv2
        w, h, k = self.w, self.h, self.k
        rng = np.random.default_rng(5)
        out = []
        for band in ("top", "bottom", "left", "right"):
            bw, bh = (w, int(110 * k)) if band in ("top", "bottom") else (int(46 * k), h - int(2 * 110 * k))
            img = np.zeros((bh, bw, 3), np.uint8)
            img[:] = (255, 235, 200)
            a = np.zeros((bh, bw), np.uint8)
            rim = int(16 * k)
            if band == "top":
                cv2.rectangle(a, (0, 0), (bw, rim), 255, -1)
                x = 0.0
                while x < bw:                                    # icicles of random length
                    wid = rng.uniform(18, 34) * k
                    ln = rng.uniform(30, 100) * k
                    pts = np.array([(x, rim - 2), (x + wid, rim - 2), (x + wid * 0.5, rim + ln)], np.int32)
                    cv2.fillConvexPoly(a, pts, 255, cv2.LINE_AA)
                    cv2.line(img, (int(x + wid * 0.35), rim), (int(x + wid * 0.45), int(rim + ln * 0.6)), (255, 255, 255), max(2, int(3 * k)), cv2.LINE_AA)
                    x += wid + rng.uniform(0, 10) * k
            elif band == "bottom":
                cv2.rectangle(a, (0, bh - rim), (bw, bh), 255, -1)
                for x in np.arange(0, bw, 40 * k):               # snow drifts
                    cv2.circle(a, (int(x + rng.uniform(0, 20) * k), bh - rim), int(rng.uniform(14, 28) * k), 255, -1, cv2.LINE_AA)
            else:
                x0 = 0 if band == "left" else bw - rim
                cv2.rectangle(a, (x0, 0), (x0 + rim, bh), 255, -1)
            for _ in range(int(bw * bh / (9000 * k * k))):        # snowflakes
                cx, cy, sz = rng.uniform(0, bw), rng.uniform(0, bh), rng.uniform(5, 11) * k
                for ang in (0, 60, 120):
                    dx, dy = math.cos(math.radians(ang)) * sz, math.sin(math.radians(ang)) * sz
                    cv2.line(a, (int(cx - dx), int(cy - dy)), (int(cx + dx), int(cy + dy)), 255, max(2, int(3 * k)), cv2.LINE_AA)
            x, y = {"top": (0, 0), "bottom": (0, h - bh), "left": (0, int(110 * k)), "right": (w - bw, int(110 * k))}[band]
            sp = gfx.Sprite(img, a)
            sp.fast = True
            out.append((sp, x, y))
        return out

    # --- scripted players for --pose demo: two dancers; in every other freeze player 2 wobbles ---
    def demo_script(self, t):
        rng = np.random.default_rng(int(t * 100))
        out = []
        for i, cx in enumerate((0.33, 0.67)):
            if self.phase == "dance" or self.phase_t < 0.4:
                a = 50 * math.sin(t * 6 + i * 2)
                b = 40 * math.cos(t * 5 + i)
                kp = body_from_angles(cx + 0.03 * math.sin(t * 3 + i), 0.2 + 0.015 * abs(math.sin(t * 6)), 0.68, ((a, a + 50), (b, b + 60)),
                                     legs=((-80 + 10 * math.sin(t * 6), -90), (-80 - 10 * math.sin(t * 6), -90)))
            else:
                wob = (i == 1 and self.rounds % 2 == 1 and 1.6 < self.phase_t < 2.2)
                a = 70 + (40 * math.sin(t * 9) if wob else 0)
                kp = body_from_angles(cx + (0.04 * math.sin(t * 8) if wob else 0), 0.2, 0.68, ((a, a + 10), (20, 60)))
            kp[:, :2] += rng.normal(0, 0.002, (17, 2))
            out.append(kp)
        return out

    def log_extra(self):
        return "phase=%s dev=%.3f,%.3f" % (self.phase, self.last_dev[0], self.last_dev[1])
