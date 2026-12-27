"""Check Kotlin R against the binary Android resource table, in both source orders."""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from kotlin_package import ROOT, check

sys.path.insert(0, str(ROOT / 'tools'))
import android_resources


def main(root):
    namespace = 'xyz.waozi.sleep'
    for symbols in ['', 'int drawable moon 0', 'int drawable moon 0x7f010002\n' * 2,
                    'int[] styleable custom { 0x7f010002 }']:
        try:
            android_resources.generate(namespace, symbols)
        except ValueError:
            continue
        raise AssertionError(f'Accepted invalid or unsupported symbols {symbols!r}')
    with tempfile.TemporaryDirectory(prefix='kotlin-res-') as scratch:
        folder = Path(scratch)
        bindings, aapt = android_resources.link(root / 'src/main/res', namespace, 36, folder)
        dump = subprocess.check_output([aapt, 'dump', 'resources', folder / 'resources.apk'], text=True)
        table = {(kind, name): int(number, 16) for number, kind, name in
                 re.findall(r'^\s*resource (0x[0-9a-f]+) (\w+)/(\w+)', dump, re.MULTILINE)}
        required = {('drawable', 'moon'), ('drawable', 'coast'), ('drawable', 'lakeside'),
                    ('id', 'widget_alarm'), ('id', 'widget_night'), ('layout', 'sleep_widget')}
        if not required <= table.keys():
            raise AssertionError(f'Missing linked Sleep resources {required - table.keys()}')
        probe = folder / 'Probe.kt'
        calls = [f'    println(R.{kind}.{name})' for kind, name in table]
        probe.write_text(f'package {namespace}\nfun main() {{\n' + '\n'.join(calls) + '\n}\n')
        check([probe, bindings], expected=''.join(f'{number}\n' for number in table.values()))
        print(len(table), 'linked Android IDs matched')
        probe.write_text(f'package {namespace}\nfun main() {{ println(R.drawable.not_present) }}\n')
        check([probe, bindings], diagnostic='not_present')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    main(parser.parse_args().sleep.resolve())
