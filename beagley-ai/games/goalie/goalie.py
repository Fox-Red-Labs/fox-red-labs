"""Goalie: beach balls fly in from the edges of the screen toward you; stop them with your hands or feet.

Each ball flies from an edge toward a spot within the player's reach (a hand spot or, if the feet are in view, a foot
spot), growing as it comes closer. A ring shows where it will arrive. Once it is close (the last 45 % of its flight) a
hand or foot touching it, or sweeping through it between two camera frames, saves it: a star, "SAVE!", the ball bounces
away. A ball nobody touches drops softly into the net behind the player; nothing is lost. The flight time ramps from
3.0 s to 1.9 s over the session, and later in the session two balls can be in the air per player.
"""
import math

import numpy as np

from common import gfx, sound
from common.app import Game
from common.players import ASPECT, CONF, L_AN, L_EL, L_SH, L_WR, R_AN, R_EL, R_SH, R_WR, body_from_angles, to_px

BALL_R = 92            # radius when it arrives, canvas pixels at 1280x720
BLOCK_FROM = 0.55      # fraction of the flight after which a touch saves it
TOUCH_PAD = 30
HAND_REACH = 0.3       # the hand point sits this far beyond the wrist along the forearm
BALL_COLORS = [[(60, 70, 240), (255, 255, 255), (40, 200, 255), (255, 255, 255), (230, 140, 40), (255, 255, 255)],
               [(60, 200, 90), (255, 255, 255), (210, 90, 220), (255, 255, 255), (40, 160, 255), (255, 255, 255)]]


def seg_circle_hit(ax, ay, bx, by, cx, cy, rad):
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((cx - ax) * dx + (cy - ay) * dy) / L2))
    px, py = ax + t * dx, ay + t * dy
    return (px - cx) ** 2 + (py - cy) ** 2 <= rad * rad


class Ball:
    __slots__ = ("slot", "sx", "sy", "tx", "ty", "T", "u", "arc", "state", "x", "y", "r", "vx", "vy", "spin", "rot", "fade", "style", "limb")

    def __init__(self, slot, sx, sy, tx, ty, T, arc, style, limb):
        self.slot, self.sx, self.sy, self.tx, self.ty, self.T, self.arc, self.style, self.limb = slot, sx, sy, tx, ty, T, arc, style, limb
        self.u, self.state, self.vx, self.vy, self.spin, self.rot, self.fade = 0.0, "fly", 0.0, 0.0, 3.0, 0.0, 1.0
        self.x, self.y, self.r = sx, sy, 0.0


def blockers(pl, w, h):
    """Hand and foot points of one player in canvas pixels: [(name, x, y)]."""
    kp = pl.kp
    pts = []
    for wi, ei, name in ((L_WR, L_EL, "L"), (R_WR, R_EL, "R")):
        if kp[wi][2] >= CONF:
            x, y = kp[wi][0], kp[wi][1]
            if kp[ei][2] >= CONF:
                x += HAND_REACH * (kp[wi][0] - kp[ei][0])
                y += HAND_REACH * (kp[wi][1] - kp[ei][1])
            pts.append(("h" + name, x * w, y * h))
    for ai, name in ((L_AN, "L"), (R_AN, "R")):
        if kp[ai][2] >= CONF:
            pts.append(("f" + name, kp[ai][0] * w, kp[ai][1] * h))
    return pts


