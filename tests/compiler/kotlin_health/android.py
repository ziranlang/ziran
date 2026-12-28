"""Check the provider against the pinned AndroidX binaries in the Gradle cache."""
from pathlib import Path
import os
import sys
import fcntl
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[3]
CACHE = Path.home() / '.gradle/caches/modules-2/files-2.1'
SDK = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))


def library(group, artifact, version, directory, extension='jar'):
    source, = (CACHE / group / artifact / version).glob(f'*/{artifact}-{version}.{extension}')
    if extension == 'jar':
        return source
    jar = directory / (artifact + '.jar')
    with zipfile.ZipFile(source) as archive:
        jar.write_bytes(archive.read('classes.jar'))
    return jar


with tempfile.TemporaryDirectory() as temp:
    directory = Path(temp)
    jars = [SDK / 'platforms/android-36/android.jar',
            library('androidx.health.connect', 'connect-client', '1.1.0', directory, 'aar'),
            library('androidx.activity', 'activity', '1.10.1', directory, 'aar'),
            library("androidx.annotation", "annotation-jvm", "1.9.1", directory),
            library('org.jetbrains.kotlin', 'kotlin-stdlib', '2.3.20', directory),
            library('org.jetbrains.kotlinx', 'kotlinx-coroutines-core-jvm', '1.10.2', directory)]
    subprocess.run(['javac', '-proc:none', '-classpath', os.pathsep.join(map(str, jars)), '-d', directory,
                    ROOT / 'android/java/com/ziran/app/ResultHost.java',
                    ROOT / 'modules/host/health-connect/java/HealthConnect.java'], check=True)
    if '--moto' in sys.argv:
        here = Path(__file__).resolve().parent
        tools = SDK / 'build-tools/37.0.0'
        package = 'com.ziran.healthprobe'
        adb = ['adb', '-s', 'ZE2223BQZT']

        def run(*args, **kwargs):
            return subprocess.run(args, cwd=directory, check=True, timeout=120, text=True, **kwargs)

        run('javac', '-proc:none', '-classpath', os.pathsep.join(map(str, [directory, *jars])),
            '-d', directory, here / 'HealthProbe.java')
        run('jar', 'cf', 'provider.jar', 'com')
        run(tools / 'd8', '--thread-count', '2', '--min-api', '28', '--lib', jars[0],
            '--output', directory, 'provider.jar', *jars[1:])
        run(tools / 'aapt', 'package', '-M', here / 'AndroidManifest.xml', '-I', jars[0], '-F', 'probe.apk')
        run(tools / 'aapt', 'add', 'probe.apk', 'classes.dex')
        run(tools / 'apksigner', 'sign', '--ks', Path.home() / '.android/debug.keystore',
            '--ks-pass', 'pass:android', 'probe.apk')
        with (Path.home() / '.cache/harmony/moto.lock').open('a') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            assert package not in run(*adb, 'shell', 'pm', 'list', 'packages', package, capture_output=True).stdout
            run(*adb, 'install', 'probe.apk')
            try:
                result = run(*adb, 'shell', 'am', 'instrument', '-w', package + '/.HealthProbe', capture_output=True)
                print(result.stdout)
                assert 'status={"value":2}' in result.stdout and 'open={"error":"IllegalStateException"}' in result.stdout
            finally:
                run(*adb, 'uninstall', package)
