import foreign
from foreign import scaled
from ziran.time.sky import sunLongitude

assert foreign.scaled(4, 0.25) == 1
assert scaled(1.5, 3) == 4.5
assert scaled is foreign.scaled
assert foreign.unit == 1
boxed = float(7)
assert foreign.selectValue(boxed, 0.5) is boxed
assert foreign.identity(boxed) is boxed
assert 89.99 < sunLongitude(20240620, 20.85) < 90.01
print('PASS Python typed imports')
