"""Jump & Duck: your runner races along a track; jump over the hurdles, duck under the flag lines.

At the start everyone stands still for 3 s, which measures each player's hip, shoulder and head height and their torso
length (the runner's "stand still" step, Game.calibrate). After that:
  jump  the hips and shoulders rise more than JUMP_RISE torso lengths above the standing height
  duck  the head drops more than DUCK_DROP torso lengths (or the shoulders more than 0.3)
Thresholds are in torso lengths, so they work for a small child and a parent alike; the standing height follows the
player slowly while they are neither jumping nor ducking, and starts again if they step much closer or farther.

Each player has a lane (one big lane for one player, two lanes for two). An obstacle counts as cleared when the right
move happened from 0.7 s before it reaches the runner to 0.3 s after. Cleared: a star. Not cleared: the runner bonks
it softly and it tumbles away ("Oops!"); nothing is lost. The track speeds up gently over the session.
"""
import math

import numpy as np

from common import gfx, sound
from common.app import Game
from common.players import CONF, L_HIP, L_SH, NOSE, R_HIP, R_SH, body_from_angles

JUMP_RISE = 0.15
DUCK_DROP = 0.35
WINDOW_BEFORE, WINDOW_AFTER = 0.7, 0.3
RUNNER_X = 0.26


def _avg(kp, a, b):
    if kp[a][2] >= CONF and kp[b][2] >= CONF:
        return float((kp[a][1] + kp[b][1]) / 2)
    return None


def body_heights(kp):
    """(hip y, shoulder y, nose y), each None if not seen."""
    return _avg(kp, L_HIP, R_HIP), _avg(kp, L_SH, R_SH), (float(kp[NOSE][1]) if kp[NOSE][2] >= CONF else None)


class Tracker:
    """One player's standing height and their current move."""

    def __init__(self, base_kp, torso):
        self.hip, self.sh, self.nose = body_heights(base_kp)
        self.torso = torso
        self.state = "stand"
        self.rise = 0.0
        self.drop = 0.0
        self.last = {"jump": -9.0, "duck": -9.0}
        self.off = 0.0

    def update(self, kp, torso, t):
        hip, sh, nose = body_heights(kp)
        T = self.torso
        rises = []
        if hip is not None and self.hip is not None:
            rises.append((self.hip - hip) / T)
        if sh is not None and self.sh is not None:
            rises.append((self.sh - sh) / T)
        self.rise = float(np.mean(rises)) if rises else 0.0
        drops = []
        if nose is not None and self.nose is not None:
            drops.append((nose - self.nose) / T)
        if sh is not None and self.sh is not None:
            drops.append((sh - self.sh) / T * (DUCK_DROP / 0.3))
        self.drop = max(drops) if drops else 0.0
        if self.rise > JUMP_RISE and self.drop < DUCK_DROP:
            self.state = "jump"
            self.last["jump"] = t
        elif self.drop > DUCK_DROP:
            self.state = "duck"
            self.last["duck"] = t
        else:
            self.state = "stand"
            # follow slow drift (a child leaning or shuffling) while standing
            if abs(self.rise) < 0.08 and self.drop < 0.15:
                a = 0.03
                if hip is not None and self.hip is not None:
                    self.hip += a * (hip - self.hip)
                if sh is not None and self.sh is not None:
                    self.sh += a * (sh - self.sh)
                if nose is not None and self.nose is not None:
                    self.nose += a * (nose - self.nose)
            # a big change of size means they stepped closer or farther: measure again from here
            if torso > 0 and abs(torso / T - 1) > 0.3:
                self.off += 1
                if self.off > 12:
                    self.hip, self.sh, self.nose, self.torso, self.off = hip or self.hip, sh or self.sh, nose or self.nose, torso, 0
            else:
                self.off = 0
        return self.state


class Obstacle:
    __slots__ = ("lane", "x", "kind", "state", "vy", "rot", "y_off", "resolved")

    def __init__(self, lane, x, kind):
        self.lane, self.x, self.kind, self.state, self.vy, self.rot, self.y_off, self.resolved = lane, x, kind, "come", 0.0, 0.0, 0.0, False


