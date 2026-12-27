# Covers: stdlib.pickle.BINPERSID stdlib.pickle.BUILD stdlib.pickle.EXT1 stdlib.pickle.EXT2 stdlib.pickle.EXT4 stdlib.pickle.GLOBAL stdlib.pickle.INST stdlib.pickle.NEWOBJ stdlib.pickle.NEWOBJ_EX stdlib.pickle.NEXT_BUFFER stdlib.pickle.OBJ stdlib.pickle.PERSID stdlib.pickle.READONLY_BUFFER stdlib.pickle.REDUCE stdlib.pickle.STACK_GLOBAL stdlib.pickle.STOP
import pickle as p
import pickletools

# Inspect object construction instructions without resolving classes or calling them.
for wire in (p.EXT1 + b'\x05', p.EXT2 + b'\x01\x01', p.EXT4 + b'\x01\x02\x03\0',
             p.PERSID + b'user:20\n', p.BINPERSID, p.GLOBAL + b'builtins\nset\n',
             p.INST + b'builtins\nlist\n', p.OBJ, p.REDUCE, p.NEWOBJ, p.NEWOBJ_EX,
             p.BUILD, p.STACK_GLOBAL, p.NEXT_BUFFER, p.READONLY_BUFFER):
    print([(op.name, op.proto, arg, pos) for op, arg, pos in pickletools.genops(wire + p.STOP)])
