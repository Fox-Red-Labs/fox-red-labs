#!/bin/bash
# On the BeagleY-AI: make a 1080p30 H.264 test clip with real motion, encoded by the Wave5 hardware encoder (GStreamer, not ffmpeg:
# see beagley-ai/FAQ.md). Source: ~/camclips/hp_sample.mp4 (1280x720, 30 fps, 10 Mbit/s, 13.6 s), decoded, scaled up to 1920x1080
# in software and re-encoded at 8 Mbit/s, a keyframe every second.
# Tried first and dropped: videotestsrc "ball" (92 kbit/s, too easy to mean anything) and "snow" (259 Mbit/s, bitrate control ignored).
set -e
gst-launch-1.0 -q filesrc location=${1:-$HOME/camclips/hp_sample.mp4} ! qtdemux ! h264parse ! v4l2h264dec ! videoconvert ! videoscale ! \
  video/x-raw,width=1920,height=1080,format=NV12 ! \
  v4l2h264enc extra-controls="controls,video_bitrate=8000000,h264_i_frame_period=30" ! \
  video/x-h264,profile=high ! h264parse ! mp4mux ! filesink location=${2:-clip1080p30.mp4}
