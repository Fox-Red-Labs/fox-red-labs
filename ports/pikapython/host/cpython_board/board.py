"""CPython stand-in for the board module, used only to get the reference output of the GPIO test.
The LED pad PA0 is active low: led(1) drives it low, so pin(0) reads 0."""
_level = [1]
def led(on):
    _level[0] = 0 if on else 1
def pin(n):
    return _level[0] if n == 0 else 1
def millis():
    import time
    return int(time.time() * 1000)
