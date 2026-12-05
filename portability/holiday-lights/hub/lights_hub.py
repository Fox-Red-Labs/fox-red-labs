#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
"""Holiday light box hub: serial gateway on one side, Home Assistant (MQTT discovery) on the other.

Draft. Written against link/PROTOCOL.md and tested only against simulated packets and a fake broker. It has never
touched a radio, a real gateway or a real Home Assistant.

  python3 lights_hub.py --simulate                       whole path with a fake node, no radio, no broker; prints what happens
  python3 lights_hub.py --simulate --mqtt HOST[:PORT]    the same, but published to a broker (a second, simulated device)
  python3 lights_hub.py --port /dev/ttyACM0 --key-file KEYFILE --mqtt HOST[:PORT]      the real thing (needs pyserial)
  python3 lights_hub.py --replay FILE --key-file KEYFILE  feed receiver lines from a file

Receiver (gateway) lines read:
  pkt N len=L rssi=R status=0xSS data=<hex>      status must be 0 (a good CRC); only packets starting 'H' are used
Lines written to the gateway:
  cmd <hex of the whole command packet>          the gateway transmits it at once (gateway/README in this folder)
Lines starting 'tx ' from the gateway are logged.

Standard library only. The MQTT client is mqtt_min.py beside this file.
"""
import argparse, collections, json, os, random, re, struct, sys, threading, time

MODES = ["warm", "candy", "twinkle", "snow", "chase", "rainbow", "breathe", "candle", "countdown", "party", "colors", "greenwhite", "bluewhite", "unicorn", "flash", "stripes", "fade", "police",
         "comet", "redgreen", "glow", "starlight", "embers", "shimmer", "northstar"]
KEY_LEN, TAG_LEN = 16, 4
TEXT_MAX = 40
NODE_TIMEOUT_S = 35.0            # the node sends a status every 10 s; three missed means offline
CMD_WAIT_S = 2.5                 # a command not confirmed by a status in this long is sent again
CMD_TRIES = 3
DEFAULT_SONGS = 8
RESULT_NAMES = {0: "none yet", 1: "ok", 2: "text refused", 3: "bad tag", 4: "old counter"}
EVENT_NAMES = {1: "near", 2: "left", 3: "button", 4: "song_end"}
ALL_MODES = MODES[:]             # every mode this hub knows; --modes N offers only the first N (the box's firmware may have fewer)
# A newer command of the same kind replaces one still waiting, so a slider or color wheel sends only its last value.
COALESCE = {"on": "power", "off": "power", "bright": "bright", "color": "color", "mode": "mode", "speed": "speed", "pal": "pal"}
# Named colors for the Color 1 to 3 pickers, and the patterns they feed (firmware with the `pal` command and the flash mode).
COLOR_NAMES = {"Red": "ff0000", "Green": "00ff00", "Blue": "0030ff", "White": "ffffff", "Warm white": "ffb060", "Pink": "ff2878",
               "Purple": "8c00ff", "Orange": "ff6000", "Yellow": "ffc000", "Teal": "00c0a0", "Ice blue": "80c0ff"}
PATTERNS = {"Steady": None, "Flash": "flash", "Stripes": "stripes", "Fade": "fade", "Glow": "glow", "Shooting star": "comet"}
# Presets shipped with the hub. Saved ones are kept in <data>/presets.json; a preset whose mode the box lacks is not offered.
DEFAULT_PRESETS = {
    "Color drift": ["on", "color off", "mode colors"],
    "Warm white": ["on", "color off", "mode warm"],
    "Candy cane": ["on", "color off", "mode candy"],
    "Rainbow": ["on", "color off", "mode rainbow"],
    "Purple": ["on", "mode warm", "color 8000ff"],
    "Pink": ["on", "mode warm", "color ff2878"],
    "Pink, purple and blue flash": ["on", "color off", "mode unicorn", "speed 150"],
    "Green and white flash": ["on", "color off", "mode greenwhite"],
    "Blue and white flash": ["on", "color off", "mode bluewhite"],
    "Police lights": ["on", "color off", "mode police"],
    "Green and white stripes": ["on", "color off", "pal 00a03c ffffff", "mode stripes"],
    "Blue and silver stripes": ["on", "color off", "pal 0076b6 c0c0c0", "mode stripes"],
    "Red and white stripes": ["on", "color off", "pal ff0000 ffffff", "mode stripes"],
    "Red, green and white fade": ["on", "color off", "pal ff0000 00ff00 ffffff", "mode fade"],
    "Shooting star": ["on", "color off", "mode comet"],
    "North Star": ["on", "color off", "mode northstar"],
    "Red and green": ["on", "color off", "mode redgreen"],
    "Starlight": ["on", "color off", "mode starlight"],
    "Embers": ["on", "color off", "mode embers"],
    "Shimmer": ["on", "color off", "mode shimmer"],
    "Warm glow": ["on", "color off", "pal ffb060", "mode glow"],
}
# Score watcher (--scores FILE): ESPN's public team pages, no account. A score by a watched team during a live game
# flashes its colors for CELEBRATE_S seconds, then the look from before comes back.
ESPN = "https://site.api.espn.com/apis/site/v2/sports/"
CELEBRATE_S = 25.0               # a score with no game look running (older setups)
BURST_S = 10.0                   # a score during a game: fast flash for this long
GAME_HOLD_S = 150.0              # the game look stays this long past the last "live" reading (polls every 20 s)
GREET_S = 60.0                   # walk-up look
PRESET_NAME = re.compile(r"[\w ,.'&()+-]{1,30}")

# --------------------------------------------------------------------------- link layer (mirrors link/hl_link.c)


def _rotl(x, b):
    return ((x << b) | (x >> (64 - b))) & 0xFFFFFFFFFFFFFFFF


def siphash24(key, data):
    """SipHash-2-4, 128-bit key, 64-bit result (the same as hl_siphash24 in link/hl_link.c)."""
    M = 0xFFFFFFFFFFFFFFFF
    k0, k1 = struct.unpack("<QQ", key)
    v = [k0 ^ 0x736f6d6570736575, k1 ^ 0x646f72616e646f6d, k0 ^ 0x6c7967656e657261, k1 ^ 0x7465646279746573]

    def rounds(n):
        for _ in range(n):
            v[0] = (v[0] + v[1]) & M; v[1] = _rotl(v[1], 13) ^ v[0]; v[0] = _rotl(v[0], 32)
            v[2] = (v[2] + v[3]) & M; v[3] = _rotl(v[3], 16) ^ v[2]
            v[0] = (v[0] + v[3]) & M; v[3] = _rotl(v[3], 21) ^ v[0]
            v[2] = (v[2] + v[1]) & M; v[1] = _rotl(v[1], 17) ^ v[2]; v[2] = _rotl(v[2], 32)
    full = len(data) & ~7
    for i in range(0, full, 8):
        m, = struct.unpack_from("<Q", data, i); v[3] ^= m; rounds(2); v[0] ^= m
    last = (len(data) << 56) | int.from_bytes(data[full:], "little")
    v[3] ^= last; rounds(2); v[0] ^= last
    v[2] ^= 0xFF; rounds(4)
    return v[0] ^ v[1] ^ v[2] ^ v[3]


