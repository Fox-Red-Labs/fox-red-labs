l = [3, 1, 2]
l.append(7)
print(len(l))
print(l[0])
print(l[-1])
s = 0
for x in l:
    s += x
print(s)
l.append(10)
print(l)
print(l.pop())
d = {"a": 1, "b": 2}
print(d["b"])
print(len(d))
t = (1, 2, 3)
print(t[2])
