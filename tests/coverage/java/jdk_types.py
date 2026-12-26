"""Generate binary names and access flags for public, exported Java 21 types."""
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def main():
    data = subprocess.check_output(['java', '-Xmx384m', '--add-modules', 'ALL-SYSTEM',
                                    str(HERE / 'PublicApi.java'), '--metadata'], text=True)
    rows = []
    for line in data.splitlines():
        binary, flags = line.split('\t')
        canonical = binary.replace('$', '.')
        # Java 21 preview APIs require a different source contract.
        if canonical.startswith(('java.lang.foreign.', 'java.lang.ScopedValue',
                                 'java.lang.StringTemplate', 'java.util.concurrent.StructuredTaskScope')):
            continue
        if canonical in {'com.sun.source.tree.AnyPatternTree', 'java.lang.runtime.TemplateRuntime',
                         'java.util.FormatProcessor', 'java.util.concurrent.StructureViolationException'}:
            continue
        rows.append((canonical, binary, int(flags)))
    header = ROOT / 'src/compiler/frontends/java/jdk_types.h'
    with header.open('w') as output, (HERE / 'types.tsv').open('w') as manifest:
        print('/* Generated from OpenJDK 21 by tests/coverage/java/jdk_types.py. */', file=output)
        print('static const SdkType jdk_types[] = {', file=output)
        for canonical, binary, flags in sorted(rows):
            print(f'    {{"{canonical}", "{binary}", {flags}}},', file=output)
            print(canonical, file=manifest)
        print('};', file=output)
    subprocess.run(['npm', 'run', 'format', '--', str(header.relative_to(ROOT))], cwd=ROOT, check=True)
    print(len(rows), 'types')


if __name__ == '__main__':
    main()