def tag(key, packet_without_tag):
    """First 4 bytes (little endian) of the SipHash over bytes 0 .. 9+n of a command packet."""
    return struct.pack("<Q", siphash24(key, bytes(packet_without_tag)))[:TAG_LEN]


def text_ok(text):
    b = text if isinstance(text, bytes) else text.encode("ascii", "replace")
    return 1 <= len(b) <= TEXT_MAX and all(0x20 <= c <= 0x7E for c in b)


def pack_command(nonce, ctr, text, key):
    """Type 2 packet: 'H' 2 nonce ctr text tag. Raises ValueError when the text does not fit the protocol."""
    t = text.encode("ascii") if isinstance(text, str) else bytes(text)
    if not text_ok(t):
        raise ValueError("command text must be 1 to 40 printable ASCII bytes")
    body = b"H\x02" + struct.pack("<II", nonce, ctr) + t
    return body + tag(key, body)


def pack_status(seq, nonce, last_ctr, flags, mode, bright, r, g, b, song, lux, last_result, uptime_min):
    return struct.pack("<BBHIIBBBBBBBHBH", 0x48, 1, seq, nonce, last_ctr, flags, mode, bright, r, g, b, song, lux, last_result, uptime_min)


def pack_event(seq, nonce, event, arg, lux):
    return struct.pack("<BBHIBBH", 0x48, 3, seq, nonce, event, arg, lux)


STATUS_FIELDS = ("seq", "nonce", "last_ctr", "flags", "mode", "bright", "r", "g", "b", "song", "lux", "last_result", "uptime_min")


def parse_packet(data):
    """('status', dict) | ('event', dict) | ('command', dict) | None. Wrong length or not 'H' gives None."""
    data = bytes(data)
    if len(data) < 2 or data[0] != 0x48:
        return None
    if data[1] == 1 and len(data) == 24:
        return "status", dict(zip(STATUS_FIELDS, struct.unpack("<xxHIIBBBBBBBHBH", data)))
    if data[1] == 3 and len(data) == 12:
        return "event", dict(zip(("seq", "nonce", "event", "arg", "lux"), struct.unpack("<xxHIBBH", data)))
    if data[1] == 2 and 15 <= len(data) <= 54:
        nonce, ctr = struct.unpack_from("<II", data, 2)
        return "command", dict(nonce=nonce, ctr=ctr, text=data[10:-4], tag=data[-4:])
    return None


# accept results, same numbering as hl_link_acc_t
ACC_OK, ACC_BAD_FORMAT, ACC_BAD_TAG, ACC_WRONG_NONCE, ACC_OLD_CTR, ACC_BAD_TEXT = range(6)


class NodeLink:
    """Python model of the node's check (hl_link_state_t + hl_link_accept). Used by the simulated node and by the tests."""
    def __init__(self, nonce):
        self.nonce, self.last_ctr, self.last_result = nonce, 0, 0

    def accept(self, data, key):
        p = parse_packet(data)
        if not p or p[0] != "command":
            return ACC_BAD_FORMAT, None
        c = p[1]
        if c["tag"] != tag(key, data[:-4]):
            self.last_result = 3; return ACC_BAD_TAG, None
        if c["nonce"] != self.nonce:
            return ACC_WRONG_NONCE, None
        if c["ctr"] <= self.last_ctr:
            self.last_result = 4; return ACC_OLD_CTR, None
        self.last_ctr = c["ctr"]
        if not text_ok(c["text"]):
            self.last_result = 2; return ACC_BAD_TEXT, None
        self.last_result = 1
        return ACC_OK, c["text"].decode("ascii")


def load_key(path):
    """16-byte link key from a file of 16 raw bytes or 32 hex characters (the two forms the board's build.sh takes).
    The key never appears in a log or a message."""
    try:
        raw = open(os.path.expanduser(path), "rb").read()
    except OSError as e:
        raise ValueError("key file %s: %s" % (path, e.strerror))
    if len(raw) == 16:
        return raw
    text = raw.strip().decode("ascii", "replace")
    if not re.fullmatch(r"[0-9a-fA-F]{32}", text):
        raise ValueError("key file %s must hold 16 raw bytes or 32 hex characters" % path)
    return bytes.fromhex(text)


TEST_KEY = bytes(range(16))      # the tests' key (PROTOCOL.md); --simulate uses it. Never a real one.

# --------------------------------------------------------------------------- Home Assistant words to command text

_TEXT_OK = [re.compile(p) for p in (
    r"on", r"off", r"next", r"prev", r"stop", r"mode (\d{1,2}|[a-z]{3,10})", r"bright (\d{1,3})", r"color ([0-9a-fA-F]{6}|off)",
    r"song \d{1,3}", r"show \d{1,3}", r"greet (on|off)", r"speed \d{2,3}", r"pal( [0-9a-fA-F]{6}){1,4}")]


def allowed_text(text):
    """Only these lines go to the radio from a raw command topic (anything on the broker could publish there)."""
    t = text
    if not text_ok(t):
        return False
    m = None
    for rx in _TEXT_OK:
        if rx.fullmatch(t):
            m = t; break
    if not m:
        return False
    if t.startswith("mode ") and t[5:].isdigit():
        return int(t[5:]) < len(MODES)
    if t.startswith("mode ") and not t[5:].isdigit():
        return t[5:] in MODES
    if t.startswith("bright "):
        return int(t[7:]) <= 100
    if t.startswith("speed "):
        return 10 <= int(t[6:]) <= 400
    if t.startswith("pal "):
        return "flash" in MODES                   # firmware without the palette would refuse it
    return True


def light_command_to_texts(payload):
    """Home Assistant's JSON light command to command lines, in the order they must run.
    {"state":"OFF"} -> off.   ON -> on, then brightness, effect (clears a fixed color first), color."""
    try:
        d = json.loads(payload) if not isinstance(payload, dict) else payload
    except (ValueError, TypeError):
        return []
    if not isinstance(d, dict):
        return []
    st = str(d.get("state", "")).upper()
    if st == "OFF":
        return ["off"]
    out = []
    if st == "ON":
        out.append("on")
    if "brightness" in d:
        try:
            out.append("bright %d" % max(0, min(100, int(round(float(d["brightness"]) * 100 / 255)))))
        except (ValueError, TypeError):
            pass
    eff = d.get("effect")
    if eff in MODES:
        out += ["color off", "mode %s" % eff]
    col = d.get("color")
    if isinstance(col, dict) and all(k in col for k in "rgb"):
        try:
            c = "color %02x%02x%02x" % tuple(max(0, min(255, int(col[k]))) for k in "rgb")
            # Only warm, twinkle, breathe and candle draw the fixed color; in any other mode it is accepted and not seen.
            # A color picked with no effect is a steady color: warm mode plus the color.
            if eff not in MODES:
                out.append("mode warm")
            out.append(c)
        except (ValueError, TypeError):
            pass
    return out


# --------------------------------------------------------------------------- the hub