class JumpDuck(Game):
    title = "Jump & Duck"
    how = ("Jump over the hurdles!", "Duck under the flags!")
    title_color = (60, 190, 255)
    calibrate = True
    celebrate_text = "What a race!"

    def __init__(self, w, h, seed=None):
        super().__init__(w, h, seed)
        self.trk = {}
        self.pending = {}
        self.obs = []
        self.scroll = 0.0
        self.speed = 0.3
        self.next_obs = 2.5
        self.seq = []
        self.anim = {}
        self.cleared = 0
        self.bonks = 0
        self.count = 0
        self._pano = None

    play_music = "run"

    def sounds(self):
        # "clear" and "bonk" are the made-it and missed-it sounds: one bright and rising, one low and falling, both louder than the music
        return {"jump": sound.slide(300, 800, 0.22, 0.3), "duck": sound.slide(600, 250, 0.2, 0.26),
                "clear": sound.cheer(), "bonk": sound.womp(), "run": sound.music(16, 132, seed=5) * 0.3}

    # --- scenery: a tileable panorama 2 screens wide (sky, clouds, two rows of hills), scrolled by slicing ---
    def make_background(self):
        return gfx.vgradient(self.w, self.h, (250, 200, 140), (250, 235, 200))

    def pano(self):
        if self._pano is None:
            import cv2
            w, h, k = self.w, self.h, self.k
            P = np.concatenate([self.background()] * 2, axis=1).copy()
            W = 2 * w
            xs = np.arange(W)
            for amp, base, per, col in ((0.06, 0.52, W / 3, (150, 200, 140)), (0.05, 0.6, W / 5, (110, 185, 105))):
                ys = (h * (base + amp * np.sin(2 * np.pi * xs / per))).astype(np.int32)
                for x in range(W):
                    P[ys[x]:, x] = col
            rng = np.random.default_rng(4)
            for _ in range(7):
                cx, cy = rng.uniform(0, W), rng.uniform(0.08, 0.3) * h
                for dx, dy, r in ((0, 0, 36), (40, 8, 30), (-40, 8, 28), (20, -18, 26)):
                    for off in (0, W):                       # drawn twice so it wraps cleanly
                        cv2.circle(P, (int(cx + dx * k - off), int(cy + dy * k)), int(r * k), (255, 255, 255), -1, cv2.LINE_AA)
            self._pano = P
        return self._pano

    # --- layout ---
    def lanes(self, players):
        slots = sorted(set(list(self.trk.keys()) + [p.slot for p in players.present()]))[:2] or [0]
        if len(slots) == 1:
            return {slots[0]: (self.h * 0.84, 1.35)}
        return {slots[0]: (self.h * 0.5, 1.0), slots[1]: (self.h * 0.92, 1.0)}

    # --- rules ---
    def on_calibrated(self, base):
        self.trk = {s: Tracker(kp, self._torso(kp)) for s, kp in base.items()}

    @staticmethod
    def _torso(kp):
        from common.players import torso_len
        return torso_len(kp) or 0.25

    def start(self, players):
        self.obs = []
        self.next_obs = 2.0
        self.anim = {}
        self.pending = {}
        self.count = 0

    def update(self, dt, players, frac):
        k = self.k
        self.speed = 0.28 + 0.14 * frac                         # screen widths per second
        self.scroll += self.speed * self.w * dt
        lanes = self.lanes(players)
        # players: measure late joiners for 1 s, then track their moves
        for pl in players.present():
            s = pl.slot
            if s not in self.trk:
                buf = self.pending.setdefault(s, [])
                if pl.new:
                    buf.append(pl.kp.copy())
                if len(buf) >= 12:
                    self.trk[s] = Tracker(np.mean(np.stack(buf), axis=0), pl.torso)
                continue
            tr = self.trk[s]
            old = tr.state
            if pl.new:
                st = tr.update(pl.kp, self._torso(pl.kp), self.t)
                if st != old and st in ("jump", "duck"):
                    self.events.append(st)
                    a = self.anim.setdefault(s, {})
                    a[st] = 0.0
        for a in self.anim.values():
            for key in list(a):
                a[key] += dt
                if a[key] > 0.6:
                    del a[key]
        # obstacles: the same pattern in every lane, so two players get a fair race
        self.next_obs -= dt
        if self.next_obs <= 0:
            kind = self.rng.choice(["low", "low", "high"]) if self.count < 3 else self.rng.choice(["low", "high"])
            self.count += 1
            for s in lanes:
                self.obs.append(Obstacle(s, self.w + 120 * k, kind))
            self.next_obs = self.rng.uniform(2.2, 3.2) - 0.8 * frac
        rx = RUNNER_X * self.w
        for o in self.obs:
            if o.state == "come":
                o.x -= self.speed * self.w * dt
                arrive_dt = (o.x - rx) / (self.speed * self.w)          # seconds until it reaches the runner (negative after)
                if not o.resolved and arrive_dt <= -WINDOW_AFTER:
                    self._resolve(o, players, lanes)
                elif not o.resolved and o.lane in self.trk and arrive_dt <= 0:
                    tr = self.trk[o.lane]
                    need = "jump" if o.kind == "low" else "duck"
                    if self.t - tr.last[need] <= WINDOW_BEFORE + (-arrive_dt):
                        self._resolve(o, players, lanes)
            elif o.state == "bonk":
                o.x -= self.speed * self.w * dt * 0.4
                o.vy += 1600 * k * dt
                o.y_off += o.vy * dt
                o.rot += 6 * dt
            else:  # cleared: keeps scrolling away
                o.x -= self.speed * self.w * dt
        self.obs = [o for o in self.obs if o.x > -200 * k and o.y_off < self.h]

    def _resolve(self, o, players, lanes):
        o.resolved = True
        k = self.k
        ground, sc = lanes.get(o.lane, (self.h * 0.86, 1.0))
        rx = RUNNER_X * self.w
        tr = self.trk.get(o.lane)
        if tr is None:
            o.state = "pass"
            return
        need = "jump" if o.kind == "low" else "duck"
        if self.t - tr.last[need] <= WINDOW_BEFORE + WINDOW_AFTER:
            o.state = "pass"
            self.cleared += 1
            self.star_for(o.lane, rx, ground - 150 * k * sc, sound="clear")
            self.say(self.rng.choice(["Nice jump!", "Boing!", "Up and over!"]) if need == "jump" else self.rng.choice(["Great duck!", "Whoosh!", "Low and go!"]),
                     rx + 60 * k, ground - 230 * k * sc, gfx.PLAYER[o.lane], int(56 * sc + 8))
        else:
            o.state = "bonk"
            o.vy = -700 * k
            self.bonks += 1
            self.events.append("bonk")
            self.say("Oops!", rx + 40 * k, ground - 200 * k * sc, (255, 255, 255), int(50 * sc + 6))

    # --- drawing ---
    def draw(self, frame, players):
        import cv2
        k, w = self.k, self.w
        P = self.pano()
        off = int(self.scroll * 0.25) % w
        frame[:] = P[:, off:off + w]
        lanes = self.lanes(players)
        for s, (ground, sc) in lanes.items():
            self._lane(frame, ground, sc)
        for o in self.obs:
            if o.lane in lanes:
                self._obstacle(frame, o, *lanes[o.lane])
        for s, (ground, sc) in lanes.items():
            self._runner(frame, s, ground, sc, players)
        if not players.present():
            gfx.label(frame, "Step into the picture!", self.w / 2, self.h * 0.35, 58 * k, (255, 255, 255))

    def _lane(self, frame, ground, sc):
        import cv2
        k, w = self.k, self.w
        top = int(ground)
        bot = int(min(self.h, ground + 52 * k * sc))
        cv2.rectangle(frame, (0, top), (w, bot), (70, 120, 170), -1)            # dirt path
        cv2.line(frame, (0, top), (w, top), (60, 160, 60), max(4, int(10 * k * sc)), cv2.LINE_AA)
        dash = int(80 * k)
        off = int(self.scroll) % (dash * 2)
        y = int(top + (bot - top) * 0.55)
        for x in range(-off, w, dash * 2):
            cv2.line(frame, (x, y), (x + dash // 2, y), (120, 170, 220), max(3, int(6 * k * sc)), cv2.LINE_AA)

    def _obstacle(self, frame, o, ground, sc):
        import cv2
        k = self.k
        x = o.x
        if o.kind == "low":
            # a striped hurdle: two posts and a bar, knee high
            hgt, wid = 90 * k * sc, 120 * k * sc
            y = ground + o.y_off
            c, s_ = math.cos(o.rot), math.sin(o.rot)
            def R(dx, dy):
                return (int(x + dx * c - dy * s_), int(y + dx * s_ + dy * c))
            th = max(6, int(14 * k * sc))
            for dx in (-wid / 2, wid / 2):
                cv2.line(frame, R(dx, 0), R(dx, -hgt), (255, 255, 255), th, cv2.LINE_AA)
            cv2.line(frame, R(-wid / 2 - 8 * k, -hgt * 0.85), R(wid / 2 + 8 * k, -hgt * 0.85), (40, 60, 230), th + 8, cv2.LINE_AA)
            for i in range(4):
                a0 = -wid / 2 + i * wid / 4
                cv2.line(frame, R(a0 + 4, -hgt * 0.85), R(a0 + wid / 8, -hgt * 0.85), (255, 255, 255), th + 6, cv2.LINE_AA)
            cue, cue_y, col = "JUMP!", ground - hgt - 70 * k * sc, (60, 200, 60)
        else:
            # a line of bunting flags at head height, on a rope from two tall poles
            top = ground - 300 * k * sc + o.y_off
            wid = 170 * k * sc
            th = max(5, int(10 * k * sc))
            pole_top = top - 40 * k * sc
            for dx in (-wid / 2, wid / 2):
                cv2.line(frame, (int(x + dx), int(ground + o.y_off * 0.2)), (int(x + dx), int(pole_top)), (90, 120, 160), th, cv2.LINE_AA)
            cv2.line(frame, (int(x - wid / 2), int(top)), (int(x + wid / 2), int(top)), (60, 60, 60), max(3, int(4 * k)), cv2.LINE_AA)
            n = 5
            for i in range(n):
                fx = x - wid / 2 + (i + 0.5) * wid / n
                fl = 26 * k * sc
                pts = np.array([(fx - fl * 0.6, top), (fx + fl * 0.6, top), (fx, top + fl * 1.5)], np.int32)
                cv2.fillConvexPoly(frame, pts, gfx.PARTY[i % len(gfx.PARTY)], cv2.LINE_AA)
            cue, cue_y, col = "DUCK!", pole_top - 50 * k * sc, (40, 140, 255)
        rx = RUNNER_X * self.w
        if o.state == "come" and 0 < o.x - rx < 0.55 * self.w:
            pulse = 1 + 0.1 * math.sin(self.t * 12)
            gfx.label(frame, cue, x, cue_y, 52 * k * sc + 6, col, scale=pulse)

    def _runner(self, frame, s, ground, sc, players):
        """A round, friendly runner in the player's color. It follows the player's own jump height and squashes when
        they duck; little legs run all the time."""
        import cv2
        k = self.k
        x = RUNNER_X * self.w
        r = 62 * k * sc
        tr = self.trk.get(s)
        lift, squash = 0.0, 0.0
        if tr is not None:
            lift = max(0.0, min(1.0, tr.rise / 0.4)) * 170 * k * sc
            squash = max(0.0, min(1.0, tr.drop / 0.6))
        a = self.anim.get(s, {})
        if "jump" in a:
            lift = max(lift, math.sin(math.pi * min(1.0, a["jump"] / 0.6)) * 150 * k * sc)
        if "duck" in a:
            squash = max(squash, 0.8)
        for o in self.obs:                      # a bonk makes the runner wobble
            if o.lane == s and o.state == "bonk" and o.y_off < 120 * k:
                lift += 10 * k * math.sin(self.t * 40)
        ry = r * (1 - 0.4 * squash)
        rx_ = r * (1 + 0.25 * squash)
        cy = ground - ry - 34 * k * sc - lift
        col, dark = gfx.PLAYER[s], gfx.PLAYER_DARK[s]
        # shadow
        cv2.ellipse(frame, (int(x), int(ground + 6 * k)), (int(r * (0.9 - 0.3 * min(1, lift / (170 * k * sc + 1)))), int(10 * k * sc)), 0, 0, 360, (60, 90, 130), -1, cv2.LINE_AA)
        # legs
        ph = self.t * 14
        for i, sgn in enumerate((-1, 1)):
            lx = x + sgn * r * 0.35
            fx = lx + math.sin(ph + i * math.pi) * r * 0.35
            fy = ground - (0 if lift < 5 else 0.4 * r) - max(0.0, math.cos(ph + i * math.pi)) * r * 0.2 - lift
            cv2.line(frame, (int(lx), int(cy + ry * 0.6)), (int(fx), int(fy)), dark, max(6, int(16 * k * sc)), cv2.LINE_AA)
            cv2.ellipse(frame, (int(fx + 6 * k * sc), int(fy)), (int(16 * k * sc), int(9 * k * sc)), 0, 0, 360, dark, -1, cv2.LINE_AA)
        cv2.ellipse(frame, (int(x), int(cy)), (int(rx_ + 6 * k), int(ry + 6 * k)), 0, 0, 360, (255, 255, 255), -1, cv2.LINE_AA)
        cv2.ellipse(frame, (int(x), int(cy)), (int(rx_), int(ry)), 0, 0, 360, col, -1, cv2.LINE_AA)
        cv2.ellipse(frame, (int(x - rx_ * 0.3), int(cy - ry * 0.4)), (int(rx_ * 0.28), int(ry * 0.18)), -25, 0, 360, tuple(min(255, c + 70) for c in col), -1, cv2.LINE_AA)
        er = max(4, int(r * 0.17))
        for ex in (0.15, 0.55):
            cv2.circle(frame, (int(x + rx_ * ex), int(cy - ry * 0.15)), er + 3, (255, 255, 255), -1, cv2.LINE_AA)
            cv2.circle(frame, (int(x + rx_ * ex + 2), int(cy - ry * 0.12)), er, (40, 30, 30), -1, cv2.LINE_AA)
        cv2.ellipse(frame, (int(x + rx_ * 0.38), int(cy + ry * 0.28)), (int(r * 0.22), int(r * 0.14)), 0, 0, 180, (40, 30, 30), max(2, int(4 * k)), cv2.LINE_AA)
        # the player's number on the runner's side
        gfx.label(frame, "P%d" % (s + 1), x - rx_ * 0.45, cy + ry * 0.15, 30 * k * sc + 4, (255, 255, 255), stroke_color=dark)
        if tr is None and players.slots[s] is not None:
            gfx.label(frame, "Stand still...", x, cy - ry - 40 * k, 34 * k, (255, 255, 255))

    # --- scripted players for --pose demo: they jump and duck in time; player 2 misses every 4th one ---
    def demo_script(self, t):
        rng = np.random.default_rng(int(t * 100))
        out = []
        for i, cx in enumerate((0.38, 0.66)):
            dy = 0.0
            rx = RUNNER_X * self.w
            for o in self.obs:
                if o.lane != i or o.state != "come" or self.speed <= 0:
                    continue
                arrive = (o.x - rx) / (self.speed * self.w)
                if -0.1 < arrive < 0.35 and not (i == 1 and self.count % 4 == 0):
                    dy = -0.07 if o.kind == "low" else 0.1
            kp = body_from_angles(cx, 0.2 + dy, 0.66, ((-75, -80), (-75, -80)))
            kp[:, :2] += rng.normal(0, 0.002, (17, 2))
            out.append(kp)
        return out

    def log_extra(self):
        st = ",".join("%s:%s %.2f/%.2f" % (s, t.state, t.rise, t.drop) for s, t in sorted(self.trk.items()))
        return "cleared=%d bonks=%d %s" % (self.cleared, self.bonks, st)
