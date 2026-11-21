"""Buttons for the camera games: pads and keyboards through Linux evdev (the board, no window), or the OpenCV window keys
(a Mac). Devices are read without grabbing them, so homekey.py (beagley-ai/hub) still sees Start + Select held 2 s and
stops the game from outside. Pads plugged in later are picked up (rescan every 2 s).

Actions: "go" (A / Cross, Start, Enter, Space), "back" (B / Circle, Esc, Backspace), "mute" (M), "debug" (D),
"quit" (Q), and "any" for every press (the "Plug in the camera" screen leaves on any button).
"""
import os
import struct
import time

EV_KEY = 1
FMT = "llHHi"
SZ = struct.calcsize(FMT)
# evdev codes
BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST = 0x130, 0x131, 0x133, 0x134
BTN_SELECT, BTN_START, BTN_MODE = 0x13a, 0x13b, 0x13c
KEY_ESC, KEY_BACKSPACE, KEY_ENTER, KEY_SPACE, KEY_Q, KEY_M, KEY_D, KEY_KPENTER = 1, 14, 28, 57, 16, 50, 32, 96
EV_MAP = {BTN_SOUTH: "go", BTN_START: "go", KEY_ENTER: "go", KEY_KPENTER: "go", KEY_SPACE: "go",
          BTN_EAST: "back", KEY_ESC: "back", KEY_BACKSPACE: "back", KEY_Q: "quit", KEY_M: "mute", KEY_D: "debug"}
WIN_MAP = {13: "go", 32: "go", 27: "back", 8: "back", ord("q"): "quit", ord("m"): "mute", ord("d"): "debug", ord("b"): "back", ord("g"): "go"}


class Buttons:
    def __init__(self, use_evdev=None):
        self.use_evdev = (os.path.isdir("/dev/input") and os.uname().sysname == "Linux") if use_evdev is None else use_evdev
        self.fds = {}
        self.last_scan = 0.0
        self.held = set()
        self.injected = []

    def _scan(self):
        self.last_scan = time.time()
        try:
            names = sorted(n for n in os.listdir("/dev/input") if n.startswith("event"))
        except OSError:
            return
        have = set(self.fds.values())
        for n in names:
            p = "/dev/input/" + n
            if p not in have:
                try:
                    self.fds[os.open(p, os.O_RDONLY | os.O_NONBLOCK)] = p
                except OSError:
                    pass

    def poll(self, window_key=-1):
        """Actions pressed since the last call. window_key: the code from the display's poll_key()."""
        acts = list(self.injected)
        self.injected = []
        if window_key is not None and window_key >= 0:
            acts.append("any")
            if window_key in WIN_MAP:
                acts.append(WIN_MAP[window_key])
        if not self.use_evdev:
            return acts
        if time.time() - self.last_scan > 2.0:
            self._scan()
        for fd in list(self.fds):
            try:
                data = os.read(fd, SZ * 64)
            except BlockingIOError:
                continue
            except OSError:
                os.close(fd)
                del self.fds[fd]
                continue
            for off in range(0, len(data) - SZ + 1, SZ):
                _, _, typ, code, val = struct.unpack_from(FMT, data, off)
                if typ != EV_KEY:
                    continue
                if val == 1:
                    self.held.add(code)
                    if code == BTN_SELECT:
                        self.combo = True
                    if code == BTN_START:
                        # Start counts on release, and only if Select was not pressed meanwhile: Start + Select held
                        # is the way home (homekey.py), not "play"
                        self.combo = BTN_SELECT in self.held
                        continue
                    if code == BTN_SELECT:
                        continue
                    acts.append("any")
                    if code in EV_MAP:
                        acts.append(EV_MAP[code])
                elif val == 0:
                    self.held.discard(code)
                    if code == BTN_START and not getattr(self, "combo", False):
                        acts += ["any", "go"]
        return acts

    def close(self):
        for fd in self.fds:
            try:
                os.close(fd)
            except OSError:
                pass
        self.fds = {}
