"""Who is playing: up to two people, kept in the same slot from frame to frame, with smoothed keypoints and the body
measures the games use (torso length, motion speed, joint angles).

Coordinates are the mirrored 0..1 screen coordinates from pose.normalize. Because the screen is 16:9, x distances are
multiplied by ASPECT before any length or angle, so a body measures the same in both directions.
Slot 0 is player 1 (orange), slot 1 player 2 (teal). With two people, the one on the left of the screen starts as player 1.
"""
import math

import numpy as np

ASPECT = 16 / 9.0
NOSE, L_EYE, R_EYE = 0, 1, 2
L_SH, R_SH, L_EL, R_EL, L_WR, R_WR, L_HIP, R_HIP, L_KN, R_KN, L_AN, R_AN = 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
MOTION_JOINTS = [0, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]
CONF = 0.3


def iso(p):
    """(x, y) in screen units to isotropic units (x scaled by the aspect ratio)."""
    return np.array([p[0] * ASPECT, p[1]], np.float32)


def torso_len(kp):
    """Mid-shoulder to mid-hip, isotropic units; falls back to shoulder width x 1.4 when the hips are hidden."""
    c = kp[:, 2]
    if c[L_SH] >= CONF and c[R_SH] >= CONF:
        sh = (iso(kp[L_SH]) + iso(kp[R_SH])) / 2
        if c[L_HIP] >= CONF and c[R_HIP] >= CONF:
            hip = (iso(kp[L_HIP]) + iso(kp[R_HIP])) / 2
            return float(np.linalg.norm(sh - hip))
        return float(np.linalg.norm(iso(kp[L_SH]) - iso(kp[R_SH]))) * 1.4
    return 0.0


def seg_angle(kp, a, b, side):
    """Direction of the segment a->b as degrees: 0 points outward (away from the body's middle), 90 straight up,
    -90 straight down. side -1 for the body part on the screen's left (the player's left in the mirror), +1 right."""
    if kp[a][2] < CONF or kp[b][2] < CONF:
        return None
    dx = (kp[b][0] - kp[a][0]) * ASPECT * side
    dy = -(kp[b][1] - kp[a][1])
    return math.degrees(math.atan2(dy, dx))


def mid(kp, a, b):
    if kp[a][2] < CONF or kp[b][2] < CONF:
        return None
    return (kp[a][:2] + kp[b][:2]) / 2


class Player:
    def __init__(self, slot, kp, t):
        self.slot = slot
        self.kp = kp.copy()
        self.prev = kp.copy()
        self.raw = kp.copy()
        self.seen = t
        self.first_seen = t
        self.motion = 0.0          # smoothed body motion, torso lengths per second
        self.motion_raw = 0.0
        self.torso = torso_len(kp) or 0.25
        self.new = True            # set on every new pose frame for this player; the game clears it
        self.hist = [kp.copy()]    # the last few raw poses (for median_pose)

    def center(self):
        return box_center(self.kp)

    def visible(self, i):
        return self.kp[i][2] >= CONF


def box_center(kp):
    ok = kp[:, 2] >= CONF
    if not ok.any():
        return np.array([0.5, 0.5], np.float32)
    return kp[ok, :2].mean(axis=0)


def motion_between(a, b, dt, torso):
    """Mean keypoint displacement between two raw frames, in torso lengths per second. The largest single joint is
    dropped so one bad keypoint (a wrist swapped with the other wrist for a frame) cannot fake movement."""
    if dt <= 0 or torso <= 0:
        return 0.0
    ok = (a[MOTION_JOINTS, 2] >= 0.4) & (b[MOTION_JOINTS, 2] >= 0.4)
    if ok.sum() < 4:
        return 0.0
    d = (b[MOTION_JOINTS, :2] - a[MOTION_JOINTS, :2])[ok]
    d[:, 0] *= ASPECT
    dist = np.sort(np.sqrt((d ** 2).sum(axis=1)))[:-1]
    return float(dist.mean() / torso / dt)


def pose_dev(ref, cur, torso):
    """How far a body has moved from a reference pose: mean keypoint distance in torso lengths, largest joint dropped.
    ref and cur should each be a median over 3 pose frames, which cancels most of the model's frame-to-frame jitter."""
    if torso <= 0:
        return 0.0
    ok = (ref[MOTION_JOINTS, 2] >= 0.4) & (cur[MOTION_JOINTS, 2] >= 0.4)
    if ok.sum() < 4:
        return 0.0
    d = (cur[MOTION_JOINTS, :2] - ref[MOTION_JOINTS, :2])[ok]
    d[:, 0] *= ASPECT
    dist = np.sort(np.sqrt((d ** 2).sum(axis=1)))[:-1]
    return float(dist.mean() / torso)


def median_pose(kps):
    """Per-joint median of a few raw poses; confidence is the minimum, so a joint lost in any frame stays lost."""
    a = np.stack(kps)
    out = np.median(a, axis=0)
    out[:, 2] = a[:, :, 2].min(axis=0)
    return out


