"""Simon Says Poses: a big glowing figure shows a pose; copy it and hold it for half a second.

Poses: arms up, a T, a star, hands on your head, one leg. A pose is matched from joint angles (upper arm, forearm,
thigh direction, players.seg_angle) with wide tolerances, plus a check for the hands-on-head distance and the raised
foot. A match gives the player a star and confetti. When every player in view has matched, or after POSE_TIME seconds,
the next pose comes ("Good try!" for anyone who did not get it: no failure, no out).
"""
import math

import numpy as np

from common import gfx, sound
from common.app import Game
from common.players import (CONF, L_AN, L_EL, L_HIP, L_KN, L_SH, L_WR, NOSE, R_AN, R_EL, R_HIP, R_KN, R_SH, R_WR,
                            ASPECT, body_from_angles, seg_angle, to_px)

HOLD = 0.5          # seconds a pose must be held
POSE_TIME = 9.0     # seconds before the next pose comes anyway
NEXT_GAP = 1.6      # celebration between poses
STAND = ((-90, -90), (-90, -90))

# arms: ((L upper arm, L forearm), (R upper arm, R forearm)) for the drawing; check: what must hold to match
POSES = {
    "arms_up": {"name": "Arms up|high!", "arms": ((80, 88), (80, 88)), "legs": STAND,
                "check": {"arms": ((80, 40), (85, 45))}},
    "t": {"name": "Make|a T!", "arms": ((0, 0), (0, 0)), "legs": STAND,
          "check": {"arms": ((0, 28), (0, 35))}},
    "star": {"name": "Be a|star!", "arms": ((40, 40), (40, 40)), "legs": ((-62, -62), (-62, -62)),
             "check": {"arms": ((40, 28), (40, 38)), "legs": (-62, 17)}},
    "head": {"name": "Hands on|your head!", "arms": ((30, 150), (30, 150)), "legs": STAND,
             "check": {"head": True}},
    "one_leg": {"name": "Stand on|one leg!", "arms": ((-55, -50), (-55, -50)), "legs": ((-90, -90), (-15, -100)),
                "check": {"one_leg": True}},
}
ORDER = ["arms_up", "t", "star", "head", "one_leg"]


def _adiff(a, b):
    return abs((a - b + 180) % 360 - 180)


def match(kp, torso, pid):
    """(matched, score 0..1) for one body (mirrored 0..1 keypoints) against pose pid."""
    chk = POSES[pid]["check"]
    parts = []
    if "arms" in chk:
        (ua, ua_tol), (fa, fa_tol) = chk["arms"]
        for side, (sh, el, wr) in ((-1, (L_SH, L_EL, L_WR)), (1, (R_SH, R_EL, R_WR))):
            a1, a2 = seg_angle(kp, sh, el, side), seg_angle(kp, el, wr, side)
            parts.append(a1 is not None and _adiff(a1, ua) <= ua_tol)
            parts.append(a2 is not None and _adiff(a2, fa) <= fa_tol)
    if "legs" in chk:
        th, tol = chk["legs"]
        seen = 0
        for side, (hp, kn) in ((-1, (L_HIP, L_KN)), (1, (R_HIP, R_KN))):
            a = seg_angle(kp, hp, kn, side)
            if a is not None:
                seen += 1
                parts.append(_adiff(a, th) <= tol)
        if seen == 0:
            # knees out of the picture: the ankles spread wide count instead; nothing visible, the arms decide
            if kp[L_AN][2] >= CONF and kp[R_AN][2] >= CONF:
                parts.append(abs(kp[L_AN][0] - kp[R_AN][0]) * ASPECT > 1.0 * torso)
    if chk.get("head"):
        if kp[NOSE][2] < CONF:
            parts.append(False)
        for side, (sh, el, wr) in ((-1, (L_SH, L_EL, L_WR)), (1, (R_SH, R_EL, R_WR))):
            if min(kp[wr][2], kp[NOSE][2], kp[sh][2]) < CONF:
                parts += [False, False]
                continue
            d = math.hypot((kp[wr][0] - kp[NOSE][0]) * ASPECT, kp[wr][1] - kp[NOSE][1])
            parts.append(d < 0.75 * torso and kp[wr][1] < kp[sh][1])
            parts.append(kp[el][2] >= CONF and (kp[el][0] - kp[sh][0]) * side > -0.05 * torso / ASPECT)   # elbows out to the side
    if chk.get("one_leg"):
        ok = False
        if kp[L_AN][2] >= CONF and kp[R_AN][2] >= CONF:
            ok = abs(kp[L_AN][1] - kp[R_AN][1]) > 0.3 * torso
        for hp, kn in ((L_HIP, L_KN), (R_HIP, R_KN)):
            if kp[hp][2] >= CONF and kp[kn][2] >= CONF and kp[kn][1] < kp[hp][1] + 0.45 * torso:
                ok = True                      # a knee lifted up toward the hip
        parts.append(ok)
    if not parts:
        return False, 0.0
    score = sum(parts) / len(parts)
    return all(parts), score


