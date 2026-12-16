# Covers: stdlib._blake2
import _blake2 as m

for constructor in [m.blake2b, m.blake2s]:
    print(constructor.__name__, constructor.__module__)
    print(constructor.SALT_SIZE, constructor.PERSON_SIZE,
          constructor.MAX_KEY_SIZE, constructor.MAX_DIGEST_SIZE)
    for length in [0, 1, 63, 64, 65, 127, 128, 129, 256]:
        data = bytes(range(256))[:length]
        h = constructor(data)
        print(h.name, h.digest_size, h.block_size, h.hexdigest())
        print(h.digest().hex() == h.hexdigest(), h.hexdigest() == h.hexdigest())
        for split in [0, length // 2, length]:
            incremental = constructor(data[:split])
            incremental.update(data[split:])
            print(incremental.hexdigest() == h.hexdigest())
        copied = h.copy()
        copied.update(b'copy')
        h.update(b'original')
        print(copied.hexdigest() == constructor(data + b'copy').hexdigest())
        print(h.hexdigest() == constructor(data + b'original').hexdigest())
    for size in [1, 16, 32]:
        keyed = constructor(b'abc', digest_size=size, key=b'key', salt=b'salt', person=b'person')
        print(keyed.digest_size, keyed.hexdigest())
        tree = constructor(b'abc', digest_size=size, key=b'key', salt=b'salt', person=b'person',
                           fanout=3, depth=4, leaf_size=4096, node_offset=20015998343868,
                           node_depth=2, inner_size=17, last_node=True, usedforsecurity=False)
        print(tree.hexdigest())
    print(constructor(salt=b'x').hexdigest() == constructor(salt=b'x\0').hexdigest())
    h = constructor(bytearray(b'abc'))
    h.update(memoryview(b'def'))
    print(h.hexdigest() == constructor(b'abcdef').hexdigest())
    try:
        constructor('text')
    except TypeError:
        print('text rejected')
    try:
        constructor(digest_size=0)
    except ValueError:
        print('zero digest rejected')
    try:
        constructor(key=b'x' * 65)
    except ValueError:
        print('long key rejected')
    try:
        constructor(salt=b'x' * 17)
    except ValueError:
        print('long salt rejected')
    try:
        constructor(person=b'x' * 17)
    except ValueError:
        print('long person rejected')
    try:
        constructor(fanout=256)
    except ValueError:
        print('fanout rejected')
    try:
        constructor(depth=0)
    except ValueError:
        print('depth rejected')
    try:
        constructor(node_offset=-1)
    except ValueError:
        print('negative offset rejected')
    try:
        constructor(digest_size=1.5)
    except TypeError:
        print('float rejected')
    try:
        constructor(unknown=True)
    except TypeError:
        print('unknown keyword rejected')
    try:
        h.digest(1)
    except TypeError:
        print('digest arguments rejected')
    try:
        h.name = 'changed'
    except AttributeError:
        print('readonly name')

print(m.BLAKE2B_SALT_SIZE, m.BLAKE2B_PERSON_SIZE, m.BLAKE2B_MAX_KEY_SIZE, m.BLAKE2B_MAX_DIGEST_SIZE)
print(m.BLAKE2S_SALT_SIZE, m.BLAKE2S_PERSON_SIZE, m.BLAKE2S_MAX_KEY_SIZE, m.BLAKE2S_MAX_DIGEST_SIZE)
