# Covers: stdlib.fileinput
from fileinput import FileInput
from pathlib import Path

path = Path('source.txt')
path.write_text('first\nsecond\n')
with FileInput('source.txt', inplace=True, backup='.orig') as lines:
    for line in lines:
        print(line.strip().upper())
print(repr(path.read_text()), repr(Path('source.txt.orig').read_text()))
with FileInput('source.txt', inplace=True) as lines:
    for line in lines:
        print(line.strip().lower())
print(repr(path.read_text()), Path('source.txt.bak').exists())
