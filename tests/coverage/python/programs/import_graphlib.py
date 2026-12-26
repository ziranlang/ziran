# Covers: stdlib.graphlib
# Calls: stdlib.graphlib.TopologicalSorter.static_order
from graphlib import TopologicalSorter

sorter = TopologicalSorter({'link': ['compile', 'assets'], 'compile': ['source']})
sorter.add('check', 'link', 'link')
sorter.add('compile', 'source')
sorter.add('docs')
sorter.prepare()
while sorter.is_active():
    batch = sorter.get_ready()
    print(batch, sorter.get_ready(), bool(sorter))
    sorter.done(*batch)
print(bool(sorter), sorter.get_ready())
plan = TopologicalSorter({('test', 1): [('build', 1)]})
plan.add(('run', 1), ('test', 1))
print(list(plan.static_order()))
