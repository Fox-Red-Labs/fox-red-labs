#!/usr/bin/env bash
# Test audio for the voice-pipeline bench, made with macOS `say` (synthetic voices, no recordings of people).
# 16 kHz mono 16-bit WAV. Voices are the ones kept out of the wake word model's training clips.
#   bash make_clips.sh [OUT]       default OUT=audio
set -eu
OUT=${1:-audio}; mkdir -p "$OUT/pos_hey_sparky" "$OUT/near_miss" "$OUT/speech" "$OUT/e2e"
VOICES="Albert Daniel Fred Junior Karen Kathy Moira Ralph Rishi Samantha Tessa Eddy Flo Reed Sandy Shelley"
wav() { ffmpeg -v error -y -i "$1" -ar 16000 -ac 1 -c:a pcm_s16le "$2"; rm -f "$1"; }
say_clip() { local t; t=$(mktemp -t voice).aiff; say -v "$1" -r "$2" -o "$t" "$3" && wav "$t" "$4"; }
for v in $VOICES; do for r in 150 180 210; do say_clip "$v" "$r" "Hey Sparky" "$OUT/pos_hey_sparky/${v// /_}_$r.wav"; done; done
i=0; while IFS= read -r p; do for v in Daniel Karen Samantha Ralph Moira; do i=$((i+1))
  say_clip "$v" 180 "$p" "$OUT/near_miss/$(printf %03d $i).wav"; done; done <<'LIST'
Hey spike
Hey sport
Hey party
Sparkling
Hey Barkley
Hey sparrow
Hey sporty
Parky
Hey spy
Hey Mark
Hey Sparkle
Hey Starkey
Hey sparks
Hey Jarvis
Okay Nabu
Hey Google
Hey Siri
What time is it
Turn on the kitchen light
LIST
# Other speech: 4 passages of project prose, 3 voices, each file under 1 MB (under 30 s).
python3 - "$OUT" <<'PY'
import subprocess,sys,os,tempfile
out=sys.argv[1]
passages=[
"The board has four Cortex A53 cores and two C7x accelerators. We measured the speech model on the Arm cores because the accelerator cannot run it. A run takes a few seconds for eleven seconds of speech.",
"Every number in this notebook is a row in a table with its method beside it. When a test could not run, the row says so. A reader should be able to repeat any measurement with the same cable, the same card and the same image.",
"The thermostat reads the temperature every ten seconds and sends it to the hub. If the hub does not answer, it keeps the last schedule. The display shows the set point in large digits and the room temperature in small ones.",
"Please turn off the living room lights at ten. Remind me to water the plants tomorrow morning. What is the weather going to be like on Saturday, and should I bring a jacket to the game?"]
for pi,t in enumerate(passages):
  for v,r in (("Daniel",170),("Samantha",180),("Karen",190)):
    a=tempfile.mktemp(suffix=".aiff"); w=f"{out}/speech/p{pi}_{v}.wav"
    subprocess.run(["say","-v",v,"-r",str(r),"-o",a,t],check=True)
    subprocess.run(["ffmpeg","-v","error","-y","-i",a,"-ar","16000","-ac","1","-c:a","pcm_s16le",w],check=True); os.remove(a)
PY
# End-to-end utterances: wake word, a pause, then the question.
for v in Samantha Daniel Karen; do say_clip "$v" 175 "Hey Sparky, what time is it" "$OUT/e2e/${v}_what_time.wav"; done
say_clip Samantha 175 "Hey Sparky, turn on the kitchen light" "$OUT/e2e/Samantha_kitchen_light.wav"
say_clip Samantha 175 "What time is it" "$OUT/e2e/Samantha_no_wake.wav"