PKT = re.compile(r"^pkt\s+\d+\s+len=(\d+)\s+rssi=(-?\d+)\s+status=0x([0-9a-fA-F]+)\s+data=([0-9a-fA-F]*)")


class Job:
    def __init__(self, text, now):
        self.text, self.created, self.sent_at, self.tries, self.ctr, self.nonce, self.state, self.note = text, now, None, 0, 0, None, "waiting", ""


class Hub:
    """Receiver lines in, commands out. No threads, no sockets: the caller gives it the time. self.out(line) writes to the gateway."""
    def __init__(self, key, out=None, log=None, songs=DEFAULT_SONGS):
        self.key, self.out = key, out or (lambda line: None)
        self.log = log or (lambda m: print(time.strftime("%H:%M:%S"), m, flush=True))
        self.songs = songs
        self.node = None                      # latest status dict
        self.nonce = None; self.ctr = 0       # counter last used for self.nonce
        self.last_seen = None; self.rssi = None
        self.near = False; self.lux = None
        self.sel_song = 1
        self.greet = None                     # PROTOCOL.md has no readback of this; it is what the hub last sent
        self.jobs = collections.deque()
        self.seen = collections.deque(maxlen=64)
        self.last_event = None                # (name, arg, time)
        self.on_event = None                  # callback(name, arg, lux)
        self.on_change = None                 # callback()
        self.stats = collections.Counter()
        self.done = []                        # finished jobs, newest last (tests read it)
        self.want = {}                        # power, bright, mode, color, speed: the look last asked for, put back after a box restart
        self.presets = {k: list(v) for k, v in DEFAULT_PRESETS.items()}
        self.preset = None                    # the preset last applied
        self.preset_name = ""                 # the name typed for "Save preset"
        self.data_dir = None                  # want.json and presets.json live here (load_data)
        self.pattern = "Flash"; self.colors = ["Green", "White", "None"]   # the Pattern and Color 1 to 3 pickers
        self.overlay = None                   # a look on top of the wanted one: {"kind": game|greet|score, "until", "saved", "texts"}
        self.burst_until = None               # a score burst inside a game look
        self.greet_look = "Candy cane"        # --greet: the look for a walk-up ("" = none)
        self.last_score = None                # (team, score, time) of the last celebrated score

    # ---- the cache: wanted look and presets, kept on disk
    def load_data(self, path):
        self.data_dir = path
        os.makedirs(path, exist_ok=True)
        for name, attr in (("want.json", "want"), ("presets.json", "presets")):
            try:
                with open(os.path.join(path, name)) as fh:
                    v = json.load(fh)
                if isinstance(v, dict):
                    setattr(self, attr, v)
            except (OSError, ValueError):
                pass

    def _write(self, name, obj):
        if not self.data_dir:
            return
        p = os.path.join(self.data_dir, name)
        with open(p + ".tmp", "w") as fh:
            json.dump(obj, fh, indent=1, sort_keys=True)
        os.replace(p + ".tmp", p)

    def _note_want(self, text):
        w = text.split(); k = w[0]
        if k in ("on", "off"):
            self.want["power"] = k
        elif k in ("bright", "speed"):
            self.want[k] = int(w[1])
        elif k == "color":
            self.want["color"] = None if w[1] == "off" else w[1].lower()
        elif k == "pal":
            self.want["pal"] = [x.lower() for x in w[1:]]
        elif k == "mode":
            self.want["mode"] = MODES[int(w[1])] if w[1].isdigit() else w[1]
        elif k in ("next", "prev"):
            self.want.pop("mode", None)
        else:
            return
        self._write("want.json", self.want)

    def look_texts(self, want=None):
        """The command lines that make the look in `want` (default: the wanted look)."""
        w = self.want if want is None else want
        if w.get("power") == "off":
            return ["off"]
        out = ["on"]
        if "bright" in w:
            out.append("bright %d" % w["bright"])
        if w.get("pal") and "flash" in MODES:
            out.append("pal " + " ".join(w["pal"]))
        if w.get("mode") in MODES:
            out += ["color off", "mode %s" % w["mode"]]
        if w.get("color"):
            out.append("color %s" % w["color"])
        if "speed" in w:
            out.append("speed %d" % w["speed"])
        return out

    def restore(self, now, why):
        texts = self.look_texts()
        self.log("%s: putting back %s" % (why, ", ".join(texts)))
        self.stats["restores"] += 1
        for t in texts:
            self.send(t, now)

    def _sync_from(self, d):
        """With nothing waiting, the box's own status is the truth (a button press on the box changes it)."""
        w = dict(self.want)
        w["power"] = "on" if d["flags"] & 1 else "off"
        w["bright"] = d["bright"]
        if d["mode"] < len(ALL_MODES):
            w["mode"] = ALL_MODES[d["mode"]]
        w["color"] = ("%02x%02x%02x" % (d["r"], d["g"], d["b"])) if d["flags"] & 8 else None
        if w != self.want:
            self.want = w; self._write("want.json", self.want)

    def pickers_on(self):
        return "flash" in MODES

    def apply_pickers(self, now):
        """Pattern plus Color 1 to 3 into command lines: Steady is warm mode with Color 1, the rest a palette and a mode."""
        cols = [COLOR_NAMES[c] for c in self.colors if c in COLOR_NAMES]
        if not cols or not self.pickers_on():
            return "pick at least Color 1" if not cols else "the box's firmware has no patterns yet"
        mode = PATTERNS.get(self.pattern)
        texts = ["on", "mode warm", "color " + cols[0]] if mode is None else ["on", "color off", "pal " + " ".join(cols), "mode " + mode]
        self.preset = None
        for t in texts:
            self.send(t, now)
        return None

    # ---- overlays: a look on top of the wanted one that hands it back (game > score > greet)
    def compat(self, texts):
        """A preset's lines for this box's firmware: a palette look becomes a steady first color on firmware without
        palettes; a mode the box lacks hides the preset (None)."""
        pal = next((t for t in texts if t.startswith("pal ")), None)
        if pal and not allowed_text(pal):
            return ["on", "mode warm", "color " + pal.split()[1]]
        for t in texts:
            if t.startswith("mode ") and not allowed_text(t):
                return None
        return list(texts)

    def start_overlay(self, kind, texts, until, now):
        rank = {"greet": 1, "score": 2, "game": 3}
        if self.want.get("power") == "off":
            return False                      # lights off: nothing turns them on
        if self.overlay and rank[self.overlay["kind"]] > rank[kind]:
            return False
        texts = self.compat(texts)
        if texts is None:
            return False
        same = self.overlay and self.overlay["kind"] == kind and self.overlay["texts"] == texts
        saved = self.overlay["saved"] if self.overlay else dict(self.want)
        self.overlay = {"kind": kind, "until": until, "saved": saved, "texts": texts}   # set first: the box's answers are not the wanted look
        if not same:
            self.log("%s: %s" % (kind, ", ".join(texts)))
            for t in texts:
                self.send(t, now, remember=False)
        return True

    def end_overlay(self, now):
        if not self.overlay:
            return
        saved = self.overlay["saved"]; self.overlay = None; self.burst_until = None
        self.want = saved
        for t in self.look_texts(saved) + ([] if "speed" in saved else ["speed 100"]):
            self.send(t, now, remember=False)

    def game(self, team, look, now):
        """A watched team is playing now: its look, held GAME_HOLD_S past this reading."""
        texts = self.presets.get(look) or []
        return self.start_overlay("game", texts, now + GAME_HOLD_S, now)

    def game_over(self, look, now):
        if self.overlay and self.overlay["kind"] == "game" and self.overlay["texts"] == self.compat(self.presets.get(look) or []):
            self.end_overlay(now)

    def score(self, team, colors, now):
        """A watched team scored: inside its game look a 10 s fast flash; otherwise 25 s of its colors."""
        self.last_score = (team, now)
        if self.overlay and self.overlay["kind"] == "game":
            if "flash" in MODES:
                self.log("score: %s" % team)
                for t in ("pal " + " ".join(colors[:4]), "mode flash", "speed 300"):
                    self.send(t, now, remember=False)
                self.burst_until = now + BURST_S
            return
        texts = ["on", "color off", "pal " + " ".join(colors[:4]), "mode flash", "speed 200"]
        self.start_overlay("score", texts, now + CELEBRATE_S, now)

    def walk_up(self, now):
        if self.greet_look and self.greet_look in self.presets:
            self.start_overlay("greet", self.presets[self.greet_look], now + GREET_S, now)

    def _overlay_tick(self, now):
        if self.burst_until and now >= self.burst_until:
            self.burst_until = None
            if self.overlay:
                for t in self.overlay["texts"]:
                    if t.startswith(("pal ", "mode ", "speed ")):
                        self.send(t, now, remember=False)
                if not any(t.startswith("speed ") for t in self.overlay["texts"]):
                    self.send("speed 100", now, remember=False)
        if self.overlay and now >= self.overlay["until"]:
            self.end_overlay(now)

    def preset_options(self):
        return [n for n, t in self.presets.items() if t and self.compat(t) is not None]

    def apply_preset(self, name, now):
        if name not in self.preset_options():
            return "no such preset: %r" % name[:40]
        self.preset = name
        for t in self.compat(self.presets[name]):
            self.send(t, now)
        return None

    def save_preset(self, name):
        name = (name or "").strip()
        if not PRESET_NAME.fullmatch(name):
            return "a preset name is 1 to 30 letters, digits, spaces or , . ' & ( ) + -"
        texts = self.look_texts()
        if len(self.presets) >= 40 and name not in self.presets:
            return "too many presets (40)"
        self.presets[name] = texts; self.preset = name
        self._write("presets.json", self.presets)
        self.log("preset saved: %s = %s" % (name, ", ".join(texts)))
        return None

    def delete_preset(self, name):
        if name not in self.presets:
            return "no such preset: %r" % (name or "")[:40]
        del self.presets[name]
        if self.preset == name:
            self.preset = None
        self._write("presets.json", self.presets)
        return None

    # ---- receiving
    def on_line(self, line, now):
        line = line.strip()
        if line.startswith("tx "):
            self.log("gateway: " + line)
            if line.startswith("tx bad") or line.startswith("tx busy"):
                self.stats["tx_refused"] += 1
            return
        m = PKT.match(line)
        if not m:
            return
        n, rssi, status, hexdata = int(m.group(1)), int(m.group(2)), int(m.group(3), 16), m.group(4)
        if status != 0 or len(hexdata) != 2 * n or n < 2:
            self.stats["bad_crc"] += 1; return
        data = bytes.fromhex(hexdata)
        p = parse_packet(data)
        if p is None:
            self.stats["foreign"] += 1; return
        kind, d = p
        if kind == "command":
            return                            # our own packet heard back (or another hub's): not for us
        key = (kind, d["nonce"], d["seq"])
        if key in self.seen:
            self.stats["repeat"] += 1; return
        self.seen.append(key)
        self.last_seen, self.rssi = now, rssi
        if kind == "status":
            self._status(d, now)
        else:
            self._event(d, now)
        self.dispatch(now)
        if self.on_change:
            self.on_change()

    def _status(self, d, now):
        prev = self.node
        # A restart while the hub watched, or a box that came up in the last 2 minutes: it has lost its look, so put it back.
        restarted = d["nonce"] != self.nonce and (self.nonce is not None or d["uptime_min"] <= 2)
        if d["nonce"] != self.nonce:
            if self.nonce is not None:
                self.log("node restarted (new nonce)")
            self.nonce = d["nonce"]; self.ctr = 0
        self.ctr = max(self.ctr, d["last_ctr"])
        self.node = d
        self.near = bool(d["flags"] & 4)
        self.greet = bool(d["flags"] & 16)     # read back from the node (PROTOCOL.md flags bit 4)
        self.lux = None if d["lux"] == 0xFFFF else d["lux"]
        if prev is None or prev["song"] != d["song"] or prev["nonce"] != d["nonce"]:
            if 1 <= d["song"] <= self.songs:
                self.sel_song = d["song"]
        self.stats["status"] += 1
        self._confirm(d, now)
        if restarted and self.want:
            self.restore(now, "box restarted")
        elif not self.jobs and not self.overlay:        # during an overlay the box shows it, not the wanted look
            self._sync_from(d)

    def _event(self, d, now):
        name = EVENT_NAMES.get(d["event"], "event%d" % d["event"])
        if d["nonce"] != self.nonce and self.nonce is not None:
            return                             # an event from a box that restarted and has not sent a status yet: wait for it
        if d["event"] == 1:
            self.near = True
            self.walk_up(now)
        elif d["event"] == 2:
            self.near = False
        if d["lux"] != 0xFFFF:
            self.lux = d["lux"]
        self.last_event = (name, d["arg"], now)
        self.stats["events"] += 1
        if self.on_event:
            self.on_event(name, d["arg"], self.lux)

    # ---- sending
    def send(self, text, now, remember=True):
        """Queue one command line. Returns None, or the reason it was refused. remember=False: not part of the wanted look."""
        text = text.strip()
        if not allowed_text(text):
            return "not an allowed command line: %r" % text[:50]
        kind = COALESCE.get(text.split()[0])
        if kind:
            for j in [j for j in self.jobs if j.state == "waiting" and COALESCE.get(j.text.split()[0]) == kind]:
                self.jobs.remove(j); self.stats["coalesced"] += 1
        if len(self.jobs) >= 16:
            return "too many waiting commands"
        self.jobs.append(Job(text, now))
        if remember:
            if self.overlay:                  # a person changed the look during a game, greeting or flash: theirs wins
                self.overlay = None; self.burst_until = None
            self._note_want(text)
        if text.startswith("greet "):
            self.greet = text.endswith("on")
        self.dispatch(now)
        return None

    def dispatch(self, now):
        """Send the first waiting job if nothing is in flight and a node nonce is known. One at a time keeps the order."""
        if not self.jobs or self.nonce is None:
            return
        j = self.jobs[0]
        if j.state == "sent":
            return
        self.ctr = max(self.ctr, self.node["last_ctr"] if self.node else 0) + 1
        j.ctr, j.nonce, j.sent_at, j.state = self.ctr, self.nonce, now, "sent"; j.tries += 1
        pkt = pack_command(j.nonce, j.ctr, j.text, self.key)
        self.out("cmd " + pkt.hex() + "\r\n")
        self.stats["sent"] += 1

    def _finish(self, j, result, now):
        j.state = result
        if self.jobs and self.jobs[0] is j:
            self.jobs.popleft()
        self.done.append(j); del self.done[:-50]
        if result != "ok":
            self.stats[result] += 1
            self.log("command %r: %s %s" % (j.text, result, j.note))

    def _confirm(self, d, now):
        if not self.jobs or self.jobs[0].state != "sent":
            return
        j = self.jobs[0]
        if d["nonce"] != j.nonce:
            j.state = "waiting"; j.tries -= 1       # the box restarted: sign again for the new nonce
            return
        if d["last_ctr"] >= j.ctr:
            if d["last_result"] == 2:
                j.note = "(the box refused the text)"; self._finish(j, "refused", now)
            else:
                self._finish(j, "ok", now)
        elif d["last_result"] == 3:
            j.note = "(bad tag: is the key the same on the box?)"; self._finish(j, "bad_tag", now)
        elif d["last_result"] == 4:
            j.state = "waiting"                     # our counter was behind (box has a higher one): next dispatch is above it

    def tick(self, now):
        """Resend a command that was not confirmed. Not for next/prev: sent twice they would step twice."""
        self._overlay_tick(now)
        if self.jobs and self.jobs[0].state == "sent" and now - self.jobs[0].sent_at >= CMD_WAIT_S:
            j = self.jobs[0]
            if j.text in ("next", "prev"):
                j.note = "(no confirmation, not repeated)"; self._finish(j, "unconfirmed", now)
            elif j.tries >= CMD_TRIES:
                j.note = "(no confirmation after %d tries)" % j.tries; self._finish(j, "lost", now)
            else:
                j.state = "waiting"
            if self.jobs:
                self.dispatch(now)
        elif self.jobs and self.jobs[0].state == "waiting":
            self.dispatch(now)
        if self.jobs and now - self.jobs[0].created > 60 and self.jobs[0].state == "waiting":
            self._finish(self.jobs[0], "expired", now)

    def online(self, now):
        return self.last_seen is not None and now - self.last_seen < NODE_TIMEOUT_S

    # ---- what Home Assistant sees
    def light_state(self):
        n = self.node
        if not n:
            return None
        d = {"state": "ON" if n["flags"] & 1 else "OFF", "brightness": int(round(n["bright"] * 255 / 100)),
             "color_mode": "rgb", "effect": MODES[n["mode"]] if n["mode"] < len(MODES) else None}
        if n["flags"] & 8:
            d["color"] = {"r": n["r"], "g": n["g"], "b": n["b"]}
        return d

    def snapshot(self, now):
        n = self.node or {}
        return dict(
            near=self.near, lux=self.lux, playing=bool(n.get("flags", 0) & 2), song=self.sel_song, greet=self.greet,
            last_seen=None if self.last_seen is None else time.strftime("%Y-%m-%dT%H:%M:%S%z", time.localtime(self.last_seen)),
            rssi=self.rssi, uptime_min=n.get("uptime_min"), last_result=RESULT_NAMES.get(n.get("last_result", 0)),
            online=self.online(now), pending=len(self.jobs), lost=self.stats["lost"],
            preset=self.preset, preset_name=self.preset_name, speed=self.want.get("speed", 100),
            pattern=self.pattern, color1=self.colors[0], color2=self.colors[1], color3=self.colors[2])


