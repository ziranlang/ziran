# Covers: stdlib.hashlib.blake2b stdlib.hashlib.blake2s stdlib.hashlib.new
# Calls: stdlib.hashlib.blake2b.update stdlib.hashlib.blake2b.copy stdlib.hashlib.blake2b.digest stdlib.hashlib.blake2b.hexdigest stdlib.hashlib.blake2s.update stdlib.hashlib.blake2s.copy stdlib.hashlib.blake2s.digest stdlib.hashlib.blake2s.hexdigest
import hashlib

large = hashlib.blake2b(b'start', digest_size=24, person=b'large')
small = hashlib.blake2s(b'start', digest_size=13, person=b'small')
for state in (large, small):
    state.update(bytearray(range(133)))
    branch = state.copy()
    branch.update(b'left')
    state.update(b'right')
    print(state.digest().hex(), state.hexdigest(), branch.hexdigest())
print(hashlib.new('blake2b', b'start', digest_size=24, person=b'large').hexdigest())
print(hashlib.new(name='blake2s', data=b'start', digest_size=13, person=b'small').hexdigest())
