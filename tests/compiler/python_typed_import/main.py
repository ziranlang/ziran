import foreign
import shapes.area as area
from foreign import scaled
from shapes.area import square
from ziran.time.sky import sunLongitude

assert foreign.scaled(4, 0.25) == 1
assert scaled(1.5, 3) == 4.5
assert scaled is foreign.scaled
assert foreign.unit == 1
boxed = float(7)
# A package receives the plain number, so the float object itself does not return.
assert foreign.selectValue(boxed, 0.5) == boxed
assert foreign.identity(boxed) == boxed
assert 89.99 < sunLongitude(20240620, 20.85) < 90.01
assert square(3) == area.square(3) == 9
print('PASS Python typed imports')