# --------------------------------------------------------------------------- score watcher


class ScoreWatch:
    """Polls ESPN for each watched team: every 60 s, every 20 s while a game is live. Calls hub.score on our team's points.
    teams: [{"name": "Lions", "path": "football/nfl/teams/det", "abbr": "DET", "colors": ["0076b6", "c0c0c0"], "look": "Lions"}, ...]
    "look" (a preset name) runs for the whole live game; without it, only scores flash."""
    def __init__(self, hub, teams, fetch=None):
        self.hub, self.teams, self.seen = hub, teams, {}
        self.fetch = fetch or self._fetch

    @staticmethod
    def _fetch(path):
        import urllib.request
        req = urllib.request.Request(ESPN + path, headers={"User-Agent": "lights-hub"})
        with urllib.request.urlopen(req, timeout=10) as r:
            return json.load(r)

    @staticmethod
    def game(doc, abbr):
        """(event id, state 'pre'/'in'/'post', our score) of the team's current or next game, or None."""
        ev = ((doc.get("team") or {}).get("nextEvent") or [{}])[0]
        comp = (ev.get("competitions") or [{}])[0]
        state = ((comp.get("status") or {}).get("type") or {}).get("state")
        for c in comp.get("competitors") or []:
            if (c.get("team") or {}).get("abbreviation") == abbr:
                sc = c.get("score")
                val = sc.get("value") if isinstance(sc, dict) else None
                return ev.get("id"), state, None if val is None else int(val)
        return None

    def poll(self, now):
        live = False
        for t in self.teams:
            try:
                g = self.game(self.fetch(t["path"]), t["abbr"])
            except Exception as e:             # no network, a changed page: try again next time
                self.hub.log("scores: %s: %s" % (t["name"], e)); continue
            if not g:
                continue
            ev, state, pts = g
            live = live or state == "in"
            key = t["name"]
            prev = self.seen.get(key)
            self.seen[key] = (ev, pts)
            if state == "in" and t.get("look"):
                self.hub.game(t["name"], t["look"], now)
            elif state == "post" and prev and prev[0] == ev and t.get("look"):
                self.hub.game_over(t["look"], now)
            if state == "in" and pts is not None and prev and prev[0] == ev and prev[1] is not None and pts > prev[1]:
                self.hub.score(t["name"], t["colors"], now)
        return 20.0 if live else 60.0

    def start(self):
        def run():
            while True:
                try:
                    wait = self.poll(time.time())
                except Exception as e:
                    print("scores:", e, flush=True); wait = 60.0
                time.sleep(wait)
        threading.Thread(target=run, daemon=True).start()
        return self


