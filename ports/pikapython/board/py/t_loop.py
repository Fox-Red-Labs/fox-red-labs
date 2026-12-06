total = 0
for i in range(100):
    total += i
print(total)
n = 0
k = 1
while k < 1000:
    k = k * 2
    n += 1
print(n, k)
even = 0
for i in range(1, 50):
    if i % 2 == 0:
        continue
    if i > 40:
        break
    even += i
print(even)
