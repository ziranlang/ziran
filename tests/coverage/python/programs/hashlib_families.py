# Covers: stdlib.hashlib.algorithms_guaranteed stdlib.hashlib.algorithms_available stdlib.hashlib.new stdlib.hashlib.sha3_224 stdlib.hashlib.sha3_256 stdlib.hashlib.sha3_384 stdlib.hashlib.sha3_512 stdlib.hashlib.shake_128 stdlib.hashlib.shake_256
import hashlib

print(sorted(hashlib.algorithms_guaranteed))
for name in sorted(hashlib.algorithms_guaranteed):
    state = hashlib.new(name, b'library')
    print(name, name in hashlib.algorithms_available, state.name, state.digest_size)
    print(state.hexdigest() if state.digest_size else state.hexdigest(19))
for state in (hashlib.sha3_224(b'abc'), hashlib.sha3_256(b'abc'),
              hashlib.sha3_384(b'abc'), hashlib.sha3_512(b'abc')):
    state.update(b'!')
    print(state.name, state.copy().hexdigest(), state.digest().hex())
for stream in (hashlib.shake_128(b'abc'), hashlib.shake_256(b'abc')):
    print(stream.name, stream.digest(0), stream.hexdigest(17), stream.copy().digest(43).hex())
for alias in ('SHA3-384', 'shake128', 'SHAKE-256', 'BLAKE2s-256', 'blake2b512'):
    state = hashlib.new(alias, b'alias')
    print(state.name, state.hexdigest() if state.digest_size else state.hexdigest(23))
for alias in ('SHA3_224', 'SHAKE_128', 'BLAKE2B'):
    try:
        hashlib.new(alias)
    except ValueError as error:
        print(str(error))
