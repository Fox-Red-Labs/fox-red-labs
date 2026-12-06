from PikaObj import *

def int(arg: any, *base) -> any: ...

def bool(arg: any) -> bool: ...

def float(arg: any) -> float: ...

def str(arg: any) -> str: ...

def iter(arg: any) -> any: ...

def range(*ax) -> any: ...

def print(*val, **ops): ...

def __setitem__(obj: any, key: any, val: any) -> any: ...

def __getitem__(obj: any, key: any) -> any: ...

def type(arg: any) -> any: ...

def isinstance(object: any, classinfo: any) -> bool: ...

def len(arg: any) -> int: ...

def list(*val) -> any: ...

def dict(*val) -> any: ...

def tuple(*val) -> any: ...

def hex(val: int) -> str: ...

def ord(val: str) -> int: ...

def chr(val: int) -> str: ...

def abs(val: any) -> any: ...

def max(*val) -> any: ...

def min(*val) -> any: ...

class RangeObj:
    def __next__(self) -> any: ...

class StringObj:
    def __next__(self) -> any: ...

class object:
    pass

class BaseException:
    pass

class Exception(BaseException):
    pass

class Exception(BaseException):
    pass

class StopIteration(Exception):
    pass

class ZeroDivisionError(Exception):
    pass

class IndexError(Exception):
    pass

class KeyError(Exception):
    pass

class MemoryError(Exception):
    pass

class TypeError(Exception):
    pass

class ValueError(Exception):
    pass
