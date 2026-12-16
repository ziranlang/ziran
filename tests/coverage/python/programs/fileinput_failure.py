# Covers: stdlib.fileinput
from pathlib import Path
from fileinput import FileInput

path = Path('input')
path.write_text('kept')
try:
    with FileInput('input', inplace=True, backup='.saved', encoding='unknown-encoding') as lines:
        print(next(lines))
except LookupError as error:
    print(type(error).__name__)
print(path.exists(), Path('input.saved').exists())
for entry in [path, Path('input.saved')]:
    if entry.exists():
        print(entry.read_text())
try:
    with FileInput('missing.txt') as stream:
        next(stream)
except FileNotFoundError as error:
    print(type(error).__name__)
