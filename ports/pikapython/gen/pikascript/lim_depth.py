def d(n):
    if n == 0:
        return 0
    return 1 + d(n - 1)


print(d(1))
print(d(2))
print(d(3))
print(d(4))
print(d(5))
print(d(6))
print(d(8))
print(d(10))
