"""Exercise Sleep's Bluetooth, recording, preference and broadcast calls with ZX and Android's SDK declarations.

The unconfigured Linux host must reject Android reads and writes. linux.py
checks the native provider with an explicit app identity. The device image uses
private files, preferences, the test receiver and read-only Bluetooth state.
"""
import argparse
import os
import re
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
# FTLC needs the portable runtime sources instead of the system compiler's archive.
PORTABLE = [path for path in (ROOT / 'zx-runtime/portable.mk').read_text().split()
            if path.endswith('.c')]
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))
# A parent APK build may export its package ID. This probe requires an
# unconfigured host and must never read or edit the caller's preferences.
ENV.pop('ZIRAN_ANDROID_PACKAGE', None)


def run(*args, **kwargs):
    return subprocess.run(args, check=True, cwd=ROOT, env=ENV, timeout=90, **kwargs)


def android_compile(directory, *sources):
    cache = Path(os.environ.get('GRADLE_USER_HOME', Path.home() / '.gradle')) / 'caches/modules-2/files-2.1'
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))

    def jar(name, version='2.3.20', group='org.jetbrains.kotlin'):
        path, = (cache / group / name / version).glob(f'*/{name}-{version}.jar')
        return str(path)

    stdlib = jar('kotlin-stdlib')
    compiler = [stdlib, jar('kotlin-compiler-embeddable'), jar('kotlin-script-runtime'),
                jar('kotlin-reflect', '2.2.10'), jar('annotations', '13.0', 'org.jetbrains'),
                jar('kotlinx-coroutines-core-jvm', '1.8.0', 'org.jetbrains.kotlinx')]
    libraries = [stdlib, jar('kotlinx-coroutines-core-jvm', '1.10.2', 'org.jetbrains.kotlinx'),
                 str(sdk / 'platforms/android-35/android.jar')]
    run('java', '-XX:ActiveProcessorCount=1', '-Xmx384m', '-cp', os.pathsep.join(compiler),
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-classpath', os.pathsep.join(libraries), '-jvm-target', '17', '-d', directory, *sources)
    print('PASS Kotlin/JVM compilation against Android API 35')


def host(directory):
    binary = directory / 'private-host'
    run(ROOT / 'tests/standalone-cc', '-std=gnu11', '-Isrc', '-Imodules/host',
        HERE / 'register.c', 'tests/zx-image/run-native.c',
        'modules/private-storage/posix.c', 'modules/host/services.c', 'modules/json/host.c',
        'src/zx/context.c', '-DZX_PORTABLE', *PORTABLE, '-lm', '-ldl', '-lpthread', '-o', binary)
    return binary


def declarations(package):
    automation = (package / 'Automation.kt').read_text()
    start = automation.index('    private fun prefs(')
    end = automation.index('    fun emit(', start)
    action = next(line for line in automation.splitlines() if 'private const val action =' in line)
    send = automation.index('context.sendBroadcast(', end)
    submitted = automation.index('\n', automation.index('message.timestamp))', send))
    settings = '''package xyz.waozi.sleep
import android.app.Application
import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.update

class ProbeApp : Application()
val Context.app get() = applicationContext as ProbeApp
val Context.options get() = getSharedPreferences("settings_probe", Context.MODE_PRIVATE)
fun SharedPreferences.gain() = getFloat("Rain", 0f)
object Automation {
    internal val results = MutableStateFlow<Map<AutomationChannel, String>>(emptyMap())
''' + automation[start:end] + '}\n'
    broadcast = '''package xyz.waozi.sleep
import android.content.Context
import android.content.Intent

object Events {
''' + action + '''
    internal fun broadcast(context: Context, rule: AutomationRule, message: AutomationMessage) {
        ''' + automation[send:submitted] + '''
    }
}
'''
    return settings, broadcast


def recording_sources(package, directory):
    model = (package / 'Model.kt').read_text()
    start = model.index('data class Night(')
    night = model[start:model.index('\n}', start) + 2]
    night = re.sub(r'@PrimaryKey |@ColumnInfo\([^)]*\) ', '', night)
    now = next(line for line in model.splitlines() if line.startswith('fun now('))
    rows = directory / 'RecordingRows.kt'
    rows.write_text('package xyz.waozi.sleep\n' + now + '\n' + night + '\n')
    return [rows, package / 'Heart.kt', package / 'NoiseLog.kt', package / 'RecordingLog.kt',
            package / 'SnoreCandidates.kt', HERE / 'Recordings.kt']


def check(app, device):
    package = app / 'src/main/java/xyz/waozi/sleep'
    rules = package / 'AutomationRules.kt'
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        shared = directory / 'Settings.kt'
        events = directory / 'Events.kt'
        settings, broadcast = declarations(package)
        shared.write_text(settings)
        events.write_text(broadcast)
        files = [*recording_sources(package, directory), package / 'PcmTransfer.kt',
                 HERE / 'Bluetooth.kt', HERE / 'Audio.kt']
        android_compile(directory, shared, events, rules, *files, HERE / 'Device.kt', HERE / 'Unavailable.kt')
        runner = host(directory)
        image = directory / 'settings.zx'
        desktop = [shared, rules, events, *files, HERE / 'Unavailable.kt']
        for sources in (desktop, desktop[::-1]):
            run('build/ziran-compile', 'source', *sources, '-o', image)
            actual = run(runner, image, capture_output=True, text=True).stdout.splitlines()
            expected = ['true', '0', 'private mode', 'read failed', 'apply failed',
                        'commit failed', 'database failed', 'package unavailable', 'files unavailable', '1', '-1', 'false',
                        'broadcast unavailable', 'package required', 'Bluetooth unavailable',
                        'clock unavailable', 'heart chart', 'binary output']
            if actual != expected:
                raise RuntimeError(f'Unexpected host output {actual!r}')
        print('PASS Android identity, types and unavailable services in both source orders')
        sources = [shared, rules, events, *files, HERE / 'Device.kt']
        for order in (sources[::-1], sources):
            run('build/ziran-compile', 'source', *order, '-o', device or image)
        print('PASS compiled Android preferences, Bluetooth and broadcasts (device execution separate)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--device-image', type=Path)
    args = parser.parse_args()
    check(args.sleep.resolve(), args.device_image.resolve() if args.device_image else None)
