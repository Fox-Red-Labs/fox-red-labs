"""Pose source: moved to ../common/pose.py on 2026-11-15 (shared by every camera game). This name stays so play.py and the tests work unchanged."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from common.pose import *  # noqa: E402,F401,F403
from common.pose import decode, hands_from_people, letterbox_corner, make_worker, MODEL_NAME  # noqa: E402,F401
