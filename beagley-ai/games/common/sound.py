"""Happy sounds for the camera games, made from sine waves and noise at start-up (no sound files, nothing copied).

A game builds a bank {name: samples} from the helpers here and hands it to Sound, which writes one WAV per name to a
temporary folder and plays them with a small player program: afplay on a Mac; aplay, paplay or a GStreamer one-liner on
the board (first one found). Effects overlap (up to 4 at once); one music track at a time can be started and stopped
(Freeze Dance stops the music to say "freeze").
"""
import os
import shutil
import subprocess
import tempfile
import wave

import numpy as np

SR = 22050
PENTA = [523.25, 587.33, 659.25, 783.99, 880.0]   # C5 D5 E5 G5 A5: any order of these sounds nice


def _t(dur):
    return np.arange(int(SR * dur)) / SR


def env(n, attack=0.004, decay=6.0):
    t = np.arange(n) / SR
    return np.minimum(1, t / attack) * np.exp(-decay * t)


def tone(freq, dur, decay=5.0, harm=0.3, vol=0.5):
    t = _t(dur)
    return (np.sin(2 * np.pi * freq * t) + harm * np.sin(4 * np.pi * freq * t)) * env(len(t), decay=decay) * vol


def pop(freq):
    n = int(SR * 0.28)
    t = np.arange(n) / SR
    sweep = np.sin(2 * np.pi * (freq * 0.6 * t + freq * 0.9 * (1 - np.exp(-t * 30)) / 30))   # quick rise: a bloop
    shimmer = 0.25 * np.sin(2 * np.pi * freq * 2 * t)
    click = np.random.RandomState(1).randn(n) * np.exp(-t * 180) * 0.35
    return (sweep + shimmer) * env(n, decay=9.0) * 0.6 + click * 0.5


def arpeggio(freqs, step=0.12, dur=0.5, decay=4.5, vol=0.35):
    out = np.zeros(int(SR * (step * len(freqs) + dur)))
    for i, f in enumerate(freqs):
        s = int(SR * step * i)
        x = tone(f, dur, decay, vol=vol)
        out[s:s + len(x)] += x
    return out


def fanfare():
    return arpeggio([523.25, 659.25, 783.99, 1046.5])


def big_fanfare():
    a = arpeggio([523.25, 659.25, 783.99, 1046.5, 783.99, 1046.5, 1318.5], step=0.14, dur=0.7, vol=0.3)
    chord = sum(tone(f, 1.2, 2.0, vol=0.18) for f in (523.25, 659.25, 783.99, 1046.5))
    out = np.zeros(len(a) + len(chord))
    out[:len(a)] += a
    out[int(SR * 0.98):int(SR * 0.98) + len(chord)] += chord
    return out


def sparkle(seed=0):
    r = np.random.RandomState(seed)
    out = np.zeros(int(SR * 0.6))
    for i in range(6):
        f = 1046.5 * 2 ** (r.choice([0, 2, 4, 7, 9, 12]) / 12.0)
        s = int(SR * 0.05 * i)
        x = tone(f, 0.3, 10, harm=0.1, vol=0.18)
        out[s:s + len(x)] += x
    return out


def boing(f0=220.0, dur=0.55):
    """A springy wobble: the pitch jumps up and wobbles back down."""
    t = _t(dur)
    f = f0 * (1.6 + 0.5 * np.sin(2 * np.pi * 9 * t) * np.exp(-4 * t)) * np.exp(-1.2 * t)
    ph = 2 * np.pi * np.cumsum(f) / SR
    return (np.sin(ph) + 0.2 * np.sin(2 * ph)) * env(len(t), attack=0.005, decay=4.0) * 0.55


