"""Display outputs: moved to ../common/display.py on 2026-11-15 (shared by every camera game)."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from common.display import *  # noqa: E402,F401,F403
