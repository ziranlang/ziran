# Covers: stdlib.glob
# Calls: stdlib.glob.escape stdlib.glob.glob stdlib.glob.iglob
import glob
from pathlib import Path

root = Path('tree')
root.mkdir(exist_ok=True)
for name in ['q1.txt', 'q2.txt', 'other.py', '.notes', 'q[3].txt']:
    (root / name).touch()
for p in [b'*.txt', b'q?.txt', b'**', b'.*', glob.escape(b'q[3].txt')]:
    print(sorted(glob.iglob(p, root_dir=b'tree', recursive=True)))
print(sorted(glob.glob(b'tree/*', include_hidden=True)))
