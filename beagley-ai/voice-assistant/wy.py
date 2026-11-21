"""Small Wyoming client used by the voice bench (needs: pip install wyoming). Runs on the Mac against the board."""
import asyncio, time, wave, io
from wyoming.client import AsyncTcpClient
from wyoming.event import async_read_event  # noqa
from wyoming.info import Describe, Info
from wyoming.audio import AudioStart, AudioChunk, AudioStop
from wyoming.wake import Detect, Detection, NotDetected
from wyoming.asr import Transcribe, Transcript
from wyoming.tts import Synthesize, SynthesizeVoice

def read_wav(path):
    with wave.open(path, "rb") as w:
        assert w.getframerate() == 16000 and w.getnchannels() == 1 and w.getsampwidth() == 2, path
        return w.readframes(w.getnframes())

def pcm_to_wav(pcm, rate=22050):
    b = io.BytesIO()
    with wave.open(b, "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm)
    return b.getvalue()

async def describe(host, port, timeout=10):
    t0 = time.perf_counter()
    async with AsyncTcpClient(host, port) as c:
        await c.write_event(Describe().event())
        while True:
            ev = await asyncio.wait_for(c.read_event(), timeout)
            if ev is None: raise RuntimeError("closed")
            if Info.is_type(ev.type): return Info.from_event(ev), time.perf_counter() - t0

async def tts(host, port, text, voice="en_US-lessac-medium", timeout=120):
    """Returns dict: t_first_audio (s after request), t_done, pcm, rate."""
    async with AsyncTcpClient(host, port) as c:
        t0 = time.perf_counter()
        await c.write_event(Synthesize(text=text, voice=SynthesizeVoice(name=voice)).event())
        pcm = b""; first = None; rate = 22050
        while True:
            ev = await asyncio.wait_for(c.read_event(), timeout)
            if ev is None: break
            if AudioStart.is_type(ev.type): rate = AudioStart.from_event(ev).rate
            elif AudioChunk.is_type(ev.type):
                if first is None: first = time.perf_counter() - t0
                pcm += AudioChunk.from_event(ev).audio
            elif AudioStop.is_type(ev.type): break
        return dict(t_first_audio=first, t_done=time.perf_counter() - t0, pcm=pcm, rate=rate)

async def stream(c, pcm, realtime, chunk=1600, rate=16000):
    """Send AudioStart + chunks (10 samples-per-ms pacing if realtime) + AudioStop."""
    await c.write_event(AudioStart(rate=rate, width=2, channels=1).event())
    step = chunk * 2; t0 = time.perf_counter(); sent = 0
    for i in range(0, len(pcm), step):
        await c.write_event(AudioChunk(rate=rate, width=2, channels=1, audio=pcm[i:i+step]).event())
        sent += chunk
        if realtime:
            d = t0 + sent / rate - time.perf_counter()
            if d > 0: await asyncio.sleep(d)
    await c.write_event(AudioStop().event())

async def wake(host, port, pcm, names, realtime=False, lead_s=2.0, tail_s=1.5, timeout=60):
    """Stream pcm (16 kHz mono s16) with lead_s of silence in front and tail_s behind.
    Returns list of (name, detection_time_in_stream_s, wall_s_after_end_of_audio) and the wall time."""
    pcm = b"\0\0" * int(16000 * lead_s) + pcm + b"\0\0" * int(16000 * tail_s)
    dets = []
    async with AsyncTcpClient(host, port) as c:
        await c.write_event(Detect(names=names).event())
        t0 = time.perf_counter()
        async def reader():
            while True:
                ev = await c.read_event()
                if ev is None: return
                if Detection.is_type(ev.type):
                    d = Detection.from_event(ev); dets.append((d.name, (d.timestamp or 0) / 1000.0, time.perf_counter() - t0))
                elif NotDetected.is_type(ev.type): return
        rt = asyncio.create_task(reader())
        await stream(c, pcm, realtime)
        t_end = time.perf_counter() - t0
        try: await asyncio.wait_for(rt, 1.5)   # the server sends NotDetected only when nothing fired
        except asyncio.TimeoutError: rt.cancel()
    return dets, t_end, time.perf_counter() - t0

async def asr(host, port, pcm, timeout=120):
    """Returns (text, seconds from AudioStop sent to Transcript, total seconds)."""
    async with AsyncTcpClient(host, port) as c:
        await c.write_event(Transcribe().event())
        t0 = time.perf_counter()
        await stream(c, pcm, False)
        t_sent = time.perf_counter() - t0
        while True:
            ev = await asyncio.wait_for(c.read_event(), timeout)
            if ev is None: raise RuntimeError("closed")
            if Transcript.is_type(ev.type):
                t = time.perf_counter() - t0
                return Transcript.from_event(ev).text, t - t_sent, t

async def wake_stream(host, port, pcm, names, idle_s=8.0, realtime=True):
    """One connection, audio paced at real time, then read Detection events until nothing arrives for idle_s. Chunks carry their audio time so the server stamps
    each Detection with it. Returns [(name, audio_time_s)]."""
    dets = []
    async with AsyncTcpClient(host, port) as c:
        await c.write_event(Detect(names=names).event())
        await c.write_event(AudioStart(rate=16000, width=2, channels=1).event())
        step = 3200; t0 = time.perf_counter()
        for i in range(0, len(pcm), step):
            await c.write_event(AudioChunk(rate=16000, width=2, channels=1, audio=pcm[i:i+step], timestamp=int(i / 32)).event())
            if realtime:   # the server's refractory time runs on its own clock, so the stream must run at the speed of speech
                d = t0 + (i + step) / 32000 - time.perf_counter()
                if d > 0: await asyncio.sleep(d)
        await c.write_event(AudioStop().event())
        while True:
            try: ev = await asyncio.wait_for(c.read_event(), idle_s)
            except asyncio.TimeoutError: break
            if ev is None: break
            if Detection.is_type(ev.type):
                d = Detection.from_event(ev); dets.append((d.name, (d.timestamp or 0) / 1000.0))
            elif NotDetected.is_type(ev.type): break
    return dets
