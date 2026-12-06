class Counter:
    def __init__(self, start):
        self.n = start

    def inc(self):
        self.n += 1
        return self.n

    def get(self):
        return self.n


c = Counter(10)
c.inc()
c.inc()
print(c.get())
