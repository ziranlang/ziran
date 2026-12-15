# Covers: stdlib.graphlib
from graphlib import TopologicalSorter

s = TopologicalSorter({'end': ['task']})
for f in (s.is_active, s.get_ready, s.done):
    try:
        f()
    except ValueError as e:
        print(str(e))
s.prepare()
for f in (s.prepare, lambda: s.add('late'), lambda: s.done('unknown'), lambda: s.done('end'), lambda: s.done('task')):
    try:
        f()
    except ValueError as e:
        print(str(e))
print(s.get_ready())
s.done('task')
try:
    s.done('task')
except ValueError as e:
    print(str(e))
print(s.get_ready())
s.done('end')
print(s.is_active())
