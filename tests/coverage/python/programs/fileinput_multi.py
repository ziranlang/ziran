# Covers: stdlib.fileinput
# Calls: stdlib.fileinput.FileInput stdlib.fileinput.FileInput.close stdlib.fileinput.FileInput.filelineno stdlib.fileinput.FileInput.filename stdlib.fileinput.FileInput.fileno stdlib.fileinput.FileInput.isfirstline stdlib.fileinput.FileInput.isstdin stdlib.fileinput.FileInput.lineno stdlib.fileinput.FileInput.nextfile stdlib.fileinput.FileInput.readline
import fileinput as fi
from pathlib import Path

print(fi.__all__)
for name, data in [('one', 'a\nb\nc\n'), ('empty', ''), ('two', 'π\nlast')]:
    Path(name).write_text(data)
with fi.FileInput(['one', 'empty', 'two'], encoding='utf-8') as lines:
    print(lines.filename(), lines.lineno(), lines.filelineno(), lines.fileno(), lines.isfirstline(), lines.isstdin())
    print(repr(lines.readline()), lines.fileno() >= 0)
    for line in lines:
        print(lines.filename(), lines.lineno(), lines.filelineno(), lines.isfirstline(), repr(line))
        if line == 'b\n':
            lines.nextfile()
    print(repr(lines.readline()), lines.fileno(), lines.filename(), lines.lineno(), lines.filelineno())
print(lines.close())
with fi.FileInput(files=Path('two'), mode='rb') as binary:
    print(next(binary), list(binary), repr(binary.readline()))
