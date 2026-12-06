import board


def add(a, b):
    return a + b


t0 = board.millis()
i = 0
while i < 10000:
    i += 1
t1 = board.millis()
print(i)
print("T:loop10000_ms", t1 - t0)
t0 = board.millis()
r = 0
for j in range(1000):
    r = add(r, j)
t1 = board.millis()
print(r)
print("T:call1000_ms", t1 - t0)
t0 = board.millis()
s = 0
for j in range(10000):
    s += j
t1 = board.millis()
print(s)
print("T:range10000_ms", t1 - t0)
