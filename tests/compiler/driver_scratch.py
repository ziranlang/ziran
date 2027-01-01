#!/usr/bin/env python3
"""Native driver success and early failures must retire owned build scratch."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    with tempfile.TemporaryDirectory(prefix='driver-scratch-') as directory:
        work = Path(directory)
        build = work / 'build'
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=str(work), BUILD_DIR=str(build))
        source = work / 'main.c'
        source.write_text('int main(void) { return 0; }\n')
        image = work / 'main.zx'
        subprocess.run([COMPILER, 'build', source, '-o', image], cwd=ROOT,
                       env=env, capture_output=True, check=True, timeout=300)
        executable = work / 'program'
        command = [COMPILER, 'build', image, '--target', 'native', '-o', executable]
        sentinel = b'previous executable must survive failed compile/link\n'
        failures = [
            {'ZIRAN_CLANG': str(work / 'missing-clang')},
            {'ZIRAN_CLANG': '/bin/false'},
            {'CC': '/bin/false'},
        ]
        for changes in failures:
            executable.write_bytes(sentinel)
            failed_env = env | changes
            result = subprocess.run(command, cwd=ROOT, env=failed_env,
                                    capture_output=True, text=True, timeout=300)
            assert result.returncode != 0, changes
            assert 'cannot start' in result.stderr or 'exited with status' in result.stderr, result.stderr
            assert executable.read_bytes() == sentinel, changes
            assert not list((build / 'work').iterdir()), changes
            assert not list(work.glob('program.*')), changes
        executable.unlink()
        result = subprocess.run(command, cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=300)
        assert result.returncode == 0, result.stderr
        subprocess.run([executable], cwd=ROOT, env=env, check=True, timeout=10)
        assert not list((build / 'work').iterdir())
        assert not list(work.glob('program.*'))
    print('PASS native driver scratch: compiler start/compile/link failures and successful execution; no build folders left; previous output preserved')


if __name__ == '__main__':
    main()
