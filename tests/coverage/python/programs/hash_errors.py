# Covers: stdlib.hashlib stdlib.hmac builtin.ValueError builtin.TypeError
# Calls: stdlib.hashlib.new stdlib.hashlib.sha1 stdlib.hashlib.sha256 stdlib.hashlib.sha512
import hashlib
import hmac

for op in [lambda: hashlib.new('unknown'), lambda: hashlib.sha1('text'),
           lambda: hashlib.sha256(None), lambda: hashlib.sha512([1]),
           lambda: hmac.new(b'key'), lambda: hmac.new('k', digestmod='sha256')]:
    try:
        op()
    except (ValueError, TypeError) as e:
        print(type(e).__name__, str(e))
h = hashlib.sha256(b'start')
try:
    h.update('text')
except TypeError as e:
    print(str(e), h.hexdigest())
