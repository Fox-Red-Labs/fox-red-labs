"""Loaded by Python at start when this folder is on PYTHONPATH.

gpiozero asks /proc for a Raspberry Pi board revision and refuses to start without
one. Report a Pi 4B (revision c03111, whose 40-pin header numbering is the one the
BeagleY-AI header follows), so unchanged gpiozero scripts start. The pin factory
underneath is the shimmed RPi.GPIO (RPi/GPIO/__init__.py in this folder).
"""
import importlib.abc
import importlib.util
import os
import sys

_REV = 0xC03111
os.environ.setdefault("GPIOZERO_PIN_FACTORY", "rpigpio")


class _Patch(importlib.abc.MetaPathFinder):
    def find_spec(self, name, path, target=None):
        if name != "gpiozero.pins.local":
            return None
        sys.meta_path.remove(self)
        try:
            spec = importlib.util.find_spec(name)
        finally:
            sys.meta_path.insert(0, self)
        if spec is None or spec.loader is None:
            return spec
        orig = spec.loader.exec_module

        def exec_module(module, _orig=orig):
            _orig(module)
            module.get_pi_revision = lambda: _REV

        spec.loader.exec_module = exec_module
        return spec


sys.meta_path.insert(0, _Patch())
