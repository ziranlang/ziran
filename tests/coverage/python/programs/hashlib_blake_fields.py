# Covers: stdlib.hashlib.blake2b stdlib.hashlib.blake2s stdlib.hashlib.blake2b.MAX_DIGEST_SIZE stdlib.hashlib.blake2b.MAX_KEY_SIZE stdlib.hashlib.blake2b.SALT_SIZE stdlib.hashlib.blake2b.PERSON_SIZE stdlib.hashlib.blake2s.MAX_DIGEST_SIZE stdlib.hashlib.blake2s.MAX_KEY_SIZE stdlib.hashlib.blake2s.SALT_SIZE stdlib.hashlib.blake2s.PERSON_SIZE
# Reads: stdlib.hashlib.blake2b.name stdlib.hashlib.blake2b.digest_size stdlib.hashlib.blake2b.block_size stdlib.hashlib.blake2s.name stdlib.hashlib.blake2s.digest_size stdlib.hashlib.blake2s.block_size
import hashlib

large = hashlib.blake2b(b'data', digest_size=hashlib.blake2b.MAX_DIGEST_SIZE,
                        key=b'k' * hashlib.blake2b.MAX_KEY_SIZE,
                        salt=b's' * hashlib.blake2b.SALT_SIZE,
                        person=b'p' * hashlib.blake2b.PERSON_SIZE)
small = hashlib.blake2s(b'data', digest_size=hashlib.blake2s.MAX_DIGEST_SIZE,
                        key=b'k' * hashlib.blake2s.MAX_KEY_SIZE,
                        salt=b's' * hashlib.blake2s.SALT_SIZE,
                        person=b'p' * hashlib.blake2s.PERSON_SIZE)
print(large.name, large.digest_size, large.block_size, large.hexdigest())
print(small.name, small.digest_size, small.block_size, small.hexdigest())
