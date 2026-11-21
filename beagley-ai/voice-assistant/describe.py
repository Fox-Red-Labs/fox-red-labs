"""Ask each Wyoming service on the board for its Info (describe event).  python describe.py <board host>"""
import sys, asyncio, wy
host = sys.argv[1]
for name, port in (("piper", 10200), ("openwakeword", 10400), ("whisper", 10300)):
    try:
        info, t = asyncio.run(wy.describe(host, port))
    except Exception as e:
        print(f"{name}:{port} FAILED {e!r}"); continue
    print(f"{name}:{port} describe answered in {t*1000:.0f} ms")
    for k in ("asr", "tts", "wake", "handle", "intent", "mic", "snd"):
        for p in getattr(info, k) or []:
            ms = getattr(p, "models", None) or getattr(p, "voices", None) or []
            print(f"  {k}: {p.name} {getattr(getattr(p,'version',None),'__str__',lambda:'')() if False else (p.version or '')}; {len(ms)} models; first: {[m.name for m in ms[:6]]}")
