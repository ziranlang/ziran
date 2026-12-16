# Covers: stdlib._sha3
import _sha3

for constructor in [_sha3.sha3_224, _sha3.sha3_256, _sha3.sha3_384,
                    _sha3.sha3_512, _sha3.shake_128, _sha3.shake_256]:
    h = constructor(b'abc')
    print(h.name, h.block_size, h.digest_size)
    if h.digest_size:
        print(h.hexdigest(), h.digest().hex())
    else:
        print(h.hexdigest(200), h.digest(200).hex(), h.hexdigest(0))
    fork = h.copy()
    h.update(b'def' * 100)
    fork.update(memoryview(b'xyz'))
    if h.digest_size:
        print(h.hexdigest(), fork.hexdigest(), h.hexdigest())
    else:
        print(h.hexdigest(170), fork.hexdigest(170), h.hexdigest(170))
    empty = constructor(usedforsecurity=False)
    if empty.digest_size:
        print(empty.hexdigest())
    else:
        print(empty.hexdigest(32))

for data in ['text', [1, 2], None]:
    try:
        _sha3.sha3_256(data)
    except TypeError as e:
        print(type(e).__name__)

try:
    _sha3.shake_128().digest(-1)
except ValueError as e:
    print(type(e).__name__)
