# Covers: stdlib.hashlib builtin.memoryview builtin.bytearray
import hashlib

for algorithm in ('md5', 'sha1', 'sha224', 'sha256', 'sha384', 'sha512'):
    part = bytearray(range(130))
    state = hashlib.new(algorithm.upper(), b'a', usedforsecurity=False)
    state.update(memoryview(part)[1:65])
    other = state.copy()
    part[1] = 0
    state.update(part)
    other.update(b'next')
    print(state.name, state.digest_size, state.block_size)
    print(state.digest().hex(), state.hexdigest())
    print(other.digest().hex(), other.hexdigest())
