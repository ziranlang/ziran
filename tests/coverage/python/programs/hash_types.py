# Covers: stdlib._md5 stdlib._sha1 stdlib._sha2 stdlib._hashlib stdlib.hashlib
import _hashlib
import _md5
import _sha1
import _sha2
import hashlib

for fn, cls in [(_md5.md5, _md5.MD5Type), (_sha1.sha1, _sha1.SHA1Type),
                (_sha2.sha224, _sha2.SHA224Type), (_sha2.sha256, _sha2.SHA256Type),
                (_sha2.sha384, _sha2.SHA384Type), (_sha2.sha512, _sha2.SHA512Type)]:
    state = fn(data=b'abc')
    other = _hashlib.new(state.name, b'abc')
    print(type(state).__name__, isinstance(state.copy(), cls), isinstance(other, _hashlib.HASH))
    print(state.hexdigest(), state.digest() == other.digest())
print(hashlib.sha256 is _hashlib.openssl_sha256, hashlib.new('SHA-256').hexdigest())