# --------------------------------------------------------------------------- Home Assistant over MQTT


class HaMqtt:
    """The box as one Home Assistant device, by MQTT device discovery.

    Topics, with <base> = holiday-lights/<id>:
      homeassistant/device/<id>/config   discovery, retained
      <base>/hub, <base>/node            online / offline, retained (hub is also the last will; node = a packet in the last 35 s)
      <base>/light                       light state as JSON, retained
      <base>/state                       the other values as one JSON object, retained
      <base>/event                       one JSON object per box event, not retained
      <base>/set/light                   Home Assistant's JSON light command
      <base>/set/song                    the select's option ("Song 3"); only picks, does not play
      <base>/set/play, set/stop          buttons (PRESS)
      <base>/set/greet                   ON / OFF
      <base>/set/command                 a raw command line, for automations (only the allowed lines)
    """
    BIRTH = "homeassistant/status"

    def __init__(self, hub, host, port=1883, user=None, password=None, device_id="holiday_lights", simulated=False, birth_delay=1.0, client=None):
        import mqtt_min
        self.hub, self.sim, self.birth_delay = hub, simulated, birth_delay
        self.id = device_id + ("_sim" if simulated else "")
        self.base = "holiday-lights/" + self.id
        self.config_topic = "homeassistant/device/%s/config" % self.id
        self.sent, self.again_at = {}, None
        self.q = collections.deque(maxlen=50); self.wake = threading.Event()
        self.lock = threading.Lock()
        hub.on_event = lambda name, arg, lux: (self.q.append((name, arg, lux)), self.wake.set())
        hub.on_change = self.wake.set
        self.client = client or mqtt_min.Client(host, port, client_id="lights-hub-" + self.id, user=user, password=password,
                                                will=(self.base + "/hub", "offline", True), on_connect=self._connected, on_message=self._message)

    def song_options(self):
        return ["Song %d" % i for i in range(1, self.hub.songs + 1)]

    def _connected(self, client):
        client.subscribe(self.BIRTH)
        for t in ("light", "song", "play", "stop", "greet", "command", "preset", "speed", "preset_name", "save_preset", "delete_preset",
                  "pattern", "color1", "color2", "color3"):
            client.subscribe(self.base + "/set/" + t)
        self.sent = {}; self.wake.set()

    def _message(self, topic, payload):
        now = time.time()
        text = payload.decode(errors="replace").strip()
        with self.lock:
            if topic == self.BIRTH and text == "online":
                self.again_at = now + self.birth_delay; self.wake.set(); return
            sub = topic[len(self.base) + 5:] if topic.startswith(self.base + "/set/") else None
            if sub == "light":
                for t in light_command_to_texts(text):
                    self._send(t, now)
            elif sub == "song":
                m = re.fullmatch(r"Song (\d+)", text)
                if m and 1 <= int(m.group(1)) <= self.hub.songs:
                    self.hub.sel_song = int(m.group(1))
            elif sub == "play" and text.upper() == "PRESS":
                self._send("song %d" % self.hub.sel_song, now)
            elif sub == "stop" and text.upper() == "PRESS":
                self._send("stop", now)
            elif sub == "greet" and text.upper() in ("ON", "OFF"):
                self._send("greet " + text.lower(), now)
            elif sub == "command":
                self._send(text, now)
            elif sub == "preset":
                err = self.hub.apply_preset(text, now)
                if err:
                    self.hub.log("mqtt: " + err)
            elif sub == "speed":
                try:
                    self._send("speed %d" % max(10, min(400, int(round(float(text))))), now)
                except ValueError:
                    pass
            elif sub == "pattern" and text in PATTERNS:
                self.hub.pattern = text; self._pickers(now)
            elif sub in ("color1", "color2", "color3") and (text in COLOR_NAMES or (text == "None" and sub != "color1")):
                self.hub.colors[int(sub[-1]) - 1] = text; self._pickers(now)
            elif sub == "preset_name":
                self.hub.preset_name = text[:30]
            elif sub == "save_preset" and text.upper() == "PRESS":
                err = self.hub.save_preset(self.hub.preset_name)
                if err:
                    self.hub.log("mqtt: " + err)
            elif sub == "delete_preset" and text.upper() == "PRESS":
                err = self.hub.delete_preset(self.hub.preset)
                if err:
                    self.hub.log("mqtt: " + err)
            self.wake.set()

    def _pickers(self, now):
        err = self.hub.apply_pickers(now)
        if err:
            self.hub.log("mqtt: " + err)

    def _send(self, text, now):
        err = self.hub.send(text, now)
        if err:
            self.hub.log("mqtt: " + err)

    def discovery(self):
        b = self.base
        hub_up = [dict(topic=b + "/hub")]; live = hub_up + [dict(topic=b + "/node")]

        def ent(platform, key, name, is_live=True, **kw):
            c = dict(platform=platform, unique_id=self.id + "_" + key, name=name, availability=live if is_live else hub_up, **kw)
            if is_live:
                c["availability_mode"] = "all"
            return c

        def val(key):
            return dict(state_topic=b + "/state", value_template="{{ value_json.%s }}" % key)
        return dict(
            device=dict(identifiers=[self.id], name="Holiday lights" + (" (simulated)" if self.sim else ""), manufacturer="Fox Red Labs",
                        model="Light box (sub-1 GHz link)"),
            origin=dict(name="lights hub"),
            components=dict(
                light=ent("light", "light", "Lights", schema="json", state_topic=b + "/light", command_topic=b + "/set/light",
                          brightness=True, supported_color_modes=["rgb"], effect=True, effect_list=MODES, optimistic=False),
                song=ent("select", "song", "Song", options=self.song_options(), command_topic=b + "/set/song", icon="mdi:music-note",
                         **val("song_name")),
                play=ent("button", "play", "Play song", command_topic=b + "/set/play", payload_press="PRESS", icon="mdi:play"),
                preset=ent("select", "preset", "Preset", options=self.hub.preset_options(), command_topic=b + "/set/preset", icon="mdi:palette",
                           **val("preset")),
                speed=ent("number", "speed", "Speed", command_topic=b + "/set/speed", min=10, max=400, step=10, mode="slider",
                          icon="mdi:speedometer", **val("speed")),
                preset_name=ent("text", "preset_name", "New preset name", False, command_topic=b + "/set/preset_name", min=0, max=30,
                                icon="mdi:rename", **val("preset_name")),
                save_preset=ent("button", "save_preset", "Save look as preset", False, command_topic=b + "/set/save_preset", payload_press="PRESS",
                                icon="mdi:content-save"),
                delete_preset=ent("button", "delete_preset", "Delete selected preset", False, command_topic=b + "/set/delete_preset",
                                  payload_press="PRESS", icon="mdi:delete", entity_category="config"),
                **({} if not self.hub.pickers_on() else dict(
                    pattern=ent("select", "pattern", "Pattern", options=list(PATTERNS), command_topic=b + "/set/pattern", icon="mdi:animation-play",
                                **val("pattern")),
                    color1=ent("select", "color1", "Color 1", options=list(COLOR_NAMES), command_topic=b + "/set/color1", icon="mdi:numeric-1-circle",
                               **val("color1")),
                    color2=ent("select", "color2", "Color 2", options=["None"] + list(COLOR_NAMES), command_topic=b + "/set/color2",
                               icon="mdi:numeric-2-circle", **val("color2")),
                    color3=ent("select", "color3", "Color 3", options=["None"] + list(COLOR_NAMES), command_topic=b + "/set/color3",
                               icon="mdi:numeric-3-circle", **val("color3")))),
                stop=ent("button", "stop", "Stop song", command_topic=b + "/set/stop", payload_press="PRESS", icon="mdi:stop"),
                greet=ent("switch", "greet", "Greet on approach", command_topic=b + "/set/greet", payload_on="ON", payload_off="OFF",
                          icon="mdi:human-greeting", **dict(state_topic=b + "/state", value_template="{{ value_json.greet }}")),
                near=ent("binary_sensor", "near", "Someone near", device_class="occupancy", payload_on="ON", payload_off="OFF",
                         **dict(state_topic=b + "/state", value_template="{{ value_json.near }}")),
                playing=ent("binary_sensor", "playing", "Song playing", payload_on="ON", payload_off="OFF",
                            **dict(state_topic=b + "/state", value_template="{{ value_json.playing }}")),
                lux=ent("sensor", "lux", "Light level", device_class="illuminance", unit_of_measurement="lx", state_class="measurement", **val("lux")),
                box_event=ent("event", "box_event", "Box event", state_topic=b + "/event", event_types=list(EVENT_NAMES.values())),
                online=ent("binary_sensor", "online", "Box online", False, state_topic=b + "/node", payload_on="online", payload_off="offline",
                           device_class="connectivity", entity_category="diagnostic"),
                last_seen=ent("sensor", "last_seen", "Last heard", False, device_class="timestamp", entity_category="diagnostic", **val("last_seen")),
                rssi=ent("sensor", "rssi", "Signal", False, device_class="signal_strength", unit_of_measurement="dBm", state_class="measurement",
                         entity_category="diagnostic", **val("rssi")),
                uptime=ent("sensor", "uptime", "Box uptime", False, device_class="duration", unit_of_measurement="min", state_class="measurement",
                           entity_category="diagnostic", **val("uptime_min")),
                last_result=ent("sensor", "last_result", "Last command result", False, entity_category="diagnostic", **val("last_result")),
            ))

    def state(self, now):
        s = self.hub.snapshot(now)
        s["near"] = "ON" if s["near"] else "OFF"
        s["playing"] = "ON" if s["playing"] else "OFF"
        s["greet"] = None if s["greet"] is None else ("ON" if s["greet"] else "OFF")
        s["song_name"] = "Song %d" % s["song"]
        return s

    def _retain(self, topic, payload):
        if self.sent.get(topic) != payload and self.client.publish(topic, payload, retain=True):
            self.sent[topic] = payload

    def step(self, now=None):
        now = time.time() if now is None else now
        if not self.client.connected:
            return
        with self.lock:
            if self.again_at is not None and time.time() >= self.again_at:
                self.again_at = None; self.sent = {}
            self._retain(self.config_topic, json.dumps(self.discovery(), sort_keys=True))
            self._retain(self.base + "/hub", "online")
            self._retain(self.base + "/node", "online" if self.hub.online(now) else "offline")
            ls = self.hub.light_state()
            if ls is not None:
                self._retain(self.base + "/light", json.dumps(ls, sort_keys=True))
            self._retain(self.base + "/state", json.dumps(self.state(now), sort_keys=True))
            while self.q:
                name, arg, lux = self.q.popleft()
                self.client.publish(self.base + "/event", json.dumps(dict(event_type=name, arg=arg, lux=lux), sort_keys=True))

    def start(self):
        self.client.start()
        threading.Thread(target=self._loop, daemon=True).start()
        return self

    def _loop(self):
        while True:
            self.wake.wait(1.0); self.wake.clear()
            try:
                self.step()
            except Exception as e:                 # never take the hub down with it
                print("mqtt:", e, flush=True)

    def remove(self):
        self.client.start()
        if not self.client.wait(10):
            return False
        for t in (self.config_topic, self.base + "/light", self.base + "/state", self.base + "/node", self.base + "/hub"):
            self.client.publish(t, b"", retain=True)
        time.sleep(0.5); self.client.stop()
        return True


