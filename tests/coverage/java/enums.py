"""Extract exported JDK enum declarations in class-file order, without initialization."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

from constants import HERE, parse_class


def enums():
    inventory = json.loads((HERE / 'inventory.json').read_text())
    home = Path(shutil.which('javac')).resolve().parents[1]
    version = inventory['sources'][1]['version']
    if f'JAVA_RUNTIME_VERSION="{version}"' not in (home / 'release').read_text().splitlines():
        raise ValueError('JDK differs from inventory pin')
    names = {row['name'] for row in inventory['features'] if row['id'].startswith('jdk/')}
    for file in sorted((home / 'jmods').glob('*.jmod')):
        with zipfile.ZipFile(file) as archive:
            for path in archive.namelist():
                if not path.startswith('classes/') or not path.endswith('.class'):
                    continue
                entry = path[8:]
                owner = entry[:-6].replace('/', '.').replace('$', '.')
                # Protected enclosing class and Java 21 preview-only type.
                if owner in {"javax.swing.plaf.nimbus.AbstractRegionPainter.PaintContext.CacheMode",
                             "java.util.concurrent.StructuredTaskScope.Subtask.State"}:
                    continue
                if owner + '.values()' not in names:
                    continue
                flags, _, fields, _ = parse_class(archive.read(path), entry, True)
                if flags & 0x4001 != 0x4001:
                    continue
                members = [name.decode('ascii') for access, name, _, _ in fields
                           if access & 0x4001 == 0x4001]
                if members and all(owner + '.' + member in names for member in members):
                    yield owner, members


if __name__ == '__main__':
    rows = sorted(enums())
    with (HERE / 'enums.tsv').open('w') as manifest:
        for owner, members in rows:
            print(owner, *members, sep='\t', file=manifest)
    subprocess.run([sys.executable, HERE.parents[2] / 'src/compiler/shared/jvm/generate.py'], check=True)
    print(len(rows), 'enums,', sum(len(m) for _, m in rows), 'members')
