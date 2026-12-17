# Covers: BinOp UnaryOp Constant Add Sub Mult Div Mod Pow FloorDiv UAdd USub Invert LShift RShift BitOr BitXor BitAnd
print(2 + 5, 3 - 6, 7 * 11, 7 / 2, -11 % 4, 11 % -4, 3 ** 4, -11 // 4)
print(+7, -8, ~4, 3 << 4, -15 >> 2, 4 | 2, 7 ^ 6, 13 & 6)
z, n = [0, -3]
print(-z, z * n, n * z, z // n, divmod(z, n), ~(z * n), ~(z // n), -(z * n), int(-0.0), -0.0, z * -1.0)
big = [3 ** 70, -(5 ** 60), (1 << 64) - 1, -(1 << 128), (1 << 320) + 7, -((1 << 384) - 5)]
print([abs(v) for v in big], [-v for v in big], [~v for v in big], abs(-0.0), -(0.0), abs(-2.5))
total = 0
for i in range(40):
    total = ~(-(total + big[i % 6] * i) // 3) + abs(z * n)
print(total)
for f in (lambda: 1 // 0, lambda: 1 % 0, lambda: divmod(1, 0), lambda: 1 / 0, lambda: 1.0 // 0,
          lambda: 1.0 % 0, lambda: divmod(1.0, 0), lambda: 1.0 / 0, lambda: 1 % 0.0,
          lambda: big[0] // 0, lambda: big[1] % 0, lambda: 0 ** -1, lambda: 0.0 ** -1):
    try:
        f()
    except ZeroDivisionError as e:
        print(e)
