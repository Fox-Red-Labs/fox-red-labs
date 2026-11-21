"""The shared frame of every camera game: start screen, get-ready step, a timed session, the celebration, and the
"Plug in the camera" screen. A game subclasses Game and fills in its own rules and drawing; run() does the rest.

  attract    title, how to play, the players' figures; raise both hands for a second (or press A / Enter) to start
  ready      3-2-1, or a 3 s "stand still" when the game needs each player's height (Game.calibrate)
  play       Game.update / Game.draw for --session seconds (default 150); stars per player in the top corners
  celebrate  confetti and each player's stars; raise hands or A to play again, B to finish
  nocam      no camera found or it stopped: "Plug in the camera", any button (or 60 s) ends the program

No failure state anywhere: nobody is ever out, there is no game over, stars only go up.
Live camera frames are never written anywhere (--shots refuses a live camera: screenshots come from clips or scripts).
"""
import argparse
import math
import os
import sys
import time

import numpy as np

from . import display, gfx, inputs, pose, sound
from .players import CONF, NOSE, L_WR, R_WR, Players, to_px

STATES = ("nocam", "attract", "ready", "play", "celebrate")


class Floater:
    __slots__ = ("sp", "x", "y", "t", "life", "vy")

    def __init__(self, sp, x, y, life=1.1, vy=-90):
        self.sp, self.x, self.y, self.t, self.life, self.vy = sp, x, y, 0.0, life, vy


class Game:
    """Base class. Override what you need. Sizes are for 1280x720; multiply by self.k."""
    title = "Camera game"
    how = ("Move your body!", "")
    title_color = (60, 200, 255)
    calibrate = False           # True: the ready step is a 3 s "stand still" and on_calibrated gets each player's pose
    celebrate_text = "Great job!"
    music = None                # name of a bank entry to loop on the start and celebration screens (None: quiet)
    play_music = None           # name of a bank entry to loop while the game is played (None: effects only)

    def __init__(self, w, h, seed=None):
        import random
        self.w, self.h, self.k = w, h, w / 1280.0
        self.rng = random.Random(seed)
        self.parts = gfx.Particles(seed=seed)
        self.stars = [0, 0]
        self.events = []
        self.floaters = []
        self.t = 0.0
        self._bg = None

    # --- to override ---
    def sounds(self):
        return {}

    def make_background(self):
        return gfx.vgradient(self.w, self.h, (120, 60, 40), (200, 120, 90))

    def start(self, players):
        pass

    def on_calibrated(self, base):
        """base: {slot: (17, 3) mean keypoints while standing still}."""
        pass

    def update(self, dt, players, frac):
        """frac: 0 at the start of the session, 1 at the end."""
        pass

    def draw(self, frame, players):
        pass

    def end(self):
        pass

    def demo_script(self, t):
        """Scripted bodies for --pose demo: list of (17, 3) arrays. Default: one person waving."""
        from .players import body_from_angles
        a = 60 * math.sin(t * 3)
        return [body_from_angles(0.5, 0.18, 0.75, ((a, a + 30), (a, a + 30)))]

    def log_extra(self):
        return ""

    # --- helpers for games ---
    def background(self):
        if self._bg is None:
            self._bg = self.make_background()
        return self._bg

    def star_for(self, slot, x, y, n=1, sound="star"):
        self.stars[slot] += n
        self.parts.burst(x, y, n=14, kind="star", speed=(160, 420), size=(8 * self.k, 15 * self.k))
        self.events.append(sound)

    def say(self, s, x, y, color=gfx.WHITE, size=64, life=1.1, stroke_color=gfx.INK):
        self.floaters.append(Floater(gfx.text(s, size * self.k, color, stroke_color=stroke_color), x, y, life))

    def draw_floaters(self, frame, dt):
        keep = []
        for f in self.floaters:
            f.t += dt
            if f.t < f.life:
                keep.append(f)
                pop = 1.0 + 0.35 * max(0.0, 1 - f.t / 0.18) if f.t < 0.18 else 1.0
                s = min(1.0, f.t / 0.12) * pop
                sp = gfx.scaled(f.sp, max(0.2, s))
                x = min(self.w - sp.w / 2 - 8, max(sp.w / 2 + 8, f.x))
                y = max(110 * self.k + sp.h / 2, f.y + f.vy * f.t * self.k)       # below the star badges, never off the top
                gfx.blit(frame, sp, x, y)
        self.floaters = keep

    def puppets(self, frame, players, alpha_glow=True):
        for pl in players.present():
            pts, conf = to_px(pl.kp, self.w, self.h)
            gfx.draw_puppet(frame, pts, conf, gfx.PLAYER[pl.slot], gfx.PLAYER_DARK[pl.slot], thick=max(14 * self.k, pl.torso * self.h * 0.27),
                            glow=(255, 255, 255) if alpha_glow else None)


