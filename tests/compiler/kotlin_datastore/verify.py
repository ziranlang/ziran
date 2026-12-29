"""From the SDK run taskset -c 24 python3 tests/compiler/kotlin_datastore/verify.py."""
import os
from pathlib import Path
import re
import resource
import signal
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
# FTLC needs the portable runtime sources instead of the system compiler's archive.
PORTABLE = [path for path in (ROOT / 'zx-runtime/portable.mk').read_text().split()
            if path.endswith('.c')]
CACHE = Path(os.environ.get('GRADLE_USER_HOME', Path.home() / '.gradle')) / 'caches'


def android(directory):
    def jar(name, version='2.3.20', group='org.jetbrains.kotlin'):
        folder = CACHE / 'modules-2/files-2.1' / group / name / version
        path, = folder.glob(f'*/{name}-{version}.jar')
        return str(path)

    stdlib = jar('kotlin-stdlib')
    compiler = [stdlib, jar('kotlin-compiler-embeddable'), jar('kotlin-script-runtime'),
                jar('kotlin-reflect', '2.2.10'), jar('annotations', '13.0', 'org.jetbrains'),
                jar('kotlinx-coroutines-core-jvm', '1.8.0', 'org.jetbrains.kotlinx')]
    libraries = [stdlib, jar('kotlinx-coroutines-core-jvm', '1.10.2', 'org.jetbrains.kotlinx'),
                 jar('okio-jvm', '3.6.0', 'com.squareup.okio')]
    for artifact in ('core-okio-jvm', 'preferences-proto', 'preferences-external-protobuf'):
        libraries.append(jar('datastore-' + artifact, '1.1.7', 'androidx.datastore'))
    for artifact in ('core', 'preferences-core'):
        path, = CACHE.glob(f'8.13/transforms/*/transformed/datastore-{artifact}-release/jars/classes.jar')
        libraries.append(str(path))
    java = ['java', '-XX:ActiveProcessorCount=1', '-Xmx384m', '-cp']
    subprocess.run([*java, os.pathsep.join(compiler), 'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler',
                    '-no-stdlib', '-no-reflect', '-classpath', os.pathsep.join(libraries),
                    '-jvm-target', '17', '-d', directory, HERE / 'AndroidX.kt'], check=True)
    return [*java, os.pathsep.join([str(directory), *libraries]), 'AndroidXKt']


def host(directory):
    register = directory / 'register.c'
    register.write_text('''#include "zx/runtime.h"
void zx_files_register(ZxRuntime *, void *);
void zx_native_bind(ZxRuntime *runtime) { zx_files_register(runtime, NULL); }
''')
    runner = directory / 'run-datastore'
    subprocess.run([ROOT / 'tests/standalone-cc', '-std=c11', '-D_GNU_SOURCE', '-Isrc', register,
                    'tests/zx-image/run-native.c', 'modules/files/workspace-native.c',
                    'modules/files/writer-native.c', 'modules/files/workspace.c',
                    'modules/files/writer.c', 'src/zx/context.c', '-DZX_PORTABLE', *PORTABLE,
                    '-lm', '-ldl', '-lpthread', '-o', runner], cwd=ROOT, check=True)
    return runner


def sources(directory, minutes):
    sleep = ROOT.parents[1] / 'kryon/sleep/src/main/java/xyz/waozi/sleep'
    model = (sleep / 'Model.kt').read_text()
    activity = (sleep / 'MainActivity.kt').read_text()
    declarations = model[model.index('val Context.settings by'):model.index('val timeFormat:')]
    mapping = re.search(r'ctx\.settings\.data\.map \{[^}]+\}', activity)[0]
    edit = re.search(r'ctx\.settings\.edit \{[^}]+\}', activity)[0]
    package = 'package xyz.waozi.sleep\n'
    settings = directory / 'Model.kt'
    main = directory / 'MainActivity.kt'
    settings.write_text(package + '\n'.join(line for line in model.splitlines()
                                            if line.startswith('import androidx.datastore.'))
                        + '\n' + declarations)
    main.write_text(package + f'''
import androidx.datastore.preferences.core.edit
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.collect

class Context(val packageName: String)
fun main() {{
    val ctx = Context("xyz.waozi.sleep")
    val flow = {mapping}
    val cancel = flow.collect {{ println(it) }}
    val m = {minutes}
    {edit}
    cancel()
    flow.collect {{ println(it) }}
}}
''')
    return main, settings


def restrict_write():
    # Fail the provider's second chunk on the real filesystem.
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (65536, 65536))


def verify(directory):
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_DATA_HOME=str(directory))
    runner = host(directory)
    path = directory / 'ziran/libraries/xyz-waozi-sleep-datastore/preferences.preferences_pb'
    image = directory / 'test.zx'

    def compile_image(minutes):
        subprocess.run([ROOT / 'build/ziran-compile', 'source', *sources(directory, minutes),
                        '-o', image], cwd=ROOT, env=env, check=True, timeout=60)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], check=True, timeout=10)

    def zx(*expected):
        output = subprocess.check_output([runner, image], env=env, text=True, timeout=60)
        if output != ''.join(f'{n}\n' for n in expected):
            raise AssertionError((output, expected))

    def reject(limit=None):
        before = path.read_bytes()
        result = subprocess.run([runner, image], env=env, capture_output=True,
                                preexec_fn=limit, timeout=60)
        if result.returncode <= 0 or path.read_bytes() != before or list(path.parent.iterdir()) != [path]:
            raise AssertionError((result.returncode, result.stderr))

    compile_image(525)
    zx(480, 525, 525)
    zx(525, 525)
    jvm = android(directory)
    subprocess.run([*jvm, path, 'seed'], check=True, timeout=30)
    reject(restrict_write)
    with path.open('rb') as previous:
        original = previous.read()
        zx(-2147483648, 525, 525)
        previous.seek(0)
        if previous.read() != original or os.fstat(previous.fileno()).st_ino == path.stat().st_ino:
            raise AssertionError('DataStore did not atomically replace the file')
    subprocess.run([*jvm, path, '525'], check=True, timeout=30)
    compile_image(-123)
    zx(525, -123, -123)
    subprocess.run([*jvm, path, '-123'], check=True, timeout=30)
    path.write_bytes(original[:-1])
    reject()
    print('PASS Sleep Preferences DataStore on ZX and AndroidX JVM')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        verify(Path(tmp))
