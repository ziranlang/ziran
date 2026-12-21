#!/usr/bin/env python3
"""Exercise the production module driver, stable staging and its build lock."""
import fcntl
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
        stage = project / 'build/native'
        inode = stage.stat().st_ino
        assert (stage / 'units.list').is_file()
        sentinel = stage / 'owner.txt'
        sentinel.write_text('preserve')
        warm = build()
        assert 'native-llvm:' in warm.stderr and 'reused=' in warm.stderr, warm.stderr
        execute(42)
        assert stage.stat().st_ino == inode and sentinel.read_text() == 'preserve'

        source.write_text(source.read_text().replace('zxv_number(42)', 'zxv_number(43)'))
        lock = os.open(stage, os.O_RDONLY)
        try:
            fcntl.flock(lock, fcntl.LOCK_EX)
            contender = subprocess.Popen(command, env=environment, text=True,
                                         stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            try:
                try:
                    contender.wait(timeout=0.3)
                except subprocess.TimeoutExpired:
                    pass
                else:
                    raise AssertionError('native build bypassed the staging lock')
                execute(42)
                fcntl.flock(lock, fcntl.LOCK_UN)
                stdout, stderr = contender.communicate(timeout=60)
                assert contender.returncode == 0, (stdout, stderr)
            finally:
                if contender.poll() is None:
                    contender.terminate()
                    contender.communicate(timeout=5)
        finally:
            os.close(lock)
        execute(43)
        assert stage.stat().st_ino == inode and sentinel.read_text() == 'preserve'
    print('PASS native driver: module execution, app edit, warm reuse, stable staging and serialization')


if __name__ == '__main__':
    main()
