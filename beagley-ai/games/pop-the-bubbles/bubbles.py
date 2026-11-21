"""Pop the bubbles: game rules and drawing. No camera, no model and no sound in here, so it can be tested on its own.

Made for a 5-year-old: big slow bubbles, a big touch zone, a hand sweeping through a bubble pops it even between two camera frames,
nothing can be lost, no timer, no game over. Score is a number and a row of stars. Every ten pops a small party.
All art is drawn from circles, lines and stars. Positions are in canvas pixels; hands arrive as 0..1 and are scaled here.
"""
import math
import os
import random
import sys

import numpy as np

PALETTE = [(180, 140, 255), (255, 190, 120), (170, 235, 140), (120, 220, 255), (230, 150, 230), (150, 170, 255)]  # BGR pastels
HAND_R = 46          # drawn hand ring, canvas pixels at 1280x720
TOUCH_PAD = 34       # extra reach added to a bubble's radius when a hand touches it
TARGET_BUBBLES = 5
PARTY_EVERY = 10


class Bubble:
    __slots__ = ("x", "y", "r", "vy", "phase", "wob", "color")

    def __init__(self, x, y, r, vy, phase, wob, color):
        self.x, self.y, self.r, self.vy, self.phase, self.wob, self.color = x, y, r, vy, phase, wob, color


class Hand:
    __slots__ = ("id", "x", "y", "px", "py", "seen")

    def __init__(self, id, x, y, t):
        self.id, self.x, self.y, self.px, self.py, self.seen = id, x, y, x, y, t


def seg_circle_hit(ax, ay, bx, by, cx, cy, rad):
    """True when the segment A-B comes within rad of C: a fast sweep pops what it passes through."""
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((cx - ax) * dx + (cy - ay) * dy) / L2))
    px, py = ax + t * dx, ay + t * dy
    return (px - cx) ** 2 + (py - cy) ** 2 <= rad * rad