class Players:
    """Keeps up to `max_players` people in fixed slots. update() with each new pose result."""

    def __init__(self, max_players=2, min_height=0.18, keep=0.8, smooth=0.55):
        self.max = max_players
        self.min_height = min_height     # a person must be at least this tall on screen (drops far-away people and posters)
        self.keep = keep                 # seconds a slot survives without a detection
        self.smooth = smooth
        self.slots = [None] * max_players
        self.last_t = None

    def present(self):
        return [p for p in self.slots if p is not None]

    def update(self, people_n, t):
        cands = []
        for p in people_n:
            kp = np.asarray(p["kp"], np.float32)
            ok = kp[:, 2] >= CONF
            if ok.sum() < 5:
                continue
            ys = kp[ok, 1]
            if ys.max() - ys.min() < self.min_height:
                continue
            cands.append(kp)
        # the biggest people first (closest to the camera), at most max
        cands.sort(key=lambda kp: -float(np.ptp(kp[kp[:, 2] >= CONF, 1])))
        cands = cands[:self.max]
        centers = [box_center(kp) for kp in cands]
        used = set()
        # keep each existing player with the nearest candidate
        pairs = []
        for si, pl in enumerate(self.slots):
            if pl is None:
                continue
            c0 = pl.center()
            for ci in range(len(cands)):
                d = centers[ci] - c0
                pairs.append((math.hypot(float(d[0]) * ASPECT, float(d[1])), si, ci))
        pairs.sort()
        taken_s = set()
        for d, si, ci in pairs:
            if si in taken_s or ci in used or d > 0.6:
                continue
            taken_s.add(si)
            used.add(ci)
            self._assign(si, cands[ci], t)
        # new people take free slots, left to right
        rest = sorted([ci for ci in range(len(cands)) if ci not in used], key=lambda ci: centers[ci][0])
        for ci in rest:
            free = [si for si in range(self.max) if self.slots[si] is None]
            if not free:
                break
            si = free[0]
            self.slots[si] = Player(si, cands[ci], t)
        for si, pl in enumerate(self.slots):
            if pl is not None and t - pl.seen > self.keep:
                self.slots[si] = None
        self.last_t = t

    def _assign(self, si, kp, t):
        pl = self.slots[si]
        dt = t - pl.seen
        m = motion_between(pl.raw, kp, dt, pl.torso)
        pl.motion_raw = m
        pl.motion = 0.5 * pl.motion + 0.5 * m
        pl.prev = pl.kp.copy()
        a = self.smooth
        ok = (kp[:, 2] >= CONF) & (pl.kp[:, 2] >= CONF)
        nk = kp.copy()
        nk[ok, :2] = pl.kp[ok, :2] + a * (kp[ok, :2] - pl.kp[ok, :2])
        pl.kp = nk
        pl.raw = kp.copy()
        pl.hist = (pl.hist + [kp.copy()])[-5:]
        tl = torso_len(kp)
        if tl > 0:
            pl.torso = 0.85 * pl.torso + 0.15 * tl
        pl.seen = t
        pl.new = True

    def reset(self):
        self.slots = [None] * self.max


def to_px(kp, w, h):
    return np.stack([kp[:, 0] * w, kp[:, 1] * h], axis=1), kp[:, 2]


# ---- a model body for scripts, tests and the pose silhouettes -----------------------------------------------------------------
def body_from_angles(cx, top_y, height, arms, legs=((-90, -90), (-90, -90)), conf=0.95):
    """17 keypoints (mirrored 0..1 screen units) for a standing figure. height: head top to feet, screen units.
    arms: ((L upper, L fore), (R upper, R fore)) angles in the seg_angle convention; legs: ((L thigh, L shin), (R ...)).
    The proportions are a child's (big head), roughly; used for the target silhouettes and for scripted test bodies."""
    H = height
    u = H / 7.0
    kp = np.zeros((17, 3), np.float32)
    kp[:, 2] = conf
    nose = np.array([cx, top_y + 0.75 * u])
    neck = np.array([cx, top_y + 1.55 * u])
    half_sh = 0.85 * u
    half_hip = 0.5 * u
    hip_y = neck[1] + 2.45 * u
    pts = {NOSE: nose,
           L_SH: np.array([cx - half_sh / ASPECT, neck[1] + 0.15 * u]), R_SH: np.array([cx + half_sh / ASPECT, neck[1] + 0.15 * u]),
           L_HIP: np.array([cx - half_hip / ASPECT, hip_y]), R_HIP: np.array([cx + half_hip / ASPECT, hip_y])}
    pts[L_EYE] = nose + [-0.18 * u / ASPECT, -0.2 * u]
    pts[R_EYE] = nose + [0.18 * u / ASPECT, -0.2 * u]
    pts[3] = nose + [-0.4 * u / ASPECT, -0.05 * u]
    pts[4] = nose + [0.4 * u / ASPECT, -0.05 * u]

    def step(p, ang, length, side):
        a = math.radians(ang)
        return p + np.array([math.cos(a) * length * side / ASPECT, -math.sin(a) * length])
    for side, (sh, el, wr), (ua, fa) in ((-1, (L_SH, L_EL, L_WR), arms[0]), (1, (R_SH, R_EL, R_WR), arms[1])):
        pts[el] = step(pts[sh], ua, 1.3 * u, side)
        pts[wr] = step(pts[el], fa, 1.15 * u, side)
    for side, (hp, kn, an), (th, sn) in ((-1, (L_HIP, L_KN, L_AN), legs[0]), (1, (R_HIP, R_KN, R_AN), legs[1])):
        pts[kn] = step(pts[hp], th, 1.55 * u, side)
        pts[an] = step(pts[kn], sn, 1.5 * u, side)
    for i, p in pts.items():
        kp[i, :2] = p
    return kp