# --------------------------------------------------------------------------- simulated node and gateway


class SimNode:
    """A fake light box: Python model of the node. Gets `cmd <hex>` lines as the gateway would, sends `pkt` lines back.
    It models the PROTOCOL.md checks and the command texts, nothing of the engine's pixels."""
    def __init__(self, emit, key=TEST_KEY, nonce=None, rng=None, songs=DEFAULT_SONGS, lux=120):
        self.emit, self.key, self.rng = emit, key, rng or random.Random()
        self.link = NodeLink(nonce if nonce is not None else self.rng.getrandbits(32))
        self.seq, self.n, self.boot = 0, 0, 0.0
        self.on, self.mode, self.bright, self.color, self.song, self.playing, self.near, self.lux = True, 0, 100, None, 0, False, False, lux
        self.greet, self.songs, self.next_status, self.rssi, self.log = False, songs, 0.0, -62, []
        self.pal = []
        self.song_ends = None

    def _pkt(self, data):
        self.n += 1
        self.emit("pkt %d len=%d rssi=%d status=0x00 data=%s\r\n" % (self.n, len(data), self.rssi, data.hex()))

    def status(self, now):
        c = self.color or (0, 0, 0)
        flags = self.on | self.playing << 1 | self.near << 2 | (self.color is not None) << 3 | bool(getattr(self, "greet", True)) << 4
        self.seq = (self.seq + 1) & 0xFFFF
        self._pkt(pack_status(self.seq, self.link.nonce, self.link.last_ctr, flags, self.mode, self.bright, c[0], c[1], c[2], self.song, self.lux,
                              self.link.last_result, min(65535, int((now - self.boot) / 60))))
        self.next_status = now + 10

    def event(self, kind, arg=0):
        self.seq = (self.seq + 1) & 0xFFFF
        pk = pack_event(self.seq, self.link.nonce, kind, arg, self.lux)
        for _ in range(3):                          # three copies, same seq (the real box spaces them 150 ms apart)
            self._pkt(pk)

    def approach(self, now):
        self.near = True; self.event(1)
        if self.greet and self.song:
            self.playing = True
        self.status(now)

    def leave(self, now):
        self.near = False; self.event(2); self.status(now)

    def hear(self, line, now):
        """The gateway's input line."""
        line = line.strip()
        if not line.startswith("cmd "):
            return
        try:
            data = bytes.fromhex(line[4:])
        except ValueError:
            self.emit("tx bad\r\n"); return
        self.emit("tx sent len=%d ok=1\r\n" % len(data))
        r, text = self.link.accept(data, self.key)
        if r == ACC_OK:
            if not self._run(text, now):
                self.link.last_result = 2
            self.log.append(text)
        if r in (ACC_OK, ACC_BAD_TEXT, ACC_OLD_CTR, ACC_BAD_TAG):
            self.status(now)

    def _run(self, text, now):
        w = text.split()
        try:
            if w[0] == "on" and len(w) == 1: self.on = True
            elif w[0] == "off" and len(w) == 1: self.on = False
            elif w[0] in ("next", "prev") and len(w) == 1: self.mode = (self.mode + (1 if w[0] == "next" else -1)) % len(MODES)
            elif w[0] == "mode" and len(w) == 2:
                self.mode = int(w[1]) if w[1].isdigit() and int(w[1]) < len(MODES) else MODES.index(w[1])
            elif w[0] == "bright" and len(w) == 2 and 0 <= int(w[1]) <= 100: self.bright = int(w[1])
            elif w[0] == "color" and len(w) == 2:
                self.color = None if w[1] == "off" else tuple(int(w[1][i:i + 2], 16) for i in (0, 2, 4))
            elif w[0] == "song" and len(w) == 2 and 1 <= int(w[1]) <= self.songs: self.song, self.playing = int(w[1]), True; self.song_ends = now + 30
            elif w[0] == "show" and len(w) == 2 and 1 <= int(w[1]) <= self.songs: self.song, self.playing = int(w[1]), False
            elif w[0] == "stop" and len(w) == 1: self.playing = False
            elif w[0] == "greet" and len(w) == 2 and w[1] in ("on", "off"): self.greet = w[1] == "on"
            elif w[0] == "speed" and len(w) == 2: pass
            elif w[0] == "pal" and 2 <= len(w) <= 5: self.pal = w[1:]
            else: return False
        except (ValueError, IndexError):
            return False
        return True

    def tick(self, now):
        if self.song_ends is not None and now >= self.song_ends:
            self.song_ends = None; self.playing = False; self.event(4, self.song); self.status(now)
        if now >= self.next_status:
            self.status(now)