def whoosh(dur=0.45, up=True):
    t = _t(dur)
    r = np.random.RandomState(3).randn(len(t))
    # a moving one-pole low-pass on noise: the cutoff sweeps, so it sounds like air going by
    a = np.linspace(0.05, 0.4, len(t)) if up else np.linspace(0.4, 0.05, len(t))
    y = np.zeros(len(t))
    acc = 0.0
    for i in range(len(t)):
        acc += a[i] * (r[i] - acc)
        y[i] = acc
    return y * np.sin(np.pi * t / dur) * 0.9


def slide(f0, f1, dur=0.35, vol=0.45):
    t = _t(dur)
    f = np.geomspace(f0, f1, len(t))
    ph = 2 * np.pi * np.cumsum(f) / SR
    return np.sin(ph) * env(len(t), decay=2.5) * vol


def womp(f0=311.13, vol=0.5):
    """A soft "aww": two falling notes, the second lower. Says "missed" without being harsh."""
    a, b = slide(f0, f0 * 0.84, 0.22, vol), slide(f0 * 0.75, f0 * 0.5, 0.38, vol)
    out = np.zeros(int(SR * 0.26) + len(b))
    out[:len(a)] += a
    out[int(SR * 0.26):] += b
    return out


def cheer(vol=0.34):
    """A bright "yes!": a quick rising run with a sparkle on top. Says "made it"."""
    a = arpeggio([659.25, 783.99, 1046.5, 1318.5], step=0.06, dur=0.4, vol=vol)
    s = sparkle(2)
    out = np.zeros(max(len(a), int(SR * 0.2) + len(s)))
    out[:len(a)] += a
    out[int(SR * 0.2):int(SR * 0.2) + len(s)] += s * 0.8
    return out


def beep(freq=880, dur=0.18, vol=0.4):
    return tone(freq, dur, decay=8, harm=0.15, vol=vol)


def music(seconds=16.0, bpm=120, seed=0, key=0):
    """A cheerful loop: bouncy bass, off-beat chords, a pentatonic melody, a soft kick and hi-hat. Made, not sampled."""
    r = np.random.RandomState(seed)
    beat = 60.0 / bpm
    n = int(SR * seconds)
    out = np.zeros(n + SR)
    st = 2 ** (key / 12.0)
    prog = [(261.63, 329.63, 392.0), (220.0, 261.63, 329.63), (174.61, 220.0, 261.63), (196.0, 246.94, 293.66)]   # C Am F G
    bass = [130.81, 110.0, 87.31, 98.0]
    scale = [523.25, 587.33, 659.25, 783.99, 880.0, 1046.5]
    nbeats = int(seconds / beat)
    melody_idx = 2
    for b in range(nbeats):
        s = int(SR * b * beat)
        bar = (b // 4) % 4
        k = tone(55 * st, 0.18, 14, harm=0, vol=0.7) * np.exp(-np.arange(int(SR * 0.18)) / SR * 6)
        kk = np.sin(2 * np.pi * np.cumsum(np.geomspace(140, 45, len(k))) / SR) * env(len(k), decay=14) * 0.55
        out[s:s + len(kk)] += kk
        hs = s + int(SR * beat / 2)
        hat = r.randn(int(SR * 0.05)) * env(int(SR * 0.05), attack=0.001, decay=60) * 0.12
        out[hs:hs + len(hat)] += hat
        bl = tone(bass[bar] * st * (2 if b % 2 else 1), beat * 0.9, 5, harm=0.5, vol=0.28)
        out[s:s + len(bl)] += bl
        if b % 2 == 1:
            for f in prog[bar]:
                c = tone(f * st, beat * 0.45, 9, harm=0.2, vol=0.08)
                out[hs:hs + len(c)] += c
        for half in (0, 1):
            if r.rand() < (0.75 if half == 0 else 0.45):
                melody_idx = int(np.clip(melody_idx + r.choice([-2, -1, 1, 1, 2]), 0, len(scale) - 1))
                ms = s + int(SR * half * beat / 2)
                m = tone(scale[melody_idx] * st, beat * 0.5, 7, harm=0.25, vol=0.16)
                out[ms:ms + len(m)] += m
    out = out[:n]
    fade = int(SR * 0.05)
    out[-fade:] *= np.linspace(1, 0, fade)
    return out / max(1.0, np.abs(out).max() / 0.9)


def write_wav(path, x):
    x = np.clip(x, -1, 1)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32000).astype("<i2").tobytes())


