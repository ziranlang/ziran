# Covers: stdlib.glob
from glob import glob, iglob, escape
from pathlib import Path

root = Path('glob-data')
for d in ['one/deep', 'two', '.hidden']:
    (root / d).mkdir(parents=True, exist_ok=True)
for name in ['a.py', 'a.txt', 'one/q.py', 'one/.q.py', 'one/deep/z.py', 'two/x.txt', '.hidden/h.py', '.x.py', 'what[1].txt']:
    (root / name).write_text(name)
for pattern in ['*', '*.py', '*/', 'one/*', 'one/**', '**/', '**/*.py', '**/?.txt', 'missing/*.py', 'two/x.txt', escape('what[1].txt')]:
    print(pattern, sorted(glob(pattern, root_dir=root, recursive=True)))
print(sorted(iglob('**/*.py', root_dir=root, recursive=True, include_hidden=True)))
print(sorted(glob('glob-data/[ot]*/*.?y')))
