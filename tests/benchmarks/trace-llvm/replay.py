"""Late guard exits must replay exactly one final append and carried update."""
def transform(source):
    result = []
    for value in source:
        if value % 3:
            result.append(value * 2)
    return result

source = list(range(22000)) + [1.5, -0.0, -1.5] + list(range(22000, 41000))
# Exercise this exact replay site repeatedly while asynchronous compilation
# proceeds; no wait, separate warm-up loop, or unrelated native site is used.
for repeat in range(32):
    values = transform(source)
# Integral floats use different default reprs in the two runtimes. Assert the
# original numeric results before printing their explicit integral form.
print(sum(values) == 1120639334.0)
print(values[14665:14671] == [43996, 3.0, -3.0, 44000, 44002, 44006])
print(len(values), values[0], values[-1], int(sum(values)))
print([int(value) for value in values[14665:14671]])

def add(source):
    result = 0
    for value in source:
        result += value
    return result

# The exact integer boundary forces wide accumulation and replay handling.
source = [4503599627370495] * 18000 + [-4503599627370495] * 18000 + [19]
print(add(source))
# A changing element type fails a warmed numeric iterator guard.
source = list(range(18000)) + ['late'] + list(range(18000, 24000))
result = []
for value in source:
    result.append(value * 2)
print(len(result), result[17999], result[18000], result[18001], result[-1])
