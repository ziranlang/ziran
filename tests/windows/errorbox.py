"""Exercise a detached runner without writing beside the SDK binaries."""
import shutil
import subprocess
from pathlib import Path


def run_error_box_tests(build_dir, work, cc, path, environment, wine):
    folder = work / 'error-box'
    folder.mkdir()
    for name in ('ziran-runw.exe', 'av_libglesv2.dll', 'libcurl-x64.dll', 'sqlite3.dll'):
        shutil.copyfile(build_dir / name, folder / name)
    (folder / 'invalid.zx').write_bytes(b'not a ZX image')
    prefix = ['wine'] if wine else []
    subprocess.run(prefix + [cc, '-Wall', '-Wextra', path(Path(__file__).with_suffix('.c')),
                             '-o', 'errorbox.exe'], cwd=folder, env=environment,
                   check=True, timeout=120)
    subprocess.run(prefix + [str(folder / 'errorbox.exe')], cwd=folder, env=environment,
                   check=True, timeout=120)
    log = folder / 'ziran-runw-errors.log'
    log.unlink()
    with (folder / 'stderr.txt').open('wb') as errors:
        result = subprocess.run(prefix + [str(folder / 'ziran-runw.exe'), 'invalid.zx'],
                                cwd=folder, env=environment, stderr=errors, timeout=30)
    assert result.returncode == 1 and not log.exists()
    assert b'ziran:' in (folder / 'stderr.txt').read_bytes()
