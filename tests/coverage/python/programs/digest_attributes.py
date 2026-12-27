# Covers: stdlib.hashlib.md5 stdlib.hashlib.sha384 stdlib.hmac.HMAC
# Reads: stdlib.hmac.HMAC.name stdlib.hmac.HMAC.block_size stdlib.hmac.HMAC.digest_size
import hashlib
import hmac

for constructor in (hashlib.md5, hashlib.sha384):
    digest = constructor(b'file data')
    print(digest.name, digest.hexdigest())
    for key in (b'key', b'k' * 160):
        mac = hmac.HMAC(key, b'file data', digestmod=constructor)
        print(mac.name, mac.block_size, mac.digest_size, len(mac.digest()))
        print(mac.hexdigest())