def run_demo(hub, sim, clock, script, seconds=None):
    """Virtual time, no sleeping: a scripted day of a simulated box. clock is a one-item list the node's emit shares with the hub;
    script is a list of (second, kind, payload) with kind light | line | approach | leave. Returns what the box ran."""
    t = 1000.0; sim.boot = t - 600
    script = sorted(script, key=lambda x: x[0])
    end = seconds or (script[-1][0] + 5 if script else 30)
    i = 0
    for s in range(int(end * 10)):
        now = clock[0] = t + s / 10.0
        sim.tick(now)
        while i < len(script) and script[i][0] <= s / 10.0:
            _, kind, payload = script[i]; i += 1
            if kind == "light":
                for text in light_command_to_texts(payload):
                    hub.log("home assistant -> %s" % text); hub.send(text, now)
            elif kind == "line":
                hub.log("home assistant -> %s" % payload); hub.send(payload, now)
            elif kind == "approach": sim.approach(now)
            elif kind == "leave": sim.leave(now)
        hub.tick(now)
    return sim.log


DEMO = [(1, "light", {"state": "ON", "effect": "colors", "brightness": 128}), (3, "light", {"color": {"r": 0, "g": 255, "b": 0}}),
        (5, "line", "song 3"), (8, "approach", None), (9, "line", "stop"), (11, "leave", None), (13, "line", "greet on"),
        (15, "line", "show 2"), (17, "light", {"state": "OFF"})]


