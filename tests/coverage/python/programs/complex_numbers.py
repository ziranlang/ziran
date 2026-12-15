# Covers: builtin.complex
print(complex(2, 3) * (1 - 2j))
a = 3 + 4j
print(a, a.conjugate(), abs(a) == 5, a / (2 - 1j), -a)
print(complex('2.5-4j'), 2j * 3j)
