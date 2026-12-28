"""Run Kotlin Context and SharedPreferences through the native Linux service."""
from pathlib import Path
import subprocess
import tempfile

from check import ENV, HERE, ROOT, run


with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary).resolve()
    image = directory / 'preferences.zx'
    run('build/ziran-compile', 'source', HERE / 'Linux.kt', '-o', image)
    for package, count in [('org.ziranlang.settings', 0), ('org.ziranlang.settings', 1),
                           ('org.ziranlang.separate', 0), ('org.ziranlang.settings', 2)]:
        env = dict(ENV, ZIRAN_ANDROID_PACKAGE=package, XDG_DATA_HOME=str(directory))
        output = subprocess.run(['build/ziran-compile', 'run', image], cwd=ROOT, env=env,
                                stdout=subprocess.PIPE, check=True, text=True, timeout=60)
        assert output.stdout.splitlines() == [package, 'probe.db', str(count), 'saved'], output.stdout
    print('PASS Linux Kotlin package name, database path, typed preferences and cross-process persistence')

    image = directory / 'file-streams.zx'
    run('build/ziran-compile', 'source', HERE / 'FileStreams.kt', '-o', image)
    env = dict(ENV, ZIRAN_ANDROID_PACKAGE='org.ziranlang.streams', XDG_DATA_HOME=str(directory))
    output = subprocess.run(['build/ziran-compile', 'run', image], cwd=ROOT, env=env,
                            stdout=subprocess.PIPE, check=True, text=True, timeout=60)
    assert output.stdout.splitlines() == ['File streams passed'], output.stdout
    print('PASS Linux Kotlin private files and byte array streams')
