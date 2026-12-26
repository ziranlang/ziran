# Covers: stdlib.uuid
# Calls: stdlib.uuid.uuid4
import uuid

one, two = uuid.uuid4(), uuid.uuid4()
print(one.version, one.variant, len(one.bytes), one.bytes[6] >> 4, one.bytes[8] >> 6)
print(one != two, one == uuid.UUID(str(one)), one.is_safe == uuid.SafeUUID.unknown)
