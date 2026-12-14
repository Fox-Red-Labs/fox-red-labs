# Can the BeagleY-AI run a fully local voice assistant: wake word, speech to text, text to speech?

Terms: [docs/vocab.md](../../docs/vocab.md). **Wyoming** is the network protocol Home Assistant uses to reach speech services.

Yes, on the four Arm cores, and it answers a short question about 5 seconds after you stop talking. A "Hey Sparky" wake word model (openWakeWord) caught 48 of 48 test clips, Whisper tiny turned the question into text in about 4 s (4.0 to 5.5 s, median 4.4 s), and Piper spoke the answer starting 1.1 s later. All three run as the Wyoming containers Home Assistant uses, and each answered a describe request from a Mac (`logs/describe-2026-11-14.log`). The slow part is speech to text: Whisper's fixed cost is about 4 s even for a 2 s question. The wake word model is ours and is not yet good enough to leave listening in a house (see Limits). Checked 2026-11-14 on one BeagleY-AI 4 GB, BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33. Nothing here uses the C7x accelerator. Every number: the logs in `logs/` and `data/results/beagley-ai.csv`.

## What was measured

| Stage | Result | Conditions |
|---|---|---|
| Wake word, hits | 48 of 48 "Hey Sparky" clips | 16 macOS voices at 3 speeds, none of them in the training clips; real-time stream; threshold 0.5 |
| Wake word, false triggers | 5 of 95 near-miss clips ("Hey sporty" 3, "Hey Starkey", "Hey sparks"); 0 in 2.8 min of other speech | same stream; the model's own validation set gives 21.7 false triggers an hour at 0.5 (10.8 at 0.9) |
| Wake word, load | 0.55 of one core for one stream (13.7 percent of the board); two streams reach 0.98 core and the server falls behind | wyoming-openwakeword container, 30 s of real-time audio |
| Speech to text | 4.0 to 5.5 s after the end of a 0.8 to 2.3 s question (median 4.4 s, 5 clips in `logs/whisper-wyoming-2026-11-14.log`); 0.60 x real time (median) on 9 to 13 s of speech | wyoming-whisper container, faster-whisper tiny int8, 4 threads, English |
| Text to speech, 5 words | first audio 1.08 s, 0.84 x real time | Piper `en_US-lessac-medium`, median of 3, inside the container |
| Text to speech, 16 words | first audio 3.22 s, 0.72 x real time | same |
| Text to speech, 41 words, 2 sentences | first audio 4.54 s (first sentence), done 8.50 s, 0.70 x real time | same |
| Whole chain, end of question to first answer audio | median 5.2 s (5.0 to 5.7), 12 runs | speech to text 4.1 s plus Piper first audio 1.1 s |
| Memory | Piper 438 MiB, Whisper 173 MiB, wake word 44 MiB under one stream; images 544 MB, 1.25 GB and 272 MB | `docker stats` after the runs; `logs/containers-idle-2026-11-14.log` |

Piper through the Wyoming port, seen from the Mac over Ethernet, matches the in-container numbers (0.96 s, 3.28 s, 4.38 s to first audio; `logs/piper-wyoming-2026-11-14.log`).

## Run it

You need Docker on the board, and on the Mac `ffmpeg` (`brew install ffmpeg`) and Python 3 with `pip install wyoming`. No microphone is used: the Mac plays recorded voices to the board over the network.

On the board (Docker is on the image; the three images are on Docker Hub for arm64):

```bash
mkdir -p /root/voice/piper-data /root/voice/oww-custom /root/voice/whisper-data
docker run -d --name voice-piper -p 10200:10200 -v /root/voice/piper-data:/data rhasspy/wyoming-piper --voice en_US-lessac-medium
docker run -d --name voice-whisper -p 10300:10300 -v /root/voice/whisper-data:/data rhasspy/wyoming-whisper --model tiny-int8 --language en
# copy hey_sparky.tflite from this folder to /root/voice/oww-custom first
docker run -d --name voice-oww -p 10400:10400 -v /root/voice/oww-custom:/custom rhasspy/wyoming-openwakeword --custom-model-dir /custom --threshold 0.5
```

On the Mac (`pip install wyoming`):

```bash
python3 describe.py <board address>            # each service answers a describe event
bash make_clips.sh audio                        # test audio with macOS say, needs ffmpeg
python3 voice_suite.py e2e <board address> hey_sparky
```

Home Assistant adds each service as a Wyoming integration at `<board address>` and ports 10200, 10300 and 10400.

## The wake word model

`hey_sparky.tflite` (409 kB, SHA-256 `0fa17768ef088b2774e822d23e9703da802e2dd13b8ddbea6cab1695011985e8`) is a small dense classifier on openWakeWord's own embedding frames, trained on a Mac mini in under an hour with `train/train_hey_sparky.py`. openWakeWord's published notebook was not run as is: it needs a GPU-sized synthetic-data job, so this reuses the "hey sparky" and other-phrase clips already generated for `ports/microwakeword/` (Piper voices plus macOS voices outside the test set), adds room impulse responses and background noise, and mines hard negatives from openWakeWord's 2,000-hour ACAV100M feature file (17 GB, `davidscripka/openwakeword_features` on Hugging Face; not stored here). Training log: `logs/oww-training-2026-11-14.log`. An offline check with the TFLite file alone (`train/score_clips.py`, `logs/offline-score-2026-11-14.log`) gives 47 of 48 hits at 0.9. Same terms as `ports/microwakeword/models/LICENSE`: personal use; the licenses of some training sources are unchecked.

