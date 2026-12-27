#!/usr/bin/env python3
"""Exercise the production module driver and its reuse of unchanged modules."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    cache_home = os.environ.get('XDG_CACHE_HOME')
    home = Path(cache_home) if cache_home else Path.home() / '.cache'
    if not home.is_absolute():
        raise ValueError('XDG_CACHE_HOME must be an absolute path')
    cache = home / 'ziran/projects' / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as temporary:
        project = Path(temporary)
        (project / 'ziran.toml').write_text('name = "native-driver-test"\n')
        source = project / 'main.c'
        output = project / 'build/program'
        source.write_text('#include <ziran_value.h>\n'
                          'int main(void) { zxv_print(zxv_number(42)); return 0; }\n')
        command = [ROOT / 'build/ziran-compile', 'build', source,
                   '--target', 'native', '-o', output]
        environment = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_TIMINGS='1')

        def build():
            return subprocess.run(command, env=environment, text=True,
                                  capture_output=True, check=True)

        def execute(expected):
            result = subprocess.run([output], text=True, capture_output=True, check=True)
            assert result.stdout.strip() == str(expected), result

        build()
        execute(42)
        warm = build()
        assert 'native-llvm:' in warm.stderr and 'link_reused=1' in warm.stderr, warm.stderr
        execute(42)
        source.write_text(source.read_text().replace('zxv_number(42)', 'zxv_number(43)'))
        build()
        execute(43)
        assert sorted(path.name for path in output.parent.iterdir()) == ['program']
    print('PASS native driver: module execution, app edit, warm reuse, only the program in the output folder')


if __name__ == '__main__':
    main()
