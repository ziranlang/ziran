# Covers: stdlib.fileinput
# Calls: stdlib.fileinput.close stdlib.fileinput.filelineno stdlib.fileinput.filename stdlib.fileinput.fileno stdlib.fileinput.hook_encoded stdlib.fileinput.input stdlib.fileinput.isfirstline stdlib.fileinput.isstdin stdlib.fileinput.lineno stdlib.fileinput.nextfile
import fileinput as fi
from pathlib import Path

Path('first').write_text('one\ntwo\n')
Path('second').write_text('last\n')
for call in [fi.filename, fi.lineno, fi.nextfile, fi.isstdin, fi.fileno]:
    try:
        call()
    except RuntimeError as e:
        print(str(e))
source = fi.input(('first', 'second'))
print(fi.filename(), fi.nextfile(), fi.isfirstline())
print(next(source).strip(), fi.lineno(), fi.filename(), fi.isfirstline(), fi.fileno() >= 0)
try:
    fi.input('second')
except RuntimeError as e:
    print(str(e))
print(fi.nextfile(), fi.fileno())
print(next(source).strip(), fi.lineno(), fi.filelineno(), fi.isstdin())
print(next(source, 'done'), fi.close(), fi.close())
print(list(fi.input('first', openhook=fi.hook_encoded('utf-8'))))
fi.close()
