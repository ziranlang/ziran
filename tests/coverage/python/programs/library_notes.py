# Covers: stdlib.graphlib.CycleError stdlib.dataclasses.FrozenInstanceError stdlib.struct.error
# Calls: stdlib.graphlib.CycleError.add_note stdlib.graphlib.CycleError.with_traceback stdlib.dataclasses.FrozenInstanceError.add_note stdlib.dataclasses.FrozenInstanceError.with_traceback stdlib.struct.error.add_note stdlib.struct.error.with_traceback
import dataclasses
import graphlib
import struct

for error in (graphlib.CycleError('loop'), dataclasses.FrozenInstanceError('field'), struct.error('format')):
    error.add_note('first')
    error.add_note('second')
    print(error.__notes__, error.with_traceback(None) is error, error.__traceback__)