## Method

- Test audio: macOS `say`, 16 kHz mono, made by `make_clips.sh`. 48 "Hey Sparky" clips (16 voices, 3 speeds), 95 near-miss clips (19 phrases, 5 voices), 12 clips of other speech (4 passages, 3 voices, 2.8 min with gaps), 5 end-to-end clips. The voices are the ones kept out of the model's training clips. Audio is about 8.6 MB and not committed in this form; rebuild with the script.
- Wake word hit test: one long real-time stream per set, 2.2 s of silence after each clip. A hit is a Detection event between the start of a clip and 0.6 s after its end. `voice_suite.py wake`.
- Load: cgroup `cpu.stat` of the container read before and after 30 s of real-time speech. `voice_suite.py load`.
- Speech to text: `voice_suite.py asr`, time from the last audio chunk sent to the transcript. The first request loads the model and is not counted.
- Text to speech: `piper_bench.py` inside the container (Piper's own timing, first audio chunk), and `voice_suite.py tts` through the Wyoming port. One warm-up sentence, then 3 runs per length, median.
- End to end: `voice_suite.py e2e`. Each clip is streamed in real time; on a Detection the audio after the wake word goes to Whisper; the text is matched to a canned answer ("It is half past three.") and sent to Piper; the answer is saved as a WAV in `out/`. Four clips, 3 passes each.
- Every timed run held the board's heavy-work lock (`hold_lock.sh`) and ran with the other containers on the board stopped or idle.

## Limits

- No microphone or speaker was on the board. Everything is synthetic voices played into the network, so real rooms, real speakers and echo are untested. Accuracy on people is unknown. Next step: a USB microphone and speaker on the board and a run with real voices; not done.
- The wake word model is weak on false triggers. On openWakeWord's 10.7-hour validation set it fires 21.7 times an hour at 0.5 and 10.8 at 0.9, with 87 and 83 percent recall on held-out synthetic positives. An earlier training round reached 1.6 an hour at 0.9 with 78 percent recall and was not kept. A model left listening in a home needs real recordings and more rounds.
- "Hey sporty" and similar triggered it in the near-miss set.
- The wake word server runs on one core. One stream is fine; two or more saturate it, and after a 4-stream test the container stayed at about 99 percent CPU for minutes while it caught up.
- On a fresh connection the wake word server loads its models first, so the first detection arrives about 2 s late. A connection that stays open avoids it. One run saw detections 0.04 to 0.06 s after the audio (2 of 3; the third took 1.6 s), but it caught only 3 of 10 clips and the cause was not found, so do not rely on that number (`logs/wake-lag-2026-11-14.log`).
- Whisper tiny int8 costs about 4 s however short the question. Beam size 1 made no difference (`logs/whisper-wyoming-beam1-2026-11-14.log`). Our earlier whisper.cpp tiny.en server was faster on an 11 s clip (0.35 x real time, `../whisper/`); a Wyoming wrapper around whisper.cpp was not tried.
- Speech to text accuracy was not scored: the transcripts are in the Whisper logs and read right by eye on the 9 to 13 s passages, but no word error rate was counted or saved.
- The chat model from `../assistant/` was not part of the chain; the answer is canned.

## Errors met

| What you see | Cause | Fix |
|---|---|---|
| `github.com/rhasspy/piper` is read-only | Archived 2025-08-26 | Use `OHF-Voice/piper1-gpl` (Piper 1.8, GPL-3.0) and `OHF-Voice/wyoming-piper`; the Docker Hub image `rhasspy/wyoming-piper` is built from it and has an arm64 build |
| Wake word hits only every other clip when audio is sent faster than real time | The server's 2 s refractory time runs on its own clock, not on audio time | Stream at real time (`wy.wake_stream`) |
| At `--threshold 0.9` the server missed clips (the end-to-end clip made with the macOS voice Daniel, among others) that the offline check scores above 0.9 | Suspected: the server's scores come out lower than the offline check (the cause was not found) | Use 0.5 |
| No detection on a clip sent at once | The server loads its models after the connection opens and stops at the end of audio | Pace the audio and add 1.5 s of silence after the clip |
| First Piper run 1.3 x real time | Whisper and wake word containers were starting at the same time | Rerun alone: 0.70 to 0.84 |

## Questions and fixes

Every row of Errors met, and the main limits (false triggers, the 2 s late first detection, Whisper's 4 s), is also an entry in [../FAQ.md](../FAQ.md), under "Voice assistant".

## Files

| File | What |
|---|---|
| `voice_suite.py`, `wy.py`, `describe.py` | Mac-side Wyoming client and the test runs |
| `piper_bench.py` | Piper timing inside the container |
| `make_clips.sh` | Test audio |
| `hold_lock.sh`, `run_all.sh`, `run_wake.sh` | Lock handling and run order on the shared board |
| `hey_sparky.tflite` | The wake word model |
| `train/` | Training and offline scoring scripts |
| `out/` | The four spoken answers from the end-to-end run |
| `logs/` | Raw output. `logs/superseded/` holds runs with a method fault, kept for the record |
