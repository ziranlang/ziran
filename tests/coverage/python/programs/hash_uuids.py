# Covers: stdlib.uuid stdlib.hashlib
# Calls: stdlib.uuid.UUID stdlib.uuid.uuid3 stdlib.uuid.uuid5
from uuid import uuid3, uuid5, NAMESPACE_DNS, NAMESPACE_URL, UUID
import hashlib

for ns in [NAMESPACE_DNS, NAMESPACE_URL, UUID(int=0)]:
    for name in ['', 'python.org', 'naïve', '🐍/tea']:
        print(uuid3(ns, name), uuid5(ns, name))
        raw = hashlib.sha1(ns.bytes + name.encode()).digest()
        print(uuid5(ns, name) == UUID(bytes=raw[:16], version=5))
print(uuid3(NAMESPACE_DNS, b'\xff\x00'), uuid5(name=b'\x00', namespace=NAMESPACE_URL))
