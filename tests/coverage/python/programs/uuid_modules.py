# Covers: stdlib.uuid.os stdlib.uuid.sys
from uuid import os as filesystem, sys as system
import uuid
import os
import sys

print(uuid.os is filesystem is os, uuid.sys is system is sys)
print(uuid.UUID(bytes=uuid.os.fsencode('0123456789abcdef')))
value = uuid.UUID('12345678-1234-5678-9abc-0123456789ab')
print(uuid.os.fsencode(uuid.os.fsdecode(value.bytes)) == value.bytes)
print(int.from_bytes(value.bytes, uuid.sys.byteorder) == value.int)
print(uuid.sys.getfilesystemencoding(), uuid.sys.getfilesystemencodeerrors())