class BubbleGame:
    def __init__(self, w=1280, h=720, seed=None, target=TARGET_BUBBLES):
        self.w, self.h = w, h
        self.k = w / 1280.0
        self.rng = random.Random(seed)
        self.target = target
        self.bubbles = []
        self.hands = {}
        self.particles = []   # [x, y, vx, vy, life, color, size]
        self.rings = []       # [x, y, r, life, color]
        self.score = 0
        self.party = 0.0
        self.last_hand_t = None
        self.t = 0.0
        self.events = []      # ("pop", note_index) or ("party", 0), drained by the caller for sound
        for _ in range(target):
            self._spawn(initial=True)

    # ---- rules -------------------------------------------------------------------------------------------------------------
    def _spawn(self, initial=False):
        r = self.rng.uniform(58, 98) * self.k
        x = self.rng.uniform(r, self.w - r)
        y = self.rng.uniform(self.h * 0.25, self.h * 0.95) if initial else self.h + r + self.rng.uniform(0, 120) * self.k
        self.bubbles.append(Bubble(x, y, r, self.rng.uniform(55, 100) * self.k, self.rng.uniform(0, 6.28), self.rng.uniform(10, 26) * self.k,
                                   self.rng.choice(PALETTE)))

    def set_hands(self, hands, now):
        """hands: list of {"id", "x", "y"} in 0..1. Keeps a short memory per id so the ring glides and a sweep can be tested."""
        seen = set()
        for h in hands:
            hid = h["id"]
            x, y = h["x"] * self.w, h["y"] * self.h
            seen.add(hid)
            if hid in self.hands:
                o = self.hands[hid]
                o.px, o.py = o.x, o.y
                o.x, o.y = o.x + 0.65 * (x - o.x), o.y + 0.65 * (y - o.y)   # light smoothing against jitter
                o.seen = now
            else:
                self.hands[hid] = Hand(hid, x, y, now)
        for hid in [i for i, o in self.hands.items() if now - o.seen > 0.5]:
            del self.hands[hid]
        if hands:
            self.last_hand_t = now

    def update(self, dt, now=None):
        self.t += dt
        now = self.t if now is None else now
        reach = TOUCH_PAD * self.k + HAND_R * self.k * 0.5
        popped = []
        for b in self.bubbles:
            b.y -= b.vy * dt
            b.phase += dt * 1.6
            bx = b.x + math.sin(b.phase) * b.wob
            for h in self.hands.values():
                if seg_circle_hit(h.px, h.py, h.x, h.y, bx, b.y, b.r + reach):
                    popped.append((b, bx))
                    break
        for b in self.bubbles:                      # a bubble that floats off the top comes back from the bottom: nothing is lost
            if b.y < -b.r * 1.5:
                b.y = self.h + b.r + self.rng.uniform(0, 80) * self.k
                b.x = self.rng.uniform(b.r, self.w - b.r)
        before = self.score // PARTY_EVERY
        for b, bx in popped:
            self.bubbles.remove(b)
            self.score += 1
            self._burst(bx, b.y, b.color, b.r)
            self.events.append(("pop", (self.score - 1) % 5))
        if self.score // PARTY_EVERY > before:       # two pops in one tick can step over a multiple of ten
            self.party = 2.5
            self.events.append(("party", 0))
            for _ in range(60):
                self.particles.append([self.rng.uniform(0, self.w), -10, self.rng.uniform(-60, 60) * self.k, self.rng.uniform(150, 320) * self.k,
                                       2.8, self.rng.choice(PALETTE), self.rng.uniform(7, 13) * self.k])
        while len(self.bubbles) < self.target:
            self._spawn()
        for p in self.particles:
            p[0] += p[2] * dt
            p[1] += p[3] * dt
            p[3] += 260 * self.k * dt * (1 if p[6] > 6 and p[4] > 0 else 0.5)   # gentle fall
            p[4] -= dt
        self.particles = [p for p in self.particles if p[4] > 0]
        for r in self.rings:
            r[3] -= dt
        self.rings = [r for r in self.rings if r[3] > 0]
        self.party = max(0.0, self.party - dt)
        # hands that did not move this tick stop sweeping
        for h in self.hands.values():
            h.px, h.py = h.x, h.y

    def _burst(self, x, y, color, r):
        for i in range(16):
            a = self.rng.uniform(0, 6.28)
            sp = self.rng.uniform(120, 360) * self.k
            self.particles.append([x, y, math.cos(a) * sp, math.sin(a) * sp, self.rng.uniform(0.5, 0.9), color, self.rng.uniform(5, 10) * self.k])
        self.rings.append([x, y, r, 0.45, color])

    def drain_events(self):
        e, self.events = self.events, []
        return e

    # ---- drawing -----------------------------------------------------------------------------------------------------------
    # Look (2026-11-15, shared with the other camera games in ../common/gfx.py): see-through soap bubbles made once per
    # color and size as sprites, text drawn with a real font, a star badge, glowing hand markers.
    def _gfx(self):
        if getattr(self, "_g", None) is None:
            sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
            from common import gfx
            self._g = gfx
            self._bubble_sp = {}
        return self._g

    def _bubble_sprite(self, b):
        key = (b.color, int(b.r) // 4)
        sp = self._bubble_sp.get(key)
        if sp is None:
            sp = self._bubble_sp[key] = self._g.bubble_sprite(key[1] * 4 + 2, b.color)
        return sp

    def render(self, camera=None, people=None, idle_hint=True, debug=None):
        import cv2
        gfx = self._gfx()
        w, h, k = self.w, self.h, self.k
        # Speed (BeagleY-AI, 2026-11-04): the gradient took 43 ms and a mirrored resize of the camera 58 ms on every
        # frame. The gradient is made once; the camera background is remade only when a new camera frame arrives
        # (pose runs about 13 a second, drawing wants 30), resizing first and mirroring after (18.6 ms).
        if getattr(self, "_sky", None) is None or self._sky.shape[:2] != (h, w):
            self._sky = gfx.vgradient(w, h, (255, 215, 150), (235, 190, 255))          # sky blue to soft pink
            for x, y, col in ((0.15, 0.2, (255, 255, 255)), (0.85, 0.75, (255, 230, 250))):
                gfx.radial_glow(self._sky, x * w, y * h, h * 0.6, col, 0.35)
            self._bg_src, self._bg = None, self._sky
        if camera is None:
            self._bg_src, self._bg = None, self._sky
        elif camera is not self._bg_src:
            cam = cv2.flip(cv2.resize(camera, (w, h)), 1)                  # mirrored, so the screen is a mirror
            self._bg, self._bg_src = cv2.addWeighted(cam, 0.45, self._sky, 0.55, 0), camera
        frame = self._bg.copy()
        for b in self.bubbles:
            cx, cy = b.x + math.sin(b.phase) * b.wob, b.y
            sp = self._bubble_sprite(b)
            sq = 1.0 + 0.04 * math.sin(b.phase * 2.3)                      # a soft wobble of the skin
            gfx.blit(frame, gfx.scaled(sp, sq) if abs(sq - 1) > 0.02 else sp, cx, cy)
        for r in self.rings:
            f = 1 - r[3] / 0.45
            cv2.circle(frame, (int(r[0]), int(r[1])), int(r[2] * (1 + 0.6 * f)), (255, 255, 255), max(2, int(7 * k * (1 - f))), cv2.LINE_AA)
            cv2.circle(frame, (int(r[0]), int(r[1])), int(r[2] * (1 + 0.45 * f)), r[4], max(2, int(5 * k * (1 - f))), cv2.LINE_AA)
        for p in self.particles:
            gfx.star(frame, p[0], p[1], p[6] * (min(1.0, p[4] / 0.3)), p[5], p[0] * 0.01 + p[4] * 3)
        if debug and people:
            for pe in people:
                self._debug_person(frame, pe, debug)
        for hd in self.hands.values():                                      # the player's hands: glowing gold discs
            c = (int(hd.x), int(hd.y))
            pulse = 1 + 0.08 * math.sin(self.t * 8)
            cv2.circle(frame, c, int((HAND_R + 12) * k * pulse), (255, 255, 255), -1, cv2.LINE_AA)
            cv2.circle(frame, c, int(HAND_R * k), (40, 180, 255), -1, cv2.LINE_AA)
            cv2.circle(frame, c, int(HAND_R * k * 0.62), (90, 220, 255), -1, cv2.LINE_AA)
            gfx.star(frame, c[0], c[1], HAND_R * k * 0.42, (255, 255, 255), self.t * 2)
        self._score_badge(frame)
        if idle_hint and (self.last_hand_t is None or self.t - self.last_hand_t > 5.0 and not self.hands):
            self._hint(frame)
        if self.party > 0:
            self._banner(frame)
        return frame

    def _star(self, img, x, y, size, color, life=1.0, fill=True):
        self._gfx().star(img, x, y, size, color)

    def _score_badge(self, frame):
        import cv2
        gfx, k = self._gfx(), self.k
        x0, y0, bw, bh = int(24 * k), int(20 * k), int(250 * k), int(90 * k)
        gfx.rounded_rect(frame, x0, y0, x0 + bw, y0 + bh, (200, 110, 40), int(45 * k))
        gfx.rounded_rect(frame, x0 + 5 * k, y0 + 5 * k, x0 + bw - 5 * k, y0 + bh - 5 * k, (255, 170, 70), int(40 * k))
        if getattr(self, "_star_sp", None) is None:
            self._star_sp = gfx.star_sprite(34 * k)
        gfx.blit(frame, self._star_sp, x0 + 52 * k, y0 + bh / 2)
        gfx.label(frame, str(self.score), x0 + 165 * k, y0 + bh / 2, 62 * k, (255, 255, 255), stroke_color=(200, 110, 40))
        n = self.score % PARTY_EVERY
        for i in range(PARTY_EVERY):     # ten dots to the next party
            c = (int(x0 + (22 + i * 23) * k), int(y0 + bh + 20 * k))
            cv2.circle(frame, c, int(10 * k), (255, 255, 255), -1, cv2.LINE_AA)
            cv2.circle(frame, c, int(7 * k), (40, 200, 255) if i < n else (230, 215, 200), -1, cv2.LINE_AA)

    def _hint(self, frame):
        import cv2
        gfx, k = self._gfx(), self.k
        pulse = 0.5 + 0.5 * math.sin(self.t * 3)
        cx, cy = self.w // 2, int(self.h * 0.45)
        cv2.circle(frame, (cx, cy), int((90 + 18 * pulse) * k), (255, 255, 255), int(14 * k), cv2.LINE_AA)
        cv2.circle(frame, (cx, cy), int((90 + 18 * pulse) * k), (40, 180, 255), int(8 * k), cv2.LINE_AA)
        gfx.star(frame, cx, cy, 50 * k, (40, 210, 255), self.t)
        gfx.label(frame, "Wave your hands!", cx, int(cy + 180 * k), 76 * k, (255, 255, 255), scale=1 + 0.04 * pulse)

    def _banner(self, frame):
        gfx, k = self._gfx(), self.k
        bounce = 1 + 0.08 * math.sin(self.t * 12)
        for i, c in enumerate(PALETTE):
            gfx.star(frame, self.w * (0.2 + 0.12 * i), self.h * 0.5 + 20 * math.sin(self.t * 6 + i), 48 * k * bounce, c, self.t * 2 + i)
        gfx.label(frame, "%d!" % self.score, self.w // 2, self.h * 0.5 - 90 * k, 190 * k, (60, 170, 255), scale=bounce)
        gfx.label(frame, "Bubble party!", self.w // 2, self.h * 0.5 + 60 * k, 80 * k, (255, 255, 255))

    def _debug_person(self, frame, pe, cam_wh):
        import cv2
        fw, fh = cam_wh
        kp = pe["kp"]
        pairs = [(5, 7), (7, 9), (6, 8), (8, 10), (5, 6), (5, 11), (6, 12), (11, 12)]
        def pt(i):
            return int((1 - kp[i][0] / fw) * self.w), int(kp[i][1] / fh * self.h)
        for a, b in pairs:
            if kp[a][2] > 0.3 and kp[b][2] > 0.3:
                cv2.line(frame, pt(a), pt(b), (255, 255, 255), 3, cv2.LINE_AA)
