# Covers: stdlib.filecmp stdlib.filecmp.DEFAULT_IGNORES
# Calls: stdlib.filecmp.clear_cache stdlib.filecmp.cmp stdlib.filecmp.cmpfiles
import filecmp
from pathlib import Path

print(filecmp.DEFAULT_IGNORES)
print(filecmp.__all__)
a, b = Path('a'), Path('b')
a.mkdir()
b.mkdir()
for root in (a, b):
    (root / 'same').write_bytes(b'a\x00b' * 4096)
    (root / 'empty').touch()
    (root / 'folder').mkdir()
(a / 'different').write_bytes(b'abcd')
(b / 'different').write_bytes(b'abce')
print(filecmp.cmp(a / 'same', b / 'same'), filecmp.cmp(a, b))
print(filecmp.cmp(f1=a / 'different', f2=b / 'different', shallow=False))
print(filecmp.cmpfiles(a, b, ['same', 'missing', 'empty', 'different', 'folder'], shallow=False))
print(filecmp.clear_cache())
(b / 'different').write_bytes(b'abcd')
print(filecmp.cmp(a / 'different', b / 'different', False))
try:
    filecmp.cmp(a / 'same', b / 'missing')
except OSError as error:
    print(type(error).__name__)