# --------------------------------------------------------------------------- running it


def serial_loop(hub, portname, baud=115200):
    import serial                                   # pyserial, only for a real gateway
    ser = serial.Serial(portname, baud, timeout=0.5)
    lock = threading.Lock()

    def out(line):
        with lock:
            ser.write(line.encode())
    hub.out = out
    buf = b""
    while True:
        buf += ser.read(256)
        while b"\n" in buf:
            ln, buf = buf.split(b"\n", 1)
            hub.on_line(ln.decode(errors="replace"), time.time())
        hub.tick(time.time())


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port", help="the gateway's serial port (needs pyserial)")
    ap.add_argument("--key-file", help="file with the 16-byte link key as 32 hex characters (outside the repository)")
    ap.add_argument("--replay", help="read receiver lines from this file instead of a port")
    ap.add_argument("--simulate", action="store_true", help="a fake node and gateway: no radio; with --mqtt also a fake Home Assistant device")
    ap.add_argument("--mqtt", metavar="HOST[:PORT]", help="publish to Home Assistant through this broker (MQTT_USER, MQTT_PASSWORD from the environment)")
    ap.add_argument("--id", default="holiday_lights", help="device id (default holiday_lights)")
    ap.add_argument("--songs", type=int, default=DEFAULT_SONGS, help="how many songs the select offers")
    ap.add_argument("--mqtt-remove", action="store_true", help="with --mqtt: take the device out of Home Assistant and stop")
    ap.add_argument("--modes", type=int, default=len(ALL_MODES), help="how many of the modes the box's firmware has (default all %d)" % len(ALL_MODES))
    ap.add_argument("--data", help="folder for the cache: the wanted look (want.json) and presets (presets.json)")
    ap.add_argument("--scores", help="JSON file of teams to watch for scores (ESPN public pages); see ScoreWatch")
    ap.add_argument("--greet", default="Candy cane", help="preset shown for 60 s when someone walks up ('' for none)")
    ap.add_argument("--seconds", type=float, default=0, help="with --simulate --mqtt: stop after this many seconds (default: run until Ctrl-C)")
    a = ap.parse_args(argv)
    if a.simulate:
        key = TEST_KEY
        print("simulated: using the tests' key, no radio", flush=True)
    elif a.key_file:
        try:
            key = load_key(a.key_file)
        except ValueError as e:
            sys.exit(str(e))
    else:
        sys.exit("a key file is needed: --key-file PATH (or --simulate)")
    MODES[:] = ALL_MODES[:max(1, min(a.modes, len(ALL_MODES)))]
    hub = Hub(key, songs=a.songs)
    hub.greet_look = a.greet
    if a.data:
        hub.load_data(a.data)
    if a.scores and not a.simulate:
        with open(a.scores) as fh:
            ScoreWatch(hub, json.load(fh)).start()
    ha = None
    if a.mqtt:
        host, _, port = a.mqtt.partition(":")
        ha = HaMqtt(hub, host, int(port or 1883), os.environ.get("MQTT_USER"), os.environ.get("MQTT_PASSWORD"), a.id, simulated=a.simulate)
        if a.mqtt_remove:
            sys.exit(0 if ha.remove() else "broker not reachable")
    if a.simulate and not a.mqtt:
        clock = [1000.0]
        sim = SimNode(lambda line: hub.on_line(line, clock[0]), rng=random.Random(1), songs=a.songs)
        hub.out = lambda line: sim.hear(line, clock[0])
        sent = run_demo(hub, sim, clock, DEMO)
        print("box saw: %s" % ", ".join(sent), flush=True)
        print("last light state: %s" % json.dumps(hub.light_state(), sort_keys=True), flush=True)
        return 0
    if ha:
        ha.start()
    if a.simulate:
        rng = random.Random()
        sim = SimNode(lambda line: hub.on_line(line, time.time()), rng=rng, songs=a.songs)
        sim.boot = time.time(); hub.out = lambda line: sim.hear(line, time.time())
        nxt = time.time() + 30
        try:
            end = time.time() + a.seconds if a.seconds else None
            while end is None or time.time() < end:
                now = time.time(); sim.tick(now); hub.tick(now)
                if now >= nxt:
                    (sim.leave if sim.near else sim.approach)(now); nxt = now + rng.uniform(5, 40)
                time.sleep(0.1)
        except KeyboardInterrupt:
            pass
        return 0
    if a.replay:
        for ln in open(a.replay):
            hub.on_line(ln, time.time())
        print("replayed; node: %s" % json.dumps(hub.light_state(), sort_keys=True))
        return 0
    if not a.port:
        sys.exit("give --port (a gateway), --replay FILE or --simulate")
    try:
        serial_loop(hub, a.port)
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
