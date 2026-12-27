# Covers: stdlib.uuid.RESERVED_FUTURE stdlib.uuid.RESERVED_MICROSOFT stdlib.uuid.RESERVED_NCS stdlib.uuid.RFC_4122 stdlib.uuid.SafeUUID stdlib.uuid.SafeUUID.safe stdlib.uuid.SafeUUID.unknown stdlib.uuid.SafeUUID.unsafe
# Reads: stdlib.uuid.UUID.bytes stdlib.uuid.UUID.bytes_le stdlib.uuid.UUID.clock_seq stdlib.uuid.UUID.clock_seq_hi_variant stdlib.uuid.UUID.clock_seq_low stdlib.uuid.UUID.fields stdlib.uuid.UUID.hex stdlib.uuid.UUID.int stdlib.uuid.UUID.is_safe stdlib.uuid.UUID.node stdlib.uuid.UUID.time stdlib.uuid.UUID.time_hi_version stdlib.uuid.UUID.time_low stdlib.uuid.UUID.time_mid stdlib.uuid.UUID.urn stdlib.uuid.UUID.variant stdlib.uuid.UUID.version
import uuid

for safety in (uuid.SafeUUID.safe, uuid.SafeUUID.unsafe, uuid.SafeUUID.unknown):
    value = uuid.UUID('6ba7b810-9dad-11d1-80b4-00c04fd430c8', is_safe=safety)
    print(value.time_low, value.time_mid, value.time_hi_version, value.time)
    print(value.clock_seq_hi_variant, value.clock_seq_low, value.clock_seq, value.node)
    print(value.fields, value.int, value.bytes.hex(), value.bytes_le.hex())
    print(value.hex, value.urn, value.is_safe, value.version, value.variant)
    print(uuid.SafeUUID(value.is_safe.value) is safety)
for feature, label in ((0, uuid.RESERVED_NCS), (128, uuid.RFC_4122),
                       (192, uuid.RESERVED_MICROSOFT), (224, uuid.RESERVED_FUTURE)):
    value = uuid.UUID(fields=(7, 8, 0x4001, feature, 13, 42))
    print(value.variant == label, value.version, value.node, value.clock_seq)