def hands_up(pl):
    kp = pl.kp
    if min(kp[NOSE][2], kp[L_WR][2], kp[R_WR][2]) < CONF:
        return False
    lift = 0.15 * pl.torso
    return kp[L_WR][1] < kp[NOSE][1] - lift and kp[R_WR][1] < kp[NOSE][1] - lift


class Runner:
    def __init__(self, game_cls, a, cam):
        self.a = a
        self.w, self.h = [int(v) for v in (a.size or ("960x540" if a.display in ("mjpeg", "gst") else "1280x720")).split("x")]
        self.k = self.w / 1280.0
        self.game = game_cls(self.w, self.h, seed=a.seed)
        bank = {"go": sound.arpeggio([523.25, 659.25, 783.99], step=0.08, dur=0.35), "tick": sound.beep(660, 0.15),
                "tock": sound.beep(990, 0.3), "star": sound.sparkle(1), "party": sound.big_fanfare(),
                "hold": sound.beep(520, 0.08, 0.2)}
        bank.update(self.game.sounds())
        self.snd = sound.Sound(bank, a.mute)
        self.btn = inputs.Buttons()
        self.players = Players(max_players=a.players)
        self.cam = cam
        self.live = pose.is_live(cam)
        self.kind = a.pose
        self.worker = None
        self.state = "attract"
        self.state_t = 0.0
        self.hold = {}
        self.pip = None
        self.pip_src = None
        self.cal = {}
        self.debug = a.debug
        self.cele_shown = [0.0, 0.0]
        self.exit_code = 0
        self.shots_dir = a.shots
        if self.shots_dir and self.live:
            print("screenshots are off: the source is a live camera (only clips and scripted input are captured)", flush=True)
            self.shots_dir = None
        self.shot_next = {}
        self.no_one_since = 0.0

    # --- pose source ---
    def open_source(self):
        try:
            if self.kind in ("cpu", "tidl") and not self.cam:
                raise RuntimeError("no camera found")
            self.worker = pose.make_worker(self.kind, self.cam, self.a.model, script=self.game.demo_script if self.kind == "demo" else None)
            self.worker.start()
            return True
        except Exception as e:
            print("camera: %s" % e, flush=True)
            self.worker = None
            return False

    def set_state(self, s):
        if s == self.state:
            return
        print("%.1f state %s -> %s" % (self.clock, self.state, s), flush=True)
        if self.state == "play":
            self.game.end()
            self.snd.stop_music()
        self.state, self.state_t = s, 0.0
        self.hold = {}
        if s == "play":
            g = self.game
            g.stars = [0, 0]
            g.floaters = []
            g.t = 0.0
            g.start(self.players)
            self.snd.play("go")
            if g.play_music:
                self.snd.play_music(g.play_music, loop=True)
        elif s == "celebrate":
            self.snd.stop_music()
            self.snd.play("party")
            self.game.parts.rain(self.w, 90)
            self.cele_shown = [0.0, 0.0]
        elif s == "ready":
            self.cal = {}
            self.last_tick = -1
        elif s == "attract":
            self.players.reset()
        if s in ("attract", "celebrate") and self.game.music:
            self.snd.play_music(self.game.music)

    # --- main loop ---
    def run(self):
        a = self.a
        self.clock = 0.0
        ok = self.open_source()
        self.disp = display.make(a.display, self.w, self.h, a.display_arg, title=self.game.title)
        print("game=%s pose=%s cam=%s display=%s sound=%s size=%dx%d" % (self.game.title, self.kind, self.cam if not self.live else "live:" + str(self.cam),
                                                                       a.display, self.snd.describe(), self.w, self.h), flush=True)
        if not ok:
            self.state = "nocam"
        elif a.autostart is not None and a.autostart <= 0:
            self.state = "attract"
        if self.state == "attract" and self.game.music:
            self.snd.play_music(self.game.music)
        t0 = last = time.time()
        seq_seen, shown, tlog, rsum = -1, 0, t0, 0.0
        logf = open(a.log, "w") if a.log else None
        try:
            while True:
                now = time.time()
                dt = min(0.1, now - last)
                last = now
                self.clock = now - t0
                self.state_t += dt
                acts = self.btn.poll(self.disp.poll_key())
                if "quit" in acts:
                    break
                if "mute" in acts:
                    self.snd.mute = not self.snd.mute
                    if self.snd.mute:
                        self.snd.stop_music()
                if "debug" in acts:
                    self.debug = not self.debug
                if a.autostart is not None and self.state == "attract" and self.state_t >= a.autostart:
                    acts.append("go")
                if a.autoagain is not None and self.state == "celebrate" and self.state_t >= a.autoagain:
                    acts.append("go")
                lat = None
                if self.worker is not None:
                    if self.worker.error and self.live:
                        self.state = "nocam"
                    lat = self.worker.get()
                    if lat["seq"] != seq_seen:
                        seq_seen = lat["seq"]
                        self.players.update(lat["people_n"], now)
                    else:
                        for pl in self.players.present():
                            pl.new = False
                    for si, pl in enumerate(self.players.slots):     # a slot whose person left the picture
                        if pl is not None and now - pl.seen > self.players.keep:
                            self.players.slots[si] = None
                tr = time.perf_counter()
                frame = self.step(dt, acts, lat)
                if frame is None:
                    break
                rsum += time.perf_counter() - tr
                self.disp.show(frame)
                shown += 1
                self.shots(frame)
                for ev in self.game.events:
                    if ev == "music":
                        self.snd.play_music(self.game.music_now)
                    elif ev == "music_stop":
                        self.snd.stop_music()
                    else:
                        self.snd.play(ev)
                self.game.events = []
                if logf and now - tlog >= 1.0:
                    w = self.worker
                    logf.write("%.1f state=%s draw_fps=%.1f render_ms=%.1f pose_fps=%.1f model_ms=%.1f players=%d stars=%d,%d %s\n" % (
                        self.clock, self.state, shown / (now - tlog), 1000 * rsum / max(1, shown), w.fps if w else 0, w.infer_ms if w else 0,
                        len(self.players.present()), self.game.stars[0], self.game.stars[1], self.game.log_extra()))
                    logf.flush()
                    shown, tlog, rsum = 0, now, 0.0
                if a.seconds and self.clock >= a.seconds:
                    break
                sl = 1.0 / a.fps - (time.time() - now)
                if sl > 0:
                    time.sleep(sl)
        except KeyboardInterrupt:
            pass
        finally:
            self.game.end()
            if self.worker is not None:
                self.worker.close()
            self.snd.close()
            self.btn.close()
            self.disp.close()
            if logf:
                logf.close()
        print("stars", self.game.stars, flush=True)
        return self.exit_code

    def shots(self, frame):
        if not self.shots_dir:
            return
        import cv2
        os.makedirs(self.shots_dir, exist_ok=True)
        key = self.state
        times = self.a.shot_at
        for ts in times:
            tag = "%s-%04.1f" % (key, ts)
            if self.state_t >= ts and tag not in self.shot_next:
                self.shot_next[tag] = True
                name = "%s-%s.png" % (self.a.shot_prefix or self.game.title.lower().replace(" ", "-").replace("&", "and"), tag)
                cv2.imwrite(os.path.join(self.shots_dir, name), frame)

    # --- one frame ---
    def step(self, dt, acts, lat):
        g = self.game
        if self.state == "nocam":
            if "any" in acts or self.state_t > 60 or (self.a.seconds and self.state_t > self.a.seconds):
                self.exit_code = 3
                return None
            return self.draw_nocam()
        present = self.players.present()
        if self.state == "attract":
            if "back" in acts:
                return None
            if present:
                self.no_one_since = self.clock
            elif self.clock - self.no_one_since > self.a.idle_exit:
                print("nobody for %d s: back to the menu" % self.a.idle_exit, flush=True)
                return None
            if "go" in acts or self.hands_hold(present, dt):
                self.set_state("ready")
        elif self.state == "ready":
            if "back" in acts:
                self.set_state("attract")
            elif self.ready_step(dt, present):
                self.set_state("play")
        elif self.state == "play":
            if "back" in acts or self.state_t >= self.a.session:
                self.set_state("celebrate")
            else:
                g.t += dt
                g.update(dt, self.players, min(1.0, self.state_t / self.a.session))
        elif self.state == "celebrate":
            if "back" in acts:
                return None
            if "go" in acts or (self.state_t > 4 and self.hands_hold(present, dt)):
                self.set_state("ready")
            elif self.state_t > 45:
                self.set_state("attract")
        g.parts.update(dt)
        frame = g.background().copy()
        if self.state == "play":
            g.draw(frame, self.players)
            g.parts.draw(frame)
            g.draw_floaters(frame, dt)
            self.draw_hud(frame)
        elif self.state == "attract":
            self.draw_attract(frame)
        elif self.state == "ready":
            self.draw_ready(frame)
        else:
            self.draw_celebrate(frame, dt)
        self.draw_pip(frame, lat)
        if self.debug:
            self.draw_debug(frame, lat)
        return frame

    def hands_hold(self, present, dt):
        """True once any player has held both hands over their head for 1 s."""
        up = [pl for pl in present if hands_up(pl)]
        if not up:
            self.hold = {}
            return False
        h = self.hold.get("t", 0.0) + dt
        self.hold["t"] = h
        self.hold["who"] = up[0].slot
        return h >= 1.0

    def ready_step(self, dt, present):
        g = self.game
        if not g.calibrate:
            n = int(self.state_t)
            if n != getattr(self, "last_tick", -1) and n < 3:
                self.last_tick = n
                self.snd.play("tick")
            if self.state_t >= 3.0 and getattr(self, "last_tick", -1) < 3:
                self.last_tick = 3
                self.snd.play("tock")
            return self.state_t >= 3.6
        # calibration: everyone visible from head to hips, standing still, for 3 s; the clock waits for them
        need = [5, 6, 11, 12, 0]
        good = [pl for pl in present if all(pl.kp[i][2] >= CONF for i in need) and pl.motion < 1.2]
        if not good:
            self.cal_t = 0.0
            self.cal = {}
            return False
        self.cal_t = getattr(self, "cal_t", 0.0) + dt
        for pl in good:
            self.cal.setdefault(pl.slot, []).append(pl.kp.copy())
        n = int(self.cal_t)
        if n != getattr(self, "last_tick", -1) and n < 3:
            self.last_tick = n
            self.snd.play("tick")
        if self.cal_t >= 3.0:
            base = {s: np.mean(np.stack(v[len(v) // 3:]), axis=0) for s, v in self.cal.items() if len(v) >= 3}
            g.on_calibrated(base)
            self.cal_t = 0.0
            self.snd.play("tock")
            return True
        return False

    # --- screens ---
    def draw_title(self, frame, y, size=110):
        g = self.game
        bounce = 1 + 0.03 * math.sin(self.clock * 3)
        gfx.label(frame, g.title, self.w / 2, y * self.k, size * self.k, g.title_color, scale=bounce)

    def draw_attract(self, frame):
        g, k = self.game, self.k
        g.puppets(frame, self.players)
        self.draw_title(frame, 110)
        gfx.panel(frame, self.w / 2 - 470 * k, 190 * k, self.w / 2 + 470 * k, 330 * k, (255, 255, 255), 0.82, int(30 * k))
        gfx.label(frame, g.how[0], self.w / 2, 230 * k, 44 * k, (60, 40, 30), stroke_color=(255, 255, 255))
        if g.how[1]:
            gfx.label(frame, g.how[1], self.w / 2, 290 * k, 44 * k, (60, 40, 30), stroke_color=(255, 255, 255))
        present = self.players.present()
        if not present:
            pulse = 1 + 0.06 * math.sin(self.clock * 4)
            gfx.label(frame, "Step in front of the camera!", self.w / 2, 560 * k, 58 * k, (255, 255, 255), scale=pulse)
        else:
            frac = min(1.0, self.hold.get("t", 0.0))
            cx, cy = self.w / 2, 560 * k
            self.hands_icon(frame, cx - 330 * k, cy, 46 * k, frac)
            gfx.label(frame, "Hands up to start!", cx + 40 * k, cy, 62 * k, (255, 255, 255))
        gfx.label(frame, "or press  A", self.w / 2, 650 * k, 36 * k, (255, 255, 255))

    def hands_icon(self, frame, x, y, r, frac):
        import cv2
        cv2.circle(frame, (int(x), int(y)), int(r + 8 * self.k), (255, 255, 255), -1, cv2.LINE_AA)
        cv2.circle(frame, (int(x), int(y)), int(r), (60, 200, 255), -1, cv2.LINE_AA)
        if frac > 0:
            cv2.ellipse(frame, (int(x), int(y)), (int(r + 18 * self.k), int(r + 18 * self.k)), -90, 0, 360 * frac, (80, 220, 80), int(12 * self.k), cv2.LINE_AA)
        # a little figure with both arms up
        s = r / 46.0
        c = (255, 255, 255)
        cv2.circle(frame, (int(x), int(y - 16 * s)), int(9 * s), c, -1, cv2.LINE_AA)
        cv2.line(frame, (int(x), int(y - 6 * s)), (int(x), int(y + 18 * s)), c, int(7 * s), cv2.LINE_AA)
        for sx in (-1, 1):
            cv2.line(frame, (int(x), int(y)), (int(x + sx * 20 * s), int(y - 26 * s)), c, int(6 * s), cv2.LINE_AA)
            cv2.line(frame, (int(x), int(y + 18 * s)), (int(x + sx * 12 * s), int(y + 34 * s)), c, int(6 * s), cv2.LINE_AA)

    def draw_ready(self, frame):
        import cv2
        g, k = self.game, self.k
        g.puppets(frame, self.players)
        if g.calibrate:
            frac = min(1.0, getattr(self, "cal_t", 0.0) / 3.0)
            gfx.panel(frame, self.w / 2 - 380 * k, 40 * k, self.w / 2 + 380 * k, 180 * k, (255, 255, 255), 0.85, int(30 * k))
            gfx.label(frame, "Stand still!" if self.players.present() else "Step into the picture!", self.w / 2, 90 * k, 64 * k, (60, 40, 30), stroke_color=(255, 255, 255))
            gfx.label(frame, "Let me see how tall you are", self.w / 2, 150 * k, 34 * k, (60, 40, 30), stroke_color=(255, 255, 255))
            c = (int(self.w / 2), int(self.h - 110 * k))
            cv2.circle(frame, c, int(62 * k), (255, 255, 255), -1, cv2.LINE_AA)
            cv2.ellipse(frame, c, (int(62 * k), int(62 * k)), -90, 0, 360 * frac, (80, 210, 80), int(14 * k), cv2.LINE_AA)
            gfx.label(frame, str(max(1, 3 - int(getattr(self, "cal_t", 0.0)))), c[0], c[1], 70 * k, (80, 160, 60), stroke_color=(255, 255, 255))
        else:
            n = 3 - int(self.state_t)
            s = "Go!" if n <= 0 else str(n)
            f = self.state_t % 1.0
            sc = 1.6 - 0.6 * min(1.0, f / 0.25)
            gfx.label(frame, s, self.w / 2, self.h / 2, 220 * k, g.title_color, scale=sc)

    def draw_hud(self, frame):
        import cv2
        g, k = self.game, self.k
        frac = min(1.0, self.state_t / self.a.session)
        # time left: a bar that shrinks, green to orange; no numbers for kids who cannot read them yet
        x0, x1, y = self.w / 2 - 220 * k, self.w / 2 + 220 * k, 34 * k
        gfx.rounded_rect(frame, x0 - 6 * k, y - 18 * k, x1 + 6 * k, y + 18 * k, (255, 255, 255), int(18 * k))
        fill = x0 + (x1 - x0) * (1 - frac)
        col = (90, 210, 90) if frac < 0.8 else (40, 160, 255)
        if fill > x0 + 12 * k:
            gfx.rounded_rect(frame, x0, y - 12 * k, fill, y + 12 * k, col, int(12 * k))
        for slot in range(2):
            pl = self.players.slots[slot] if slot < len(self.players.slots) else None
            if pl is None and g.stars[slot] == 0:
                continue
            self.star_badge(frame, slot, g.stars[slot], 24 * k if slot == 0 else self.w - 24 * k, 18 * k, right=(slot == 1))

    def star_badge(self, frame, slot, n, x, y, right=False, big=1.0):
        import cv2
        k = self.k * big
        bw, bh = 230 * k, 84 * k
        x0 = x - bw if right else x
        gfx.rounded_rect(frame, x0, y, x0 + bw, y + bh, gfx.PLAYER_DARK[slot], int(40 * k))
        gfx.rounded_rect(frame, x0 + 5 * k, y + 5 * k, x0 + bw - 5 * k, y + bh - 5 * k, gfx.PLAYER[slot], int(36 * k))
        if not hasattr(self, "_star_sp") or self._star_sp[0] != round(k, 3):
            self._star_sp = (round(k, 3), gfx.star_sprite(32 * k))
        gfx.blit(frame, self._star_sp[1], x0 + 48 * k, y + bh / 2)
        gfx.label(frame, str(n), x0 + 150 * k, y + bh / 2, 58 * k, gfx.WHITE)

    def draw_celebrate(self, frame, dt):
        g, k = self.game, self.k
        g.parts.draw(frame)
        if self.state_t < 6 and int(self.state_t * 3) != int((self.state_t - dt) * 3):
            g.parts.rain(self.w, 12)
        self.draw_title(frame, 120, 104)
        gfx.label(frame, g.celebrate_text, self.w / 2, 230 * k, 64 * k, gfx.WHITE)
        slots = [s for s in range(2) if g.stars[s] > 0 or self.players.slots[s] is not None] or [0]
        for i, s in enumerate(slots):
            self.cele_shown[s] = min(g.stars[s], self.cele_shown[s] + dt * max(6, g.stars[s] / 2.0))
            n = int(self.cele_shown[s])
            cx = self.w / 2 if len(slots) == 1 else self.w * (0.3 if i == 0 else 0.7)
            gfx.panel(frame, cx - 200 * k, 300 * k, cx + 200 * k, 520 * k, gfx.PLAYER[s], 0.92, int(40 * k))
            gfx.label(frame, "Player %d" % (s + 1), cx, 340 * k, 40 * k, gfx.WHITE, stroke_color=gfx.PLAYER_DARK[s])
            if not hasattr(self, "_bigstar"):
                self._bigstar = gfx.star_sprite(62 * k)
            bounce = 1 + 0.08 * math.sin(self.clock * 5 + i)
            gfx.blit(frame, gfx.scaled(self._bigstar, bounce), cx - 85 * k, 435 * k)
            gfx.label(frame, str(n), cx + 70 * k, 435 * k, 110 * k, gfx.WHITE, stroke_color=gfx.PLAYER_DARK[s])
        if self.state_t > 2:
            gfx.label(frame, "Hands up or A: play again      B: done", self.w / 2, 620 * k, 40 * k, gfx.WHITE)

    def draw_nocam(self):
        return draw_nocam(self.w, self.h, self.clock)

    def draw_pip(self, frame, lat):
        """The camera picture, small and mirrored in the bottom-right corner, so a child sees they are in view."""
        import cv2
        if lat is None or lat.get("frame") is None or self.a.no_pip:
            return
        k = self.k
        pw, ph = int(224 * k), int(126 * k)
        cam = lat["frame"]
        if cam is not self.pip_src:
            self.pip = cv2.flip(cv2.resize(cam, (pw, ph), interpolation=cv2.INTER_AREA), 1)
            self.pip_src = cam
        x1, y1 = self.w - int(20 * k), self.h - int(20 * k)
        x0, y0 = x1 - pw, y1 - ph
        b = int(5 * k)
        gfx.rounded_rect(frame, x0 - b, y0 - b, x1 + b, y1 + b, (255, 255, 255), int(14 * k))
        frame[y0:y1, x0:x1] = self.pip

    def draw_debug(self, frame, lat):
        import cv2
        w = self.worker
        txt = "draw %s  pose %.1f/s  model %.0f ms  players %d" % (self.state, w.fps if w else 0, w.infer_ms if w else 0, len(self.players.present()))
        cv2.putText(frame, txt, (20, self.h - 20), cv2.FONT_HERSHEY_SIMPLEX, 0.7 * self.k, (255, 255, 255), 2, cv2.LINE_AA)
        for pl in self.players.present():
            pts, conf = to_px(pl.kp, self.w, self.h)
            for i in range(17):
                if conf[i] >= CONF:
                    cv2.circle(frame, (int(pts[i][0]), int(pts[i][1])), 5, (0, 0, 255), -1)


def draw_nocam(w, h, clock):
    """The "Plug in the camera" screen: a friendly camera with its cable, bobbing."""
    import cv2
    k = w / 1280.0
    frame = gfx.vgradient(w, h, (90, 50, 40), (150, 80, 60))
    c = (int(w / 2), int(260 * k))
    bob = int(8 * k * math.sin(clock * 3))
    x0, y0, x1, y1 = c[0] - 150 * k, c[1] - 90 * k + bob, c[0] + 150 * k, c[1] + 90 * k + bob
    gfx.rounded_rect(frame, x0, y0, x1, y1, (255, 255, 255), int(40 * k))
    cv2.circle(frame, (c[0], c[1] + bob), int(62 * k), (70, 50, 40), -1, cv2.LINE_AA)
    cv2.circle(frame, (c[0], c[1] + bob), int(40 * k), (200, 150, 90), -1, cv2.LINE_AA)
    cv2.circle(frame, (int(c[0] - 14 * k), int(c[1] - 14 * k + bob)), int(10 * k), (255, 255, 255), -1, cv2.LINE_AA)
    cv2.line(frame, (c[0], int(y1)), (c[0], int(y1 + 70 * k)), (255, 255, 255), int(14 * k), cv2.LINE_AA)
    gfx.rounded_rect(frame, c[0] - 26 * k, y1 + 70 * k, c[0] + 26 * k, y1 + 120 * k, (255, 255, 255), int(8 * k))
    gfx.label(frame, "Plug in the camera", w / 2, 540 * k, 80 * k, (60, 200, 255))
    gfx.label(frame, "Press any button", w / 2, 630 * k, 46 * k, gfx.WHITE)
    return frame


def nocam_screen(disp, w, h, seconds=60.0, shot=None):
    """Show the camera screen until any button (pad or keyboard) or `seconds`. For games that do not use Runner."""
    btn = inputs.Buttons()
    t0 = time.time()
    try:
        while time.time() - t0 < seconds:
            f = draw_nocam(w, h, time.time() - t0)
            disp.show(f)
            if shot and time.time() - t0 > 1.0:
                import cv2
                cv2.imwrite(shot, f)
                shot = None
            if "any" in btn.poll(disp.poll_key()):
                break
            time.sleep(1 / 15.0)
    finally:
        btn.close()
    return 3


def parser(doc):
    ap = argparse.ArgumentParser(description=doc, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pose", default="auto", choices=["auto", "cpu", "tidl", "demo"], help="auto: tidl on the board, cpu elsewhere")
    ap.add_argument("--cam", default="auto", help="auto (find the USB camera), a camera index, a /dev/video node, a video file, or none")
    ap.add_argument("--model", default=None, help="folder with model/*.onnx and artifacts/ (default: search)")
    ap.add_argument("--display", default="window", choices=["window", "mjpeg", "fb", "gst", "file", "none"])
    ap.add_argument("--display-arg", default=None, help="mjpeg port, fb device or output file")
    ap.add_argument("--size", default=None, help="drawing size; default 1280x720, 960x540 for gst (the display scales it up) and mjpeg")
    ap.add_argument("--fps", type=int, default=30, help="drawing cap")
    ap.add_argument("--players", type=int, default=2)
    ap.add_argument("--session", type=float, default=150.0, help="seconds of play before the celebration")
    ap.add_argument("--idle-exit", type=float, default=300.0, help="leave the start screen after this long with nobody in view")
    ap.add_argument("--mute", action="store_true")
    ap.add_argument("--debug", action="store_true")
    ap.add_argument("--no-pip", action="store_true", help="hide the small camera picture")
    ap.add_argument("--seconds", type=float, default=0, help="stop after this long (tests, timing runs)")
    ap.add_argument("--seed", type=int, default=None)
    ap.add_argument("--log", default=None, help="one line a second: state, draw fps, render ms, pose rate, model ms, stars")
    ap.add_argument("--autostart", type=float, default=None, help="tests: press A after this long on the start screen")
    ap.add_argument("--autoagain", type=float, default=None, help="tests: press A after this long on the celebration")
    ap.add_argument("--shots", default=None, help="tests: folder for screenshots (clips and scripted input only, never a live camera)")
    ap.add_argument("--shot-at", default="1.5", help="seconds into each state to save a screenshot, comma separated")
    ap.add_argument("--shot-prefix", default=None)
    return ap


def _term(signum, frame):
    raise SystemExit(0)     # the menu (homekey, timeout) stops a game with SIGTERM: run the cleanup so the music stops too


def run(game_cls, argv=None, doc=None):
    import signal
    signal.signal(signal.SIGTERM, _term)
    a = parser(doc or game_cls.__doc__).parse_args(argv)
    a.shot_at = [float(v) for v in str(a.shot_at).split(",") if v]
    if a.pose == "auto":
        a.pose = "tidl" if os.path.isdir("/opt/model_zoo/" + pose.MODEL_NAME) else "cpu"
    cam = a.cam
    if a.pose == "demo":
        cam = None
    elif cam == "auto":
        cam = pose.find_camera() if sys.platform.startswith("linux") else "0"
    elif cam == "none":
        cam = None
    return Runner(game_cls, a, cam).run()
