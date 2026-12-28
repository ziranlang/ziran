"""Run a portable Kotlin image with a deterministic asynchronous Health Connect host."""
import os
import sys
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def run(*args, **kwargs):
    return subprocess.run(args, cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                          timeout=60, check=True, **kwargs)


with tempfile.TemporaryDirectory() as temp:
    image = Path(temp) / 'health.zx'
    runner = Path(temp) / 'host'
    run('build/ziran-compile', 'source', HERE / 'Health.kt', '-o', image)
    run('cc', '-std=gnu11', '-Isrc', '-Imodules/host', HERE / 'register.c', 'tests/zx-image/run-native.c',
        'modules/host/services.c', 'modules/json/host.c', 'src/zx/context.c', 'build/libzx.a',
        '-lm', '-ldl', '-lpthread', '-o', runner)
    result = run(runner, image, stdout=subprocess.PIPE, text=True)
    assert result.stdout == '3\n2\n2\ntrue\nwatch\n2000\nphone\n63\ninserted\nnext\ndenied\n', result.stdout
    print('PASS Health Connect')
    if len(sys.argv) > 1:
        sync = Path(sys.argv[1]).resolve() / 'src/main/java/xyz/waozi/sleep/HealthSync.kt'
        run('build/ziran-compile', 'source', HERE / 'Sync.kt', sync, '-o', image)
        result = run(runner, image, stdout=subprocess.PIPE, text=True)
        assert result.stdout == '900000000\nImported 1 · Exported 1\n', result.stdout
        print('PASS production HealthSync.kt')
