#!/bin/sh
# Simon Says Poses on the TV: pose on the C7x from the USB camera (found by itself), drawn at 960x540 and scaled to the TV by the display hardware (GStreamer kmssink), host side.
# The menu frees the screen before it starts this. No camera: a "Plug in the camera" screen; any button leaves (exit 3).
# Stops after 15 minutes so it cannot be left on. Extra options: CAMGAMES_ARGS (see python3 play.py --help).
cd "$(dirname "$0")" || exit 1
export POSE_MODEL=/opt/model_zoo/ONR-KD-7060-human-pose-yolox-s-640x640
exec timeout 900 python3 play.py --pose tidl --cam auto --display gst --size 960x540 ${CAMGAMES_ARGS}
