# Covers: stdlib.graphlib.CycleError stdlib.dataclasses.FrozenInstanceError stdlib.struct.error
# Reads: stdlib.graphlib.CycleError.args stdlib.dataclasses.FrozenInstanceError.args stdlib.dataclasses.FrozenInstanceError.name stdlib.dataclasses.FrozenInstanceError.obj stdlib.struct.error.args stdlib.copy.Error.args
import copy
import dataclasses
import graphlib
import struct

for error in (graphlib.CycleError('loop', ['a', 'b', 'a']), dataclasses.FrozenInstanceError('field'), struct.error('format'), copy.Error('failure')):
    print(error.args)
    error.args = ('revised',)
    print(error.args, str(error))
frozen = dataclasses.FrozenInstanceError('readonly')
print(frozen.name, frozen.obj)
cycle = graphlib.CycleError('loop')
for args in ((), (None,), ('x', 2), ('one',)):
    cycle.args = args
    print(str(cycle), repr(cycle))
