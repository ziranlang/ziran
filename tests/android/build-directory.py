#!/usr/bin/env python3
"""Exercise stable Android staging, stale-output cleanup and the real build lock."""
import hashlib
import os
from pathlib import Path
import select
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    source = (ROOT / 'android/build.sh').read_text()
    start = source.index('prepare_build_directory() {')
    function = source[start:source.index('\n}\n', start) + 3]
    cache_home = os.environ.get('XDG_CACHE_HOME')
    home = Path(cache_home) if cache_home else Path.home() / '.cache'
    if not home.is_absolute():
        raise ValueError('XDG_CACHE_HOME must be an absolute path')
    scratch = home / 'ziran/projects' / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'tests'
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as temporary:
        project = Path(temporary)
        build = project / 'build'
        stage = build / 'android'
        stage.mkdir(parents=True)
        inode = stage.stat().st_ino
        preserved = [build / 'diary.zx', build / 'diary.apk', build / 'owner.txt',
                     stage / 'gplay/build/compiled.bin']
        for path in preserved:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'preserve')
        generated = []
        for name in ('assets', 'libs', 'symbols', 'apk', 'classes', 'dex',
                     'launcher-res', 'manifest-tree', 'gplay/src'):
            path = stage / name
            path.mkdir(parents=True)
            (path / 'stale.failed').write_text('previous invocation')
            generated.append(path)
        for name in ('app.ll', 'units.list', 'module-old.ll', 'bindings-old.ll'):
            path = stage / name
            path.write_text('previous image')
            generated.append(path)
        environment = dict(os.environ, PROJECT=str(project))
        environment.pop('ZIRAN_ANDROID_BUILD', None)
        command = ['sh', '-eu', '-c', function + '\nprepare_build_directory\nprintf "%s\\n" "$BUILD"\n']
        result = subprocess.run(command, env=environment, check=True, capture_output=True, text=True)
        assert result.stdout.strip() == str(stage), result
        assert stage.stat().st_ino == inode, 'staging directory was replaced'
        assert not any(path.exists() for path in generated), generated
        assert all(path.read_bytes() == b'preserve' for path in preserved)
        assert (build / '.android-build.lock').is_file()
        assert sorted(path.name for path in build.iterdir()) == [
            '.android-build.lock', 'android', 'diary.apk', 'diary.zx', 'owner.txt']

        invalid = project / 'another-build'
        result = subprocess.run(command, env=dict(environment, ZIRAN_ANDROID_BUILD=str(invalid)),
                                capture_output=True, text=True)
        assert result.returncode != 0 and 'remove ZIRAN_ANDROID_BUILD' in result.stderr
        assert not invalid.exists(), 'invalid override created another build directory'
        subprocess.run(command, env=dict(environment, ZIRAN_ANDROID_BUILD=str(stage)),
                       check=True, capture_output=True)

        holder = subprocess.Popen(['sh', '-eu', '-c', function +
                                   '\nprepare_build_directory\necho ready\nread -r release\n'],
                                  env=environment, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True)
        contender = None
        try:
            assert holder.stdout.readline().strip() == 'ready'
            sentinel = stage / 'assets'
            sentinel.mkdir()
            contender = subprocess.Popen(command, env=environment, stdout=subprocess.PIPE,
                                         stderr=subprocess.PIPE, text=True)
            assert not select.select([contender.stdout], [], [], 0.2)[0], 'second build bypassed lock'
            assert sentinel.exists(), 'waiting build modified staging before acquiring lock'
            holder.communicate('release\n', timeout=5)
            assert holder.returncode == 0
            output, error = contender.communicate(timeout=5)
            assert contender.returncode == 0, error
            assert output.strip() == str(stage) and not sentinel.exists()
            assert stage.stat().st_ino == inode
            assert all(path.read_bytes() == b'preserve' for path in preserved)
        finally:
            # Release the holder first; a waiting flock child inherits the
            # contender's output pipe until that lock becomes available.
            if holder.poll() is None:
                holder.communicate('release\n', timeout=5)
            for process in (contender, holder):
                if process is not None:
                    if process.poll() is None:
                        process.terminate()
                    process.communicate(timeout=5)
    print('PASS Android directory: stable target, preserved app artifacts, stale ABI cleanup, '
          'invalid override rejection and concurrent-build serialization')


if __name__ == '__main__':
    main()
