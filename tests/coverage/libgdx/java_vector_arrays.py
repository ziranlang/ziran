"""Compare Java reference array stores and initializers with upstream libGDX."""
from pathlib import Path
from tempfile import TemporaryDirectory

from run import HERE, ROOT, lines, reference


def main():
    source = HERE / 'JavaVectorArrays.java'
    expected = lines('java', '-cp', reference(), source)
    with TemporaryDirectory(prefix='java-vectors-') as scratch:
        image = Path(scratch) / 'vectors.zx'
        native = Path(scratch) / 'vectors'
        lines(ROOT / 'ziran', 'build', source, '-o', image)
        lines(ROOT / 'ziran', 'build', image, '--target', 'native', '-o', native)
        for name, command in [
            ('zx', [ROOT / 'build/ziran-run', image]),
            ('portable', ['node', HERE.parent / 'portable.ts', image]),
            ('native', [native]),
        ]:
            actual = lines(*command)
            if actual != expected:
                raise RuntimeError(f'{name}: {actual!r} != JDK {expected!r}')
            print(f'{name} matched JDK on {len(actual)} observations')


if __name__ == '__main__':
    main()