class Sound:
    def __init__(self, bank, mute=False, prefix="camgames-snd-"):
        self.dir = tempfile.mkdtemp(prefix=prefix)
        self.files = {}
        for name, x in bank.items():
            fn = "_".join(str(v) for v in name) if isinstance(name, tuple) else str(name)
            self.files[name] = os.path.join(self.dir, fn + ".wav")
            write_wav(self.files[name], x)
        self.mute = mute
        self.player = None if mute else self._find_player()
        self.procs = []
        self.music_proc = None
        self.hold_proc = None
        self._hold_open()

    def _hold_open(self):
        """Keep the board's HDMI sound stream running for the whole game by playing silence into the mixer.
        Without it the card is opened for each effect and closed after it, so a game with no music sends the TV a new
        stream for every 0.3 s sound; a TV needs longer than that to start playing a new stream."""
        if self.mute or not self.player or self.player[0] != "aplay" or "-D" not in self.player or os.environ.get("CAMGAMES_NO_HOLD"):
            return
        try:
            self.hold_proc = subprocess.Popen(self.player + ["-t", "raw", "-f", "S16_LE", "-r", str(SR), "-c", "1", "/dev/zero"],
                                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError:
            self.hold_proc = None

    @staticmethod
    def _find_player():
        dev = os.environ.get("CAMGAMES_ALSA_DEVICE")          # tests: "null" plays to nowhere
        if not dev and os.path.isdir("/proc/asound/HDMI"):
            # The board's HDMI device takes one player at a time: a second aplay fails with "Device or resource busy",
            # so an effect during the music was silent. ALSA's mixer on that card lets them overlap (measured: 2 at once).
            dev = "plug:dmix:HDMI"
        for cmd in (["afplay"], ["aplay", "-q"] + (["-D", dev] if dev else []), ["paplay"]):
            if shutil.which(cmd[0]):
                return cmd
        if shutil.which("gst-launch-1.0"):
            return ["gst-launch-1.0", "-q", "__GST__"]
        return None

    def _cmd(self, path):
        if self.player[-1] == "__GST__":
            return ["gst-launch-1.0", "-q", "filesrc", "location=" + path, "!", "wavparse", "!", "audioconvert", "!", "audioresample", "!", "autoaudiosink"]
        return self.player + [path]

    def play(self, event):
        if self.mute or not self.player or event not in self.files:
            return
        self.procs = [p for p in self.procs if p.poll() is None]
        if len(self.procs) >= 4:
            return
        try:
            self.procs.append(subprocess.Popen(self._cmd(self.files[event]), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        except OSError:
            self.player = None

    def play_music(self, name, loop=False):
        """loop: play the track again and again until stop_music (aplay only: it takes a list of files and plays them in turn)."""
        self.stop_music()
        if self.mute or not self.player or name not in self.files:
            return
        cmd = self._cmd(self.files[name])
        if loop and self.player[0] == "aplay":
            cmd += [self.files[name]] * 59
        try:
            self.music_proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError:
            self.player = None

    def music_playing(self):
        return self.music_proc is not None and self.music_proc.poll() is None

    def stop_music(self):
        if self.music_proc is not None and self.music_proc.poll() is None:
            self.music_proc.terminate()
        self.music_proc = None

    def close(self):
        self.stop_music()
        for p in self.procs + ([self.hold_proc] if self.hold_proc else []):
            if p.poll() is None:
                p.terminate()
        self.hold_proc = None
        shutil.rmtree(self.dir, ignore_errors=True)

    def describe(self):
        return "muted" if self.mute else (" ".join(self.player) if self.player else "no player found (silent)")
