"""Identify public JDK constructors that forward unchanged to Throwable."""
from pathlib import Path
import shutil
import subprocess
import zipfile

from constants import HERE, constants
from android.run import Reader, class_bytes, constant_pool, utf8

ROOT = HERE.parents[2]
SIGNATURES = [b'()V', b'(Ljava/lang/String;)V', b'(Ljava/lang/Throwable;)V',
              b'(Ljava/lang/String;Ljava/lang/Throwable;)V']


def inspect(data):
    reader = Reader(data)
    reader.skip(8)
    pool = constant_pool(reader)
    flags = reader.u2()
    reader.skip(2)
    parent = reader.u2()
    if not parent:
        return None, 0, 0
    base = class_bytes(pool, parent).decode().replace('/', '.').replace('$', '.')
    reader.skip(2 * reader.u2())
    forwarded = public = 0
    for methods in (False, True):
        for _ in range(reader.u2()):
            access = reader.u2()
            name = utf8(pool, reader.u2())
            signature = utf8(pool, reader.u2())
            if methods and name in (b'getMessage', b'getLocalizedMessage', b'getCause', b'toString'):
                return None, 0, 0
            for _ in range(reader.u2()):
                attr = utf8(pool, reader.u2())
                length = reader.u4()
                end = reader.pos + length
                if attr == b'Code' and name == b'<init>' and signature in SIGNATURES:
                    reader.skip(4)
                    size = reader.u4()
                    code = data[reader.pos:reader.pos + size]
                    # aload_0, each reference argument in order, invokespecial, return.
                    loads = bytes(range(0x2a, 0x2b + signature.count(b';')))
                    if code[:-3] == loads + b'\xb7' and code[-1:] == b'\xb1':
                        mask = 1 << SIGNATURES.index(signature)
                        forwarded |= mask
                        if access & 1 and not flags & 0x400:
                            public |= mask
                reader.pos = end
    return base, forwarded, public


def main():
    # Use the same exact JDK pin as the ConstantValue manifest.
    next(constants())
    names = set((HERE / 'types.tsv').read_text().splitlines())
    home = Path(shutil.which('javac')).resolve().parents[1]
    classes = {}
    for file in sorted((home / 'jmods').glob('*.jmod')):
        with zipfile.ZipFile(file) as archive:
            for path in archive.namelist():
                if not path.startswith('classes/') or not path.endswith('.class'):
                    continue
                owner = path[8:-6].replace('/', '.').replace('$', '.')
                if owner in names:
                    classes[owner] = inspect(archive.read(path))

    def supported(owner):
        if owner == 'java.lang.Throwable':
            return 15
        base, mask, _ = classes.get(owner, (None, 0, 0))
        return mask & supported(base) if mask else 0

    header = ROOT / 'src/compiler/frontends/java/jdk_throwables.h'
    count = 0
    with header.open('w') as output, (HERE / 'throwables.tsv').open('w') as manifest:
        print('/* Generated from OpenJDK 21 by tests/coverage/java/throwables.py. */', file=output)
        print('static const ThrowableType jdk_throwables[] = {', file=output)
        for owner in sorted(classes):
            mask = supported(owner) & (15 if owner == 'java.lang.Throwable' else classes[owner][2])
            if mask:
                print(f'    {{"{owner}", {mask}}},', file=output)
                print(owner, mask, sep='\t', file=manifest)
                count += mask.bit_count()
        print('};', file=output)
    subprocess.run(['npm', 'run', 'format', '--', str(header.relative_to(ROOT))], cwd=ROOT, check=True)
    print(count, 'constructors')


if __name__ == '__main__':
    main()
