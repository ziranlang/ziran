# Covers: stdlib.uuid stdlib.uuid.NAMESPACE_DNS stdlib.uuid.NAMESPACE_OID stdlib.uuid.NAMESPACE_URL stdlib.uuid.NAMESPACE_X500
import uuid

for value in ['00112233445566778899aabbccddeeff', '{6BA7B810-9DAD-11D1-80B4-00C04FD430C8}', 'urn:uuid:ffffffff-ffff-ffff-ffff-ffffffffffff', '00000000000000000000000000000000']:
    u = uuid.UUID(value)
    print(u, repr(u), u.hex, u.urn, u.version, u.variant)
    print(u.fields, u.time, u.node, u.clock_seq, u.int)
    print(list(u.bytes), list(u.bytes_le))
    print(uuid.UUID(bytes=u.bytes) == u, uuid.UUID(bytes_le=u.bytes_le) == u, uuid.UUID(fields=u.fields) == u)
    print(uuid.UUID(int=u.int, version=4))
print(uuid.NAMESPACE_DNS, uuid.NAMESPACE_URL, uuid.NAMESPACE_OID, uuid.NAMESPACE_X500)
