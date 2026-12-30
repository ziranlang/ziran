"""Extract public JDK ConstantValue fields without initializing SDK classes."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from android.run import parse_class

TYPES = {b'I': 'int', b'B': 'byte', b'S': 'short', b'C': 'char',
         b'F': 'float', b'D': 'double', b'Z': 'boolean', b'Ljava/lang/String;': 'String'}


def constants():
    inventory = json.loads((HERE / 'inventory.json').read_text())
    home = Path(shutil.which('javac')).resolve().parents[1]
    version = inventory['sources'][1]['version']
    if f'JAVA_RUNTIME_VERSION="{version}"' not in (home / 'release').read_text().splitlines():
        raise ValueError('JDK differs from inventory pin')
    names = {row['name'] for row in inventory['features'] if row['id'].startswith('jdk/') and '(' not in row['id']}
    for file in sorted((home / 'jmods').glob('*.jmod')):
        with zipfile.ZipFile(file) as archive:
            for path in archive.namelist():
                if not path.startswith('classes/') or not path.endswith('.class'):
                    continue
                entry = path[8:]
                owner = entry[:-6].replace('/', '.').replace('$', '.')
                if owner not in names:
                    continue
                _, _, fields, _ = parse_class(archive.read(path), entry, True)
                for flags, field, descriptor, value in fields:
                    if flags & 0x19 != 0x19 or value is None or descriptor not in TYPES:
                        continue
                    field = field.decode('ascii')
                    if owner + '.' + field in names:
                        yield owner + '#' + field, TYPES[descriptor], bool(value) if descriptor == b'Z' else value


def main():
    rows = sorted(constants())
    with (HERE / 'constants.tsv').open('w') as output:
        for key, kind, _ in rows:
            print(kind, key.replace('#', '.'), sep='\t', file=output)
    subprocess.run([sys.executable, HERE.parents[2] / 'src/compiler/shared/jvm/generate.py'], check=True)
    print(len(rows), 'public constants')


if __name__ == '__main__':
    main()
