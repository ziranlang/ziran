# Covers: stdlib.shutil.disk_usage
import os
from pathlib import Path
import shutil

p = Path('data')
p.write_text('test')
with p.open('rb') as stream:
    for path in ('.', p, b'data', stream.fileno()):
        usage = shutil.disk_usage(path=path)
        st = os.statvfs(path)
        print(type(usage).__name__, isinstance(usage, tuple), usage._fields)
        print(type(usage).__module__, type(usage) is type(shutil.disk_usage('.')),
              all(type(value) is int for value in usage))
        print(tuple(usage) == (usage.total, usage.used, usage.free), usage.total == st.f_frsize * st.f_blocks)
        print(0 <= usage.used <= usage.total, 0 <= usage.free <= usage.total - usage.used)
try:
    shutil.disk_usage('absent')
except FileNotFoundError as exc:
    print(exc.filename, exc.errno)
