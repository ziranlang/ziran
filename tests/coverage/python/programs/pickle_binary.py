# Covers: stdlib.pickle.ADDITEMS stdlib.pickle.APPEND stdlib.pickle.APPENDS stdlib.pickle.BINBYTES stdlib.pickle.BINBYTES8 stdlib.pickle.BINFLOAT stdlib.pickle.BINGET stdlib.pickle.BININT stdlib.pickle.BININT1 stdlib.pickle.BININT2 stdlib.pickle.BINPUT stdlib.pickle.BINUNICODE stdlib.pickle.BINUNICODE8 stdlib.pickle.BYTEARRAY8 stdlib.pickle.DICT stdlib.pickle.DUP stdlib.pickle.EMPTY_DICT stdlib.pickle.EMPTY_LIST stdlib.pickle.EMPTY_SET stdlib.pickle.EMPTY_TUPLE stdlib.pickle.FRAME stdlib.pickle.FROZENSET stdlib.pickle.LIST stdlib.pickle.LONG1 stdlib.pickle.LONG4 stdlib.pickle.LONG_BINGET stdlib.pickle.LONG_BINPUT stdlib.pickle.MARK stdlib.pickle.MEMOIZE stdlib.pickle.NEWFALSE stdlib.pickle.NEWTRUE stdlib.pickle.NONE stdlib.pickle.POP stdlib.pickle.POP_MARK stdlib.pickle.PROTO stdlib.pickle.SETITEM stdlib.pickle.SETITEMS stdlib.pickle.SHORT_BINBYTES stdlib.pickle.SHORT_BINUNICODE stdlib.pickle.STOP stdlib.pickle.TUPLE stdlib.pickle.TUPLE1 stdlib.pickle.TUPLE2 stdlib.pickle.TUPLE3
import pickle as p
from pickletools import genops


def verify(body):
    wire = p.PROTO + b'\x05' + body + p.STOP
    print([(op.name, op.proto, arg, pos) for op, arg, pos in genops(wire)])
    obj = p.loads(wire)
    print(sorted(obj) if isinstance(obj, (set, frozenset)) else obj)


verify(p.MARK + p.BININT + b'\xff\xff\xff\xff' + p.BININT1 + b'\xc8' + p.BININT2 + b'\x00\x10' + p.TUPLE)
verify(p.MARK + p.LONG1 + b'\x01\xff' + p.LONG4 + b'\x02\0\0\0\0\x01' + p.BINFLOAT + b'@\x04' + b'\0' * 6 + p.LIST)
verify(p.NONE + p.TUPLE1 + p.NEWTRUE + p.NEWFALSE + p.TUPLE3)
verify(p.EMPTY_TUPLE + p.EMPTY_LIST + p.TUPLE2)
verify(p.MARK + p.SHORT_BINBYTES + b'\x01A' + p.BINBYTES + b'\x02\0\0\0BC' + p.BINBYTES8 + b'\x01' + b'\0' * 7 + b'D' + p.TUPLE)
verify(p.BYTEARRAY8 + b'\x02' + b'\0' * 7 + b'yz')
verify(p.SHORT_BINUNICODE + b'\x02hi' + p.BINUNICODE + b'\x01\0\0\0!' + p.BINUNICODE8 + b'\x02' + b'\0' * 7 + b'\xc3\xa9' + p.TUPLE3)
verify(p.MARK + p.NONE + p.NEWTRUE + p.DICT)
verify(p.EMPTY_DICT + p.NEWTRUE + p.NONE + p.SETITEM + p.MARK + p.NEWFALSE + p.NEWTRUE + p.SETITEMS)
verify(p.EMPTY_LIST + p.NONE + p.APPEND + p.MARK + p.NEWTRUE + p.NEWFALSE + p.APPENDS)
verify(p.EMPTY_SET + p.MARK + p.NEWTRUE + p.NEWFALSE + p.ADDITEMS)
verify(p.MARK + p.NEWTRUE + p.NEWFALSE + p.FROZENSET)
verify(p.EMPTY_LIST + p.MEMOIZE + p.BINGET + b'\0' + p.TUPLE2)
verify(p.NONE + p.BINPUT + b'\x03' + p.POP + p.BINGET + b'\x03')
verify(p.NEWTRUE + p.LONG_BINPUT + b'\x02\x01\0\0' + p.POP + p.LONG_BINGET + b'\x02\x01\0\0')
verify(p.NONE + p.DUP + p.MARK + p.NEWTRUE + p.POP_MARK + p.TUPLE2)
verify(p.FRAME + b'\x02' + b'\0' * 7 + p.NONE)
