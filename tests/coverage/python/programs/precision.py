# Covers: Constant Pow LShift RShift Mult FloorDiv Mod
n = (1 << 80) + 3
print(2**100, n, n >> 68, 123456789123456789 * 123456789)
print(-n // 13, -n % 13)
