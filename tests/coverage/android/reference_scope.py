"""Classify method bodies in the pinned reference without granting coverage."""
from collections import Counter
import json
from zipfile import ZipFile

import run


def stub_throw(code, pool):
    # new RuntimeException, dup, ldc[_w] "Stub!", invokespecial <init>, athrow.
    # Constructors may call super or initialize fields before this sequence.
    for width, opcode in ((1, 0x12), (2, 0x13)):
        tail = code[-(9 + width):]
        if (len(tail) != 9 + width or tail[0] != 0xbb or tail[3] != 0x59 or
                tail[4] != opcode or tail[-4] != 0xb7 or tail[-1] != 0xbf):
            continue
        owner = int.from_bytes(tail[1:3], 'big')
        message = int.from_bytes(tail[5:-4], 'big')
        method = pool[int.from_bytes(tail[-3:-1], 'big')]
        if (run.class_bytes(pool, owner) != b'java/lang/RuntimeException' or
                run.class_bytes(pool, message) != b'Stub!' or method[:2] != (10, owner)):
            continue
        tag, name, descriptor = pool[method[2]]
        return (tag == 12 and run.utf8(pool, name) == b'<init>' and
                run.utf8(pool, descriptor) == b'(Ljava/lang/String;)V')
    return False


def bodies(data, entry):
    stubs = {}

    def inspect(name, desc, code, pool):
        stubs[name, desc] = stub_throw(code, pool)

    access, owner, _, methods = run.parse_class(data, entry, inspect_code=inspect)
    if not run.visible(access):
        return
    for flags, name, desc in methods:
        if name == b'<clinit>' or not run.visible(flags) or flags & run.ACC_BRIDGE:
            continue
        key = owner + '#' + (name + desc).decode('ascii')
        if flags & 0x400:
            kind = 'abstract'
        elif flags & 0x100:
            kind = 'native'
        elif stubs[name, desc]:
            kind = 'stub_constructor' if name == b'<init>' else 'stub_method'
        else:
            kind = 'other_code'
        yield key, kind


def classify():
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    run.verify(jar, pin)
    with ZipFile(jar) as archive:
        results = {key: kind for entry in archive.namelist() if entry.endswith('.class')
                   for key, kind in bodies(archive.read(entry), entry)}
    reference = pin['reference']
    if len(results) != reference['constructor'] + reference['method']:
        raise ValueError('Incomplete method inventory')
    return results


if __name__ == '__main__':
    print(json.dumps(Counter(classify().values()), indent=2, sort_keys=True))