class Goalie(Game):
    title = "Goalie"
    how = ("Stop the balls with your hands and feet!", "Every save is a star!")
    title_color = (90, 220, 120)
    celebrate_text = "Amazing saves!"

    def __init__(self, w, h, seed=None):
        super().__init__(w, h, seed)
        self.balls = []
        self.next_spawn = [1.0, 1.6]
        self.prev_pts = {}
        self.saves = 0
        self.misses = 0

    play_music = "match"

    def sounds(self):
        thump = sound.slide(160, 60, 0.15, 0.8)
        return {"match": sound.music(16, 126, seed=7, key=2) * 0.3, "save":np.concatenate([thump, sound.arpeggio([659.25, 783.99, 1046.5], step=0.06, dur=0.3)]),
                "whoosh": sound.whoosh(0.4), "net": sound.slide(400, 300, 0.25, 0.25), "launch": sound.whoosh(0.3, up=False) * 0.5}

    def make_background(self):
        import cv2
        w, h, k = self.w, self.h, self.k
        bg = gfx.vgradient(w, h, (235, 190, 120), (250, 225, 170))           # sky
        cv2.rectangle(bg, (0, int(h * 0.42)), (w, h), (80, 170, 70), -1)        # grass
        for i in range(8):                                                     # mown stripes
            y0 = int(h * 0.42 + (h * 0.58) * (i / 8) ** 1.2)
            y1 = int(h * 0.42 + (h * 0.58) * ((i + 1) / 8) ** 1.2)
            if i % 2:
                cv2.rectangle(bg, (0, y0), (w, y1), (90, 185, 80), -1)
        # the net behind the player: a diamond mesh, posts and crossbar in white
        net = bg.copy()
        step = int(46 * k)
        top, left, right, bottom = int(70 * k), int(60 * k), w - int(60 * k), int(h * 0.86)
        for x in range(left - h, right + h, step):
            cv2.line(net, (x, top), (x + (bottom - top), bottom), (255, 255, 255), max(1, int(2 * k)), cv2.LINE_AA)
            cv2.line(net, (x, top), (x - (bottom - top), bottom), (255, 255, 255), max(1, int(2 * k)), cv2.LINE_AA)
        mask = np.zeros((h, w), np.uint8)
        cv2.rectangle(mask, (left, top), (right, bottom), 255, -1)
        bg[mask > 0] = cv2.addWeighted(net, 0.35, bg, 0.65, 0)[mask > 0]
        post = max(10, int(22 * k))
        for (a, b) in (((left, bottom), (left, top)), ((left, top), (right, top)), ((right, top), (right, bottom))):
            cv2.line(bg, a, b, (180, 180, 180), post + 6, cv2.LINE_AA)
            cv2.line(bg, a, b, (255, 255, 255), post, cv2.LINE_AA)
        return bg

    # --- rules ---
    def start(self, players):
        self.balls = []
        self.next_spawn = [1.0, 1.8]
        self.prev_pts = {}

    def _spawn(self, pl, frac):
        k, w, h = self.k, self.w, self.h
        kp = pl.kp
        torso = pl.torso
        feet = kp[L_AN][2] >= CONF and kp[R_AN][2] >= CONF and max(kp[L_AN][1], kp[R_AN][1]) < 0.97
        if feet and self.rng.random() < 0.3:
            ai = self.rng.choice([L_AN, R_AN])
            side = -1 if ai == L_AN else 1
            tx = kp[ai][0] + side * self.rng.uniform(0.1, 0.4) * torso / ASPECT
            ty = kp[ai][1] - self.rng.uniform(0.0, 0.2) * torso
            limb = "foot"
        else:
            si = self.rng.choice([L_SH, R_SH])
            if kp[si][2] < CONF:
                si = L_SH if si == R_SH else R_SH
            if kp[si][2] < CONF:
                return False
            side = -1 if si == L_SH else 1
            ang = math.radians(self.rng.uniform(-20, 80))                      # out to the side, up to high up
            reach = self.rng.uniform(0.9, 1.4) * torso
            tx = kp[si][0] + side * math.cos(ang) * reach / ASPECT
            ty = kp[si][1] - math.sin(ang) * reach
            limb = "hand"
        tx = min(0.9, max(0.1, tx)) * w
        ty = min(0.9, max(0.18, ty)) * h
        edge = self.rng.choice(["left", "right", "top", "topleft", "topright"])
        if edge == "left":
            sx, sy = -60 * k, self.rng.uniform(0.2, 0.7) * h
        elif edge == "right":
            sx, sy = w + 60 * k, self.rng.uniform(0.2, 0.7) * h
        elif edge == "top":
            sx, sy = self.rng.uniform(0.2, 0.8) * w, -60 * k
        elif edge == "topleft":
            sx, sy = -40 * k, -40 * k
        else:
            sx, sy = w + 40 * k, -40 * k
        T = 3.0 - 1.1 * frac
        self.balls.append(Ball(pl.slot, sx, sy, tx, ty, T, self.rng.uniform(40, 140) * k, pl.slot, limb))
        self.events.append("launch")
        return True

    def update(self, dt, players, frac):
        k = self.k
        present = players.present()
        # spawn: one stream per player
        for pl in present:
            s = pl.slot
            self.next_spawn[s] -= dt
            flying = sum(1 for b in self.balls if b.slot == s and b.state == "fly")
            limit = 1 if frac < 0.45 else 2
            if self.next_spawn[s] <= 0 and flying < limit:
                if self._spawn(pl, frac):
                    self.next_spawn[s] = self.rng.uniform(2.4, 3.0) - 1.0 * frac
        # blockers with their last positions (a sweep between frames still counts)
        pts = {}
        for pl in present:
            for name, x, y in blockers(pl, self.w, self.h):
                key = (pl.slot, name)
                px, py = self.prev_pts.get(key, (x, y))
                pts[key] = (px, py, x, y)
        for b in self.balls:
            if b.state == "fly":
                b.u += dt / b.T
                u = min(1.0, b.u)
                e = u * u * (3 - 2 * u) * 0.35 + u * 0.65                           # a little ease-in
                b.x = b.sx + (b.tx - b.sx) * e
                b.y = b.sy + (b.ty - b.sy) * e - math.sin(math.pi * e) * b.arc
                b.r = BALL_R * k * (0.3 + 0.7 * u ** 1.4)
                b.rot += b.spin * dt
                if u >= BLOCK_FROM:
                    for (slot, name), (px, py, x, y) in pts.items():
                        if seg_circle_hit(px, py, x, y, b.x, b.y, b.r + TOUCH_PAD * k):
                            self._save(b, slot, x, y)
                            break
                if b.state == "fly" and b.u >= 1.0:
                    b.state, b.fade = "net", 1.0
                    b.vx, b.vy = (b.tx - b.sx) * 0.15, 40 * k
                    self.misses += 1
                    self.events.append("net")
                    if self.misses % 3 == 0:
                        self.say(self.rng.choice(["So close!", "Next one!", "Almost!"]), b.x, b.y - 80 * k, (255, 255, 255), 48)
            elif b.state == "saved":
                b.x += b.vx * dt
                b.y += b.vy * dt
                b.vy += 900 * k * dt
                b.r *= (1 - 0.9 * dt)
                b.rot += b.spin * dt
                b.fade -= dt * 0.9
            else:  # into the net: shrinks away behind the player
                b.x += b.vx * dt
                b.y += b.vy * dt
                b.r *= (1 - 2.2 * dt)
                b.fade -= dt * 2.0
        self.balls = [b for b in self.balls if b.fade > 0 and b.r > 3]
        self.prev_pts = {key: (v[2], v[3]) for key, v in pts.items()}

    def _save(self, b, slot, hx, hy):
        k = self.k
        b.state = "saved"
        dx, dy = b.x - hx, b.y - hy
        n = math.hypot(dx, dy) or 1.0
        sp = 900 * k
        b.vx, b.vy = dx / n * sp * 0.6 + (b.x - self.w / 2) * 0.6, -abs(dy / n) * sp * 0.5 - 500 * k
        b.spin = 12.0
        self.saves += 1
        self.star_for(slot, b.x, b.y, sound="save")
        self.parts.burst(b.x, b.y, n=10, kind="conf", size=(8 * k, 14 * k), speed=(200, 500))
        word = "SAVE!" if self.saves % 4 else self.rng.choice(["SUPER SAVE!", "WOW!", "GREAT BLOCK!"])
        self.say(word, b.x, b.y - 90 * k, gfx.PLAYER[slot], 72)

    # --- drawing ---
    def draw(self, frame, players):
        import cv2
        k = self.k
        # where each ball will land: a ring that tightens as it comes
        for b in self.balls:
            if b.state != "fly":
                continue
            u = min(1.0, b.u)
            rr = int(BALL_R * k * (1.9 - 0.9 * u))
            col = gfx.PLAYER[b.slot]
            th = max(3, int(6 * k))
            for i in range(12):
                a0 = i * 30 + self.t * 60
                cv2.ellipse(frame, (int(b.tx), int(b.ty)), (rr, rr), 0, a0, a0 + 18, col, th, cv2.LINE_AA)
            if u >= BLOCK_FROM:
                cv2.circle(frame, (int(b.tx), int(b.ty)), int(BALL_R * k * 0.25), col, -1, cv2.LINE_AA)
        # figures, then hand and foot pads so a child sees what blocks
        for pl in players.present():
            pts, conf = to_px(pl.kp, self.w, self.h)
            gfx.draw_puppet(frame, pts, conf, gfx.PLAYER[pl.slot], gfx.PLAYER_DARK[pl.slot], thick=max(14 * self.k, pl.torso * self.h * 0.27), glow=(255, 255, 255))
            for name, x, y in blockers(pl, self.w, self.h):
                r = int((34 if name[0] == "h" else 28) * k)
                cv2.circle(frame, (int(x), int(y)), r + int(5 * k), (255, 255, 255), -1, cv2.LINE_AA)
                cv2.circle(frame, (int(x), int(y)), r, gfx.PLAYER_DARK[pl.slot], -1, cv2.LINE_AA)
                cv2.circle(frame, (int(x), int(y)), int(r * 0.45), (255, 255, 255), -1, cv2.LINE_AA)
        # balls: far ones first, so a near ball covers a far one. Drawn straight in (six wedges, a rim, a shine): a
        # sprite per size and turn grew a cache of hundreds of resized pictures on the board.
        for b in sorted(self.balls, key=lambda b: b.r):
            if b.state == "fly":
                sh_y = int(self.h * (0.55 + 0.35 * min(1.0, b.u)))                       # shadow on the grass, nearer as it comes
                cv2.ellipse(frame, (int(b.x), sh_y), (int(b.r * 0.7), int(b.r * 0.15)), 0, 0, 360, (60, 140, 55), -1, cv2.LINE_AA)
            self._ball(frame, b.x, b.y, b.r, BALL_COLORS[b.style], b.rot)
        if not players.present():
            gfx.label(frame, "Step in front of the goal!", self.w / 2, self.h / 2, 64 * k, (255, 255, 255))

    def _ball(self, img, x, y, r, colors, rot):
        import cv2
        if r < 3:
            return
        c, R = (int(x), int(y)), int(r)
        cv2.circle(img, c, R + max(2, int(r * 0.06)), (255, 255, 255), -1, cv2.LINE_AA)
        n = len(colors)
        a0 = math.degrees(rot)
        for i in range(n):
            if colors[i] != (255, 255, 255):
                cv2.ellipse(img, c, (R, R), 0, a0 + i * 360.0 / n, a0 + (i + 1) * 360.0 / n, colors[i], -1, cv2.LINE_AA)
        cv2.circle(img, c, max(2, int(r * 0.2)), (255, 255, 255), -1, cv2.LINE_AA)
        if r > 12:
            cv2.ellipse(img, (int(x - r * 0.1), int(y - r * 0.1)), (int(r * 0.62), int(r * 0.62)), 0, 200, 250, (255, 255, 255), max(2, int(r * 0.12)), cv2.LINE_AA)

    # --- scripted players for --pose demo: a goalie who reaches for most balls ---
    def demo_script(self, t):
        rng = np.random.default_rng(int(t * 100))
        out = []
        for i, cx in enumerate((0.36, 0.66)):
            kp = body_from_angles(cx + 0.02 * math.sin(t * 1.5 + i), 0.22, 0.66, ((-60, -70), (-60, -70)))
            target = None
            for b in self.balls:
                if b.slot == i and b.state == "fly" and b.u > 0.35 and (int(b.tx) % 5) != 0:
                    target = b
            if target is not None:
                tx, ty = target.tx / self.w, target.ty / self.h
                if target.limb == "foot":
                    ai = 15 if tx < cx else 16
                    kp[ai, :2] += (np.array([tx, ty]) - kp[ai, :2]) * min(1.0, (target.u - 0.35) * 3)
                else:
                    wi, ei, si = (9, 7, 5) if tx < cx else (10, 8, 6)
                    f = min(1.0, (target.u - 0.35) * 3)
                    wr = kp[wi, :2] + (np.array([tx, ty]) - kp[wi, :2]) * f
                    kp[wi, :2] = wr
                    kp[ei, :2] = (kp[si, :2] + wr) / 2
            kp[:, :2] += rng.normal(0, 0.002, (17, 2))
            out.append(kp)
        return out

    def log_extra(self):
        return "saves=%d misses=%d balls=%d" % (self.saves, self.misses, len(self.balls))
