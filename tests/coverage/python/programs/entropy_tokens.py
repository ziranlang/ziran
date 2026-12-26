# Covers: stdlib.secrets stdlib.random stdlib.hmac stdlib.base64
# Calls: stdlib.base64.urlsafe_b64decode stdlib.secrets.compare_digest stdlib.secrets.token_bytes stdlib.secrets.token_hex stdlib.secrets.token_urlsafe
import base64
import hmac
import random
import secrets

print(secrets.__name__, secrets.__all__, secrets.DEFAULT_ENTROPY)
print(secrets.SystemRandom is random.SystemRandom, secrets.compare_digest is hmac.compare_digest)
print(secrets.compare_digest(b'abc', b'abc'), secrets.compare_digest('a', 'b'))
for n in (None, 0, 1, 2, 3, 15, 16, 17, 65):
    raw = secrets.token_bytes(nbytes=n)
    text = secrets.token_hex(n)
    url = secrets.token_urlsafe(n)
    decoded = base64.urlsafe_b64decode(url + '=' * (-len(url) % 4))
    print(isinstance(raw, bytes), len(raw), len(bytes.fromhex(text)), text == text.lower())
    print(len(decoded), '=' not in url, '/' not in url, '+' not in url)
print(len(secrets.token_hex()), len(secrets.token_urlsafe()), len(secrets.token_bytes()))
print(secrets.token_bytes(32) != secrets.token_bytes(32))
