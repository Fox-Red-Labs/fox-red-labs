"""pytest setup for tools/tests.

Eight tests are scripts: they run their checks at import time and end in sys.exit(), so pytest cannot import them.
conftest keeps pytest from importing them and test_script_tests.py runs each one as `python3 <file>` instead.
"""
import os
import shutil
from pathlib import Path
import uuid

import pytest

SCRIPT_TESTS = [
    "test_hooks_security.py",
    "test_motor_plots.py",
    "test_power_agree.py",
    "test_power_loop.py",
    "test_power_pwl.py",
    "test_power_verdict.py",
    "test_power_loss.py",
    "test_power_stage.py",
]
collect_ignore = list(SCRIPT_TESTS)


# No test reaches this computer's probes or hub ports, in this process or a child: fixed here, before any test imports.
_FIX = Path(__file__).resolve().parent / "fixtures" / "frl"
os.environ["FRL_XDSDFU"] = os.environ["XDSDFU"] = str(_FIX / "fake_xdsdfu.py")   # lists only FAKE_PROBES, so none
os.environ["FRL_USB_LIST"] = "off"
os.environ.pop("FAKE_PROBES", None)
if shutil.which("uhubctl"):   # where a real one is installed, a fake that does nothing stands first on PATH
    os.environ["PATH"] = str(_FIX / "no-hub") + os.pathsep + os.environ["PATH"]
@pytest.fixture(scope="session")
def _frl_homes(tmp_path_factory):
    return tmp_path_factory.mktemp("frl-homes")


@pytest.fixture(autouse=True)
def isolated_bench(monkeypatch, _frl_homes):
    """No test shares a probe lock with a live bench run (locks live under FRL_HOME) or sees the real probes."""
    monkeypatch.setenv("FRL_HOME", str(_frl_homes / uuid.uuid4().hex))
    monkeypatch.setenv("FRL_USB_LIST", "off")
