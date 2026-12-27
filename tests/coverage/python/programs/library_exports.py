# Covers: stdlib.getopt stdlib.graphlib stdlib.copy stdlib.copyreg stdlib.copy.Error stdlib.copyreg.constructor stdlib.graphlib.CycleError
import getopt as options
import graphlib as graphs
import copy as copies
import copyreg as reductions
from getopt import *
from graphlib import *
from copy import *
from copyreg import *

print(options.__all__, graphs.__all__)
print(copies.__all__, reductions.__all__)
print(options.__name__, graphs.__name__, copies.__name__, reductions.__name__)
print(error is GetoptError, Error is copies.Error, constructor is reductions.constructor)
print(getopt(['-v', 'first'], 'v'), gnu_getopt(['first', '-v'], 'v'))
print(list(TopologicalSorter({'b': ['a']}).static_order()), CycleError is graphs.CycleError)
print(copy([1]), deepcopy([[1]]), pickle is reductions.pickle)

print(reductions.constructor(tuple))
try:
    reductions.constructor(37)
except TypeError as exc:
    print(str(exc))
for exc in (copies.Error('copy failed'), graphs.CycleError('cycle', ['x', 'x'])):
    print(exc.args)
