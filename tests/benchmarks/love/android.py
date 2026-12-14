"""Package the two production Android runtimes for an explicit development device."""

from contextlib import contextmanager, ExitStack
import os
from pathlib import Path
import re
import subprocess
import time
import zipfile

from lib.platform import metadata
from upstream import artifact

HERE = Path(__file__).resolve().parent
APPS = {
    'love': ('org.ziranlang.benchmarks.lovestock', 'org.love2d.android.GameActivity'),
    'zx': ('org.ziranlang.benchmarks.lovezx', 'com.ziran.app.LoveActivity'),
}


def stock(folder, archive, abi):
    # Keep the release DEX, native libraries and resource IDs. A separate
    # debuggable manifest lets adb read only this temporary app's save file.
    sdk = Path(os.getenv('ANDROID_SDK_ROOT') or os.getenv('ANDROID_HOME') or Path.home() / 'Android/Sdk')
    tools = max((sdk / 'build-tools').glob('[0-9]*'), key=lambda p: tuple(map(int, re.findall(r'\d+', p.name))))
    jar = max((sdk / 'platforms').glob('android-*/android.jar'),
              key=lambda p: tuple(map(int, re.findall(r'\d+', p.parent.name))))
    embed = artifact(folder / 'embed.apk',
                     'https://github.com/love2d/love-android/releases/download/11.5/love-11.5-android-embed-norecording.apk',
                     'c9d28a1e603b6b6067bf5abf16239e566e1c492c034e7da6c05f1f14f4f9b117',
                     os.getenv('LOVE_ANDROID_APK'))
    base = folder / 'base.apk'
    subprocess.run([tools / 'aapt2', 'link', '-I', jar, '--manifest', HERE / 'AndroidManifest.xml',
                    '-o', base], check=True)
    unsigned = folder / 'unsigned.apk'
    with zipfile.ZipFile(unsigned, 'w') as apk, zipfile.ZipFile(embed) as release, zipfile.ZipFile(base) as app:
        apk.writestr('AndroidManifest.xml', app.read('AndroidManifest.xml'))
        for entry in release.infolist():
            if entry.filename in ('classes.dex', 'resources.arsc') or entry.filename.startswith(('res/', f'lib/{abi}/')):
                apk.writestr(entry, release.read(entry))
        apk.write(archive, 'assets/comparison.love')
        # The embed activity opens the APK asset root. Mount the exact same
        # .love archive used on desktop before running its entry point.
        apk.writestr('assets/main.lua', 'assert(love.filesystem.mount(love.filesystem.newFileData("comparison.love"), "game"))\n'
                     'assert(love.filesystem.load("game/main.lua"))()\n')
    aligned = folder / 'aligned.apk'
    output = folder / 'love.apk'
    subprocess.run([tools / 'zipalign', '4', unsigned, aligned], check=True)
    subprocess.run([tools / 'apksigner', 'sign', '--ks', Path.home() / '.android/debug.keystore',
                    '--ks-key-alias', 'androiddebugkey', '--ks-pass', 'pass:android',
                    '--key-pass', 'pass:android', '--out', output, aligned], check=True)
    return output


class Device:
    def __init__(self, serial):
        self.serial = serial

    def adb(self, *args, check=True):
        proc = subprocess.run(['adb', '-s', self.serial, *args], timeout=90, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if check and proc.returncode:
            raise RuntimeError(f'adb {args[0]} failed: {proc.stdout.strip()}')
        return proc.stdout.strip()

    def prop(self, key):
        return self.adb('shell', 'getprop', key)

    def require_unused(self, package):
        if f'package:{package}' in self.adb('shell', 'pm', 'list', 'packages', '-u', package).splitlines():
            raise ValueError(f'Development device already has {package} or its saved data')

    @contextmanager
    def install(self, runtime, apk):
        package, _ = APPS[runtime]
        self.require_unused(package)
        if 'Success' not in self.adb('install', '-t', apk).splitlines():
            raise RuntimeError(f'Could not confirm installation of {package}')
        try:
            yield
        finally:
            self.adb('uninstall', package)
            self.require_unused(package)

    def launch(self, runtime, pair):
        package, activity = APPS[runtime]
        self.adb('shell', 'am', 'force-stop', package)
        category = 'save' if runtime == 'love' else 'love'
        path = f'files/{category}/ziran-love-benchmark/results.tsv'
        self.adb('shell', 'am', 'start', '-n', f'{package}/{activity}')
        limit = time.monotonic() + 120
        while time.monotonic() < limit:
            time.sleep(0.5)
            text = self.adb('exec-out', 'run-as', package, 'cat', path, check=False)
            if '\nFINISHED\t' in text:
                self.adb('shell', 'run-as', package, 'rm', path)
                return text, lambda save: (save + '/results.tsv').endswith(f'/{package}/{path}')
        raise TimeoutError(f'{package} did not finish pair {pair + 1}')


@contextmanager
def prepare(folder, source, archive, args):
    device = Device(args.serial)
    for package, _ in APPS.values():
        device.require_unused(package)
    abi = device.prop('ro.product.cpu.abi')
    if abi not in ('armeabi-v7a', 'arm64-v8a'):
        raise ValueError(f'LÖVE 11.5 Android embed does not ship {abi}')
    model = device.prop('ro.product.model')
    details = {'platform': metadata('android', device=model, arch=abi),
               'cpu': device.prop('ro.board.platform'), 'filesystem': 'App-private storage',
               'system': 'Android ' + device.prop('ro.build.version.release')}
    zx = folder / 'zx.apk'
    env = dict(os.environ, ZIRAN_ANDROID_PACKAGE=APPS['zx'][0], ZIRAN_ANDROID_ABIS=abi,
               ZIRAN_ANDROID_APK=str(zx), ZIRAN_ANDROID_BUILD=str(folder / 'build'))
    subprocess.run(['sh', 'android/build.sh', 'build', source], cwd=HERE.parents[2],
                   env=env, check=True, timeout=1800)
    love = stock(folder, archive, abi)
    with ExitStack() as apps:
        for runtime, apk in [('love', love), ('zx', zx)]:
            apps.enter_context(device.install(runtime, apk))
        files = {'love.apk': love, 'zx.apk': zx, 'embed.apk': folder / 'embed.apk',
                 'AndroidManifest.xml': HERE / 'AndroidManifest.xml'}
        yield details, files, device.launch
