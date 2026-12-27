"""Compare the Win64 LÖVE player and a Win64 ZX build on the same host."""

from contextlib import contextmanager
import hashlib
import os
from pathlib import Path, PureWindowsPath
import platform
import runpy
import shutil
import subprocess
import zipfile

from lib.platform import host_cpu, metadata
from love.toolchain import windows_tools
from upstream import artifact

ROOT = Path(__file__).resolve().parents[3]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').digest()


def build(folder, source, wine):
    compiler = ROOT / ('ziran' if wine else 'build/ziran-compile.exe')
    env = dict(os.environ)
    if wine:
        # Reuse the production game's checksummed UCRT64 dependency set and
        # import-closure resolver, including the Windows font configuration.
        tools = runpy.run_path(str(ROOT / '../../waozi/shovey/scripts/windows.py'))
        sysroot, resolver = tools['prepare']()
        cc, objdump = tools['prepare_compiler']()
        env.update(ZIRAN_WINDOWS_CC=str(cc), ZIRAN_WINDOWS_PKG_CONFIG=str(resolver))
        # The POSIX driver invokes clang from PATH unless explicitly configured.
        env['ZIRAN_CLANG'] = env.get('ZIRAN_CLANG') or 'clang'
    toolchain = windows_tools(env)
    env.update({name: str(path) for name, path in toolchain.items()})
    before_tools = {name: digest(path) for name, path in toolchain.items()}
    image = folder / 'comparison.zx'
    exe = folder / 'comparison.exe'
    subprocess.run([compiler, 'build', source, '--target', 'zx', '-o', image],
                   cwd=ROOT, check=True, env=env, timeout=180)
    binary = ROOT / os.environ.get('BUILD_DIR', 'build') / 'ziran-compile' if wine else compiler
    before = digest(binary)
    subprocess.run([compiler, 'build', image, '--sdk-from', source, '--target', 'windows', '-o', exe],
                   cwd=ROOT, check=True, env=env, timeout=900)
    if digest(binary) != before:
        raise ValueError('The Windows build compiler changed during linking')
    if wine:
        for path, relative in tools['runtime_files'](exe, sysroot, str(objdump)):
            destination = folder / relative
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, destination)
    for name, path in toolchain.items():
        if digest(path) != before_tools[name]:
            raise ValueError(f'{name} changed during the Windows build')
    return image, exe, binary, toolchain


@contextmanager
def prepare(folder, source, archive, args):
    wine = args.wine
    if wine == (os.name == 'nt'):
        raise ValueError('Use native Windows or explicitly select --wine from Linux')
    win64 = artifact(folder / 'love-win64.zip',
                     'https://github.com/love2d/love/releases/download/11.5/love-11.5-win64.zip',
                     'ba6e56be2685e53c817749c4a5007f51137136fe5a3ab64920508babc2e74369',
                     os.getenv('LOVE_WINDOWS_ZIP'))
    with zipfile.ZipFile(win64) as release:
        release.extractall(folder)
    love = folder / 'love-11.5-win64/lovec.exe'
    image, zx, compiler, toolchain = build(folder, source, wine)
    env = dict(os.environ, ALSOFT_DRIVERS='null')
    details = {'platform': metadata('windows', execution='wine' if wine else 'native'),
               'cpu': host_cpu(), 'system': platform.platform(), 'filesystem': 'Windows AppData'}
    if wine:
        env.update(WINEPREFIX=str(folder / 'wine'), WINEARCH='win64', WINEDEBUG='-all',
                   LIBGL_ALWAYS_SOFTWARE='1', LP_NUM_THREADS='2')
        details['wine'] = subprocess.check_output(['wine', '--version'], text=True, env=env).strip()
    else:
        save = Path(env['APPDATA']) / 'LOVE/ziran-love-benchmark'
        if save.exists():
            raise ValueError(f'Refusing to overwrite an existing save directory at {save}')

    def launch(runtime, pair):
        command = [love, 'Z:' + archive.as_posix() if wine else archive] if runtime == 'love' else [zx]
        if wine:
            command.insert(0, 'wine')
        text = subprocess.check_output(command, cwd=folder, env=env, timeout=180, text=True,
                                       encoding='utf-8', errors='replace')
        return text, lambda path: PureWindowsPath(path).match('LOVE/ziran-love-benchmark')

    try:
        yield details, {'love-win64.zip': win64, 'lovec.exe': love, compiler.name: compiler,
                        'comparison.zx': image, 'comparison.exe': zx,
                        'toolchain.py': Path(__file__).with_name('toolchain.py'), **toolchain}, launch
    finally:
        if wine:
            # The prefix belongs exclusively to this run. Wait for its services
            # before the temporary directory and its virtual disk disappear.
            subprocess.run(['wineserver', '-k'], env=env, check=False, timeout=20)
            subprocess.run(['wineserver', '-w'], env=env, check=True, timeout=60)
        elif save.is_dir() and not any(save.iterdir()):
            save.rmdir()
