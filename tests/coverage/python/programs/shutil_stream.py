# Covers: stdlib.shutil stdlib.io
# Calls: stdlib.shutil.copyfileobj
import shutil
from io import BytesIO, StringIO

for stream, content in [(BytesIO, b'x\x00yz'), (StringIO, 'é🍏\nhello')]:
    for n in [-1, 0, 1, 2, 20]:
        src = stream(content)
        dst = stream()
        print(shutil.copyfileobj(src, dst, n), src.tell(), dst.tell(), repr(dst.getvalue()), dst.closed)
ignore = shutil.ignore_patterns('*.tmp', 'a?', 'data*')
print(sorted(ignore('.', ['a', 'aa', 'a.txt', 'b.tmp', 'data.csv', 'd.dat'])))
