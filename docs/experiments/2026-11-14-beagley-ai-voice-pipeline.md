<!-- experiment
id: E354
board: BeagleY-AI
date: 2026-11-14
status: works
reached: run
line: Wake word, speech to text and text to speech run as Home Assistant's Wyoming containers on the BeagleY-AI's Arm cores; a recorded "Hey Sparky, what time is it" came back as a spoken answer 5.2 s after the question ended (median of 12 runs); the wake word model caught 48 of 48 clips and false-triggered on 5 of 95 near-misses
stop: a real microphone and speaker; the wake word model's false triggers on real room audio
-->
# Can the BeagleY-AI run a fully local voice assistant with the projects Home Assistant's voice stack uses?

Terms: [docs/vocab.md](../vocab.md), [BeagleY-AI FAQ](../../beagley-ai/FAQ.md). **Wyoming** is the small network protocol Home Assistant uses to talk to speech services. **Wake word** is the phrase that starts listening ("Hey Sparky" here). 1 kB = 1,024 bytes.

**Short answer.** Yes, from recorded audio: a "Hey Sparky, what time is it" clip woke the wake word service, Whisper turned the rest into text, a canned answer went to Piper, and the spoken answer started 5.2 s after the question ended (median of 12 runs, range 5.0 to 5.7 s). Speech to text is the slow stage at about 4 s. The wake word model is ours and false-triggers too often to leave on in a house. No microphone or speaker was tried.

**Question.** A Home Assistant user wants voice control with nothing sent to a cloud service. Piper (speech), openWakeWord (wake word) and Whisper (speech to text) are the stack's local pieces. Do they run on a BeagleY-AI, how fast, and does each answer Home Assistant's Wyoming protocol?

**Vendor position.** Piper's original repository (`rhasspy/piper`) was archived on 2025-08-26; its successor is `OHF-Voice/piper1-gpl` (GPL-3.0, pushed 2026-11-13). The Wyoming wrappers `OHF-Voice/wyoming-piper` and `OHF-Voice/wyoming-faster-whisper` are current, and `rhasspy/wyoming-openwakeword` was last pushed 2025-10-30. All three Docker Hub images (`rhasspy/wyoming-piper`, `rhasspy/wyoming-whisper`, `rhasspy/wyoming-openwakeword`) have arm64 builds (read 2026-11-14).

**What we tried.** One BeagleY-AI 4 GB, Edge AI image 11.00.00.08, shared with other timed jobs, so every run held the board's lock with the voice containers otherwise idle. Test audio is macOS `say` voices converted to 16 kHz mono; the board has no microphone.

1. Piper `en_US-lessac-medium`: three sentence lengths, three runs, in the container and through the Wyoming port.
2. A "Hey Sparky" openWakeWord model. openWakeWord ships no such model, so we trained one on a Mac mini from clips already generated for the microWakeWord port, with hard negatives from openWakeWord's ACAV100M feature set.
3. Hits and false triggers on 48 "Hey Sparky" clips (16 voices not used in training, 3 speeds), 95 near-miss clips and 2.8 min of other speech; CPU for 1, 2 and 4 real-time streams.
4. Whisper tiny int8 (faster-whisper) on 12 clips of speech and the 5 end-to-end clips.
5. A describe event to each service from the Mac, then the full chain on 5 clips, 3 passes each.

**How far it got.** Run. The three services answered describe (Piper 120 ms, wake word 201 ms, Whisper 17 ms; `beagley-ai/voice-assistant/logs/describe-2026-11-14.log`) and the chain ran end to end. Verified only against recorded synthetic audio.

| Number | Value | Row |
|---|---|---|
| Wake word hits | 48 of 48 clips | `linux_wake_hit_pct`, `oww-hey_sparky-synthetic-voices-thr0.5` |
| Wake word false triggers | 5 of 95 near-miss clips; 0 in 2.8 min of other speech | `linux_wake_false_triggers`, `oww-hey_sparky-near-miss-95-thr0.5` |
| Wake word CPU, one stream | 13.7 percent of the board (0.55 core) | `linux_wake_cpu_pct`, `oww-hey_sparky-1stream` |
| Speech to text, 2 s question | 4.06 s after the question ends | `linux_asr_rtf`, `faster-whisper-tiny-int8-wyoming-2s-command` |
| Speech to text, 9 to 13 s | 0.60 x real time | `linux_asr_rtf`, `faster-whisper-tiny-int8-wyoming-speech` |
| Piper first audio, 5 / 16 / 41 words | 1.08 / 3.22 / 4.54 s | `linux_tts_first_audio_s` |
| Piper speed, 5 / 16 / 41 words | 0.84 / 0.72 / 0.70 x real time | `linux_tts_rtf` |
| Question end to first answer audio | 5.2 s | `linux_voice_e2e_s`, `oww-whisper-tiny-piper-lessac` |

Expected against measured: we expected Piper medium at about real time on four A53 cores (measured 0.70 to 0.84), Whisper tiny at about the 0.35 to 0.9 x real time of whisper.cpp (measured 0.60 on long speech, but a 4 s floor on short questions, which we had not expected; the cause was not isolated), and a wake word model near the published models' hit rate (48 of 48 on synthetic voices, which is the easy case).

**The line.** Three things limit it. Whisper's 4 s floor sets the answer delay. The wake word model false-triggered on "Hey sporty" and similar, and on openWakeWord's 10.7-hour validation set fires 21.7 times an hour at 0.5 and 10.8 at 0.9. And the wake word server uses one core: one stream fits (0.55 core), two saturate it and the server falls behind.

**Next moves.** Record real "Hey Sparky" speech on a microphone and retrain with it; try a whisper.cpp-based Wyoming server (our earlier whisper.cpp server did 0.35 x real time on an 11 s clip); plug in a microphone and speaker on a Mac and drive the same services from Home Assistant's Assist.

**Limits.** One board, synthetic voices only, one wake word model trained once. The word error rate (1.0 percent, 5 of 480 words) is for clean synthetic speech. One lag measurement after model load (0.04 to 0.06 s) rests on 2 detections. Containers removed after the runs; the images and 110 MB of voice and model files stay on the board.

**Errors met.**

| What you see | Cause | Fix |
|---|---|---|
| Hits on every other clip when audio is sent faster than real time | The wake word server's 2 s refractory time runs on its own clock | Stream at real time |
| No detection on clips sent at once | Models load after the connection opens; the server stops at the end of audio | Pace the audio, add 1.5 s of silence |
| Misses at `--threshold 0.9` | Server scores run below the offline check | Use 0.5 |
| First Piper run 1.3 x real time | Other containers were starting | Rerun alone |

Everything (scripts, logs, model, checksums): `beagley-ai/voice-assistant/README.md`.

**Effort.** About 6 hours of elapsed time, most of it waiting for the board's lock.

**Verdict.** The stack runs and is Home Assistant compatible; the delay is acceptable for a question and answer, and too long for a quick command. The wake word model is a working start, not a finished one.