class SimonPoses(Game):
    title = "Simon Says Poses"
    how = ("Copy the glowing pose!", "Hold it still to win a star!")
    title_color = (255, 170, 60)
    celebrate_text = "Fantastic posing!"

    def __init__(self, w, h, seed=None):
        super().__init__(w, h, seed)
        self.pose = ORDER[0]
        self.pose_t = 0.0
        self.phase = "show"
        self.hold = [0.0, 0.0]
        self.done = [False, False]
        self.score = [0.0, 0.0]
        self.bag = []
        self.count = 0
        self._target_cache = {}

    play_music = "tune"

    def sounds(self):
        return {"tune": sound.music(16, 104, seed=9, key=-2) * 0.26, "match":sound.arpeggio([659.25, 783.99, 1046.5, 1318.5], step=0.07, dur=0.45, vol=0.4),
                "newpose": sound.arpeggio([523.25, 783.99], step=0.1, dur=0.3), "try": sound.slide(500, 700, 0.3, 0.3),
                "holdtick": sound.beep(1200, 0.06, 0.15)}

    def make_background(self):
        w, h = self.w, self.h
        bg = gfx.vgradient(w, h, (120, 70, 40), (200, 120, 80))           # deep blue to soft blue
        gfx.radial_glow(bg, w * 0.18, h * 0.55, h * 0.7, (255, 210, 150), 0.35)
        rng = np.random.default_rng(2)
        for _ in range(40):                                               # little twinkles
            gfx.star(bg, rng.uniform(0, w), rng.uniform(0, h * 0.95), rng.uniform(3, 7) * self.k, (255, 240, 220))
        gfx.panel(bg, 20 * self.k, 120 * self.k, w * 0.36 - 20 * self.k, h - 20 * self.k, (255, 255, 255), 0.18, int(40 * self.k))
        return bg

    # --- rules ---
    def start(self, players):
        self.bag = []
        self.count = 0
        self._next(first=True)

    def _next(self, first=False):
        if not self.bag:
            self.bag = ORDER[:]
            self.rng.shuffle(self.bag)
            if self.bag[0] == self.pose and not first:
                self.bag.append(self.bag.pop(0))
        self.pose = self.bag.pop(0)
        self.pose_t = 0.0
        self.phase = "show"
        self.hold = [0.0, 0.0]
        self.done = [False, False]
        self.count += 1
        self.events.append("newpose")

    def update(self, dt, players, frac):
        self.pose_t += dt
        present = players.present()
        if self.phase == "show":
            for pl in present:
                s = pl.slot
                if self.done[s]:
                    continue
                ok, sc = match(pl.kp, pl.torso, self.pose)
                self.score[s] = 0.7 * self.score[s] + 0.3 * sc
                self.hold[s] = self.hold[s] + dt if ok else max(0.0, self.hold[s] - dt * 2)
                if self.hold[s] >= HOLD:
                    self.done[s] = True
                    x, y = self._stage(pl.kp[NOSE][0], pl.kp[NOSE][1]) if pl.kp[NOSE][2] > CONF else (pl.center()[0] * self.w, pl.center()[1] * self.h)
                    self.star_for(s, x, y, sound="match")
                    self.parts.burst(x, y, n=30, kind="conf", speed=(250, 600), size=(8 * self.k, 15 * self.k), up=200)
                    self.say(self.rng.choice(["Yes!", "Perfect!", "You got it!", "Super!"]), x, y - 110 * self.k, gfx.PLAYER[s], 70)
            need = [pl.slot for pl in present]
            if (need and all(self.done[s] for s in need)) or self.pose_t >= POSE_TIME:
                if self.pose_t >= POSE_TIME:
                    for pl in present:
                        if not self.done[pl.slot]:
                            x, y = self._stage(pl.center()[0], pl.center()[1] - 0.2)
                            self.say("Good try!", x, y, (255, 255, 255), 56)
                            self.events.append("try")
                self.phase, self.pose_t = "next", 0.0
                self.parts.rain(self.w, 24)
        elif self.pose_t >= NEXT_GAP:
            self._next()

    def _target_sprite(self, pid, showing):
        """The golden target figure, drawn once per pose into a sprite (drawing it every frame cost several ms on the board)."""
        import cv2
        kp = self.target_kp(pid)
        pts, conf = to_px(kp, self.w, self.h)
        x0, y0 = int(max(0, pts[:, 0].min() - 80 * self.k)), int(max(0, pts[:, 1].min() - 90 * self.k))
        x1, y1 = int(min(self.w, pts[:, 0].max() + 80 * self.k)), int(min(self.h, pts[:, 1].max() + 60 * self.k))
        img = np.zeros((y1 - y0, x1 - x0, 3), np.uint8)
        glow = (180, 240, 255) if showing else (150, 255, 150)
        gfx.draw_puppet(img, pts - (x0, y0), conf, (60, 210, 255), (30, 140, 230), thick=26 * self.k, glow=glow, outline=True)
        # alpha: solid inside; on the outer edge the anti-aliased glow faded toward black, so its brightness is its coverage
        cov = img.max(axis=2)
        inside = cv2.erode((cov > 0).astype(np.uint8), np.ones((3, 3), np.uint8))
        a = np.where(inside > 0, 255, cov).astype(np.uint8)
        edge = (inside == 0) & (cov > 0)
        img[edge] = np.clip(img[edge].astype(np.float32) * 255.0 / cov[edge, None], 0, 255).astype(np.uint8)
        sp = gfx.Sprite(img, a)
        sp.fast = True
        return sp, (x0 + x1) / 2, (y0 + y1) / 2

    # The players' figures are drawn in the right two-thirds of the screen (the target pose has the left third).
    def _stage(self, x, y):
        return (0.38 + 0.62 * x) * self.w, y * self.h

    def _stage_pts(self, kp):
        pts, conf = to_px(kp, self.w, self.h)
        c = kp[conf >= CONF, :2].mean(axis=0) if (conf >= CONF).any() else np.array([0.5, 0.5])
        s = 0.86
        pts = (pts - np.array([c[0] * self.w, c[1] * self.h])) * s + np.array([(0.38 + 0.62 * c[0]) * self.w, c[1] * self.h])
        return pts, conf

    # --- drawing ---
    def target_kp(self, pid):
        p = POSES[pid]
        return body_from_angles(0.18, 0.53, 0.4, p["arms"], p["legs"])

    def draw(self, frame, players):
        import cv2
        k = self.k
        p = POSES[self.pose]
        cx = 0.18 * self.w
        # left column: "Simon says", the pose name on two lines, the golden target figure, time left for this pose
        if self.phase == "show":
            sc = 1.0 + 0.3 * max(0.0, 1 - self.pose_t / 0.25)
            gfx.label(frame, "Simon says:", cx, 160 * k, 34 * k, (255, 255, 255))
            for i, line in enumerate(p["name"].split("|")):
                gfx.label(frame, line, cx, (212 + 56 * i) * k, 58 * k, (60, 210, 255), scale=sc)
        else:
            gfx.label(frame, "Next pose...", cx, 230 * k, 50 * k, (255, 255, 255))
        key = (self.pose, self.phase == "show")
        if key not in self._target_cache:
            self._target_cache[key] = self._target_sprite(*key)
        sp, cx_, cy_ = self._target_cache[key]
        breathe = 1 + 0.02 * math.sin(self.t * 3)
        gfx.blit(frame, gfx.scaled(sp, breathe), cx_, cy_)
        if self.phase == "show":
            f = max(0.0, 1 - self.pose_t / POSE_TIME)
            x0, x1, y = cx - 170 * k, cx + 170 * k, self.h - 50 * k
            gfx.rounded_rect(frame, x0, y, x1, y + 16 * k, (255, 255, 255), int(8 * k))
            if f > 0.03:
                gfx.rounded_rect(frame, x0, y, x0 + (x1 - x0) * f, y + 16 * k, (60, 210, 255), int(8 * k))
        # the players
        for pl in players.present():
            s = pl.slot
            pts, conf = self._stage_pts(pl.kp)
            done = self.done[s]
            glow = (120, 255, 140) if done else (255, 255, 255)
            gfx.draw_puppet(frame, pts, conf, gfx.PLAYER[s], gfx.PLAYER_DARK[s], thick=max(14 * self.k, pl.torso * self.h * 0.27), glow=glow)
            if pl.kp[NOSE][2] > CONF and self.phase == "show":
                hx, hy = pts[NOSE]
                hx += pl.torso * self.h * 0.5 + 50 * k        # beside the head
                r = int(30 * k)
                cv2.circle(frame, (int(hx), int(hy)), r + 6, (255, 255, 255), -1, cv2.LINE_AA)
                if done:
                    cv2.circle(frame, (int(hx), int(hy)), r, (90, 200, 90), -1, cv2.LINE_AA)
                    cv2.polylines(frame, [np.array([(hx - r * 0.45, hy), (hx - r * 0.1, hy + r * 0.38), (hx + r * 0.5, hy - r * 0.35)], np.int32)],
                                  False, (255, 255, 255), max(3, int(7 * k)), cv2.LINE_AA)
                else:
                    f = min(1.0, self.hold[s] / HOLD)
                    cv2.circle(frame, (int(hx), int(hy)), r, (235, 225, 215), -1, cv2.LINE_AA)
                    if f > 0:
                        cv2.ellipse(frame, (int(hx), int(hy)), (r, r), -90, 0, 360 * f, (90, 200, 90), int(10 * k), cv2.LINE_AA)
        if not players.present():
            gfx.label(frame, "Step into the picture!", self.w * 0.68, self.h / 2, 58 * k, (255, 255, 255))

    # --- scripted players for --pose demo: player 1 copies each pose after 1.5 s, player 2 after 3 s (not 'one leg') ---
    def demo_script(self, t):
        rng = np.random.default_rng(int(t * 100))
        p = POSES[self.pose]
        out = []
        for i, cx in enumerate((0.3, 0.72)):
            delay = 1.5 if i == 0 else 3.0
            f = 0.0 if self.phase != "show" else min(1.0, max(0.0, (self.pose_t - delay) / 0.8))
            if i == 1 and self.pose == "one_leg":
                f = 0.0
            arms = tuple(tuple(-80 + (a + 80) * f for a in side) for side in p["arms"])
            legs = tuple(tuple(-90 + (a + 90) * f for a in side) for side in p["legs"])
            kp = body_from_angles(cx, 0.24, 0.66, arms, legs)
            kp[:, :2] += rng.normal(0, 0.002, (17, 2))
            out.append(kp)
        return out

    def log_extra(self):
        return "pose=%s n=%d score=%.2f,%.2f" % (self.pose, self.count, self.score[0], self.score[1])
