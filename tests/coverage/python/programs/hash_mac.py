# Covers: stdlib.hmac stdlib.hashlib stdlib._hashlib stdlib.hashlib.sha224 stdlib.hmac.HMAC stdlib.hmac.HMAC.blocksize stdlib.hmac.digest_size stdlib.hmac.trans_36 stdlib.hmac.trans_5C
# Calls: stdlib.hmac.HMAC.copy stdlib.hmac.HMAC.digest stdlib.hmac.HMAC.hexdigest stdlib.hmac.HMAC.update stdlib.hmac.compare_digest stdlib.hmac.digest stdlib.hmac.new
import hmac
import hashlib
import _hashlib

for kind in ('md5', 'sha1', hashlib.sha224, hashlib.sha256, 'sha384', 'sha512'):
    key = b'k' * 193
    mac = hmac.new(key, b'abc', digestmod=kind)
    other = mac.copy()
    mac.update(b'def')
    print(mac.name, mac.digest_size, mac.block_size, mac.hexdigest())
    print(hmac.compare_digest(mac.digest(), hmac.digest(key, b'abcdef', kind)))
    print(other.hexdigest(), other.digest() == hmac.digest(key, b'abc', kind))
print(_hashlib.hmac_new(b'key', b'data', 'sha256').hexdigest())
print(_hashlib.hmac_digest(b'key', b'data', 'sha256').hex())
print(hmac.digest_size, hmac.HMAC.blocksize, hmac.trans_5C[42], hmac.trans_36[255])
print(isinstance(hashlib.__all__, tuple), hmac.compare_digest is _hashlib.compare_digest)
