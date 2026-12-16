# Covers: stdlib.uuid
from uuid import UUID

for kwargs in [{}, {'hex': 'aaa'}, {'bytes': b'abc'}, {'bytes_le': b''}, {'int': -1}, {'int': 0, 'version': 7}, {'fields': (1, 2, 3)}, {'int': 1, 'hex': '0'*32}, {'fields': (2, 3, 4, 256, 0, 0)}]:
    try:
        print(UUID(**kwargs))
    except (ValueError, TypeError) as e:
        print(type(e).__name__, str(e))
for version in [1, 2, 3, 4, 5]:
    u = UUID(int=0, version=version)
    print(u, u.version, u.variant, u.is_safe)
