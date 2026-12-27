# Covers: stdlib.pickletools.genops stdlib.pickle.loads stdlib.pickle.UnpicklingError
import pickle as p
import pickletools

for wire in (b"S'hi\\041\\x21\\n'\n.", b'V\\u2192\\\\u2192\n.', b"Sabc\n.", b"S'bad\n.", b"S'\\xf'\n.", b'T\xff\xff\xff\xff', b'T\x05\0\0\0ab', b'U\x05ab', b'cmod\nname', b'V\\uZZZZ\n.', b'Ibad\n.', b'Fbad\n.'):
    try:
        print([(op.name, value) for op, value, pos in pickletools.genops(wire)])
    except (ValueError, OverflowError) as e:
        print(type(e).__name__, str(e))
for wire in (b'P123\n.', b'NQ.', b'\x97.', b'I12', b'Vabc', b"Sbad\n.", b'Ibad\n.', b'Fbad\n.'):
    try:
        print(p.loads(wire))
    except (ValueError, p.UnpicklingError) as e:
        print(type(e).__name__, str(e))
