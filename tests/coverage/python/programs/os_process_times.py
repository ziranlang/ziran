# Covers: stdlib.os.times
import os
import posix

before = os.times()
after = posix.times()
print(type(before) is os.times_result, type(after) is posix.times_result, before is after)
print(tuple(after) == (after.user, after.system, after.children_user, after.children_system, after.elapsed))
print(all(type(x) is float and x >= 0 for x in before), after.elapsed > 0)
print(all(x <= y for x, y in zip(before, after)))
ticks = os.sysconf('SC_CLK_TCK')
print(all(abs(x * ticks - round(x * ticks)) < 0.0001 for x in after))
for query in (os.times, posix.times):
    for args, kwargs in [((1, 2), {}), ((), {'unit': 's'})]:
        try:
            query(*args, **kwargs)
        except TypeError as exc:
            print(str(exc))
