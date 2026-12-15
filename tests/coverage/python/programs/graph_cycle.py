# Covers: stdlib.graphlib
import graphlib

sorter = graphlib.TopologicalSorter({'a': ['b'], 'b': ['c'], 'c': ['a'], 'd': [], 'e': ['d']})
try:
    sorter.prepare()
except graphlib.CycleError as error:
    print(type(error).__name__, isinstance(error, ValueError), error.args, str(error))
while sorter:
    batch = sorter.get_ready()
    print(batch)
    sorter.done(*batch)
try:
    print(list(graphlib.TopologicalSorter({1: [1]}).static_order()))
except ValueError as error:
    print(type(error).__name__, error.args[1])
