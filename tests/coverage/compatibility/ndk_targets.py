"""Build static Android references and measure them on matching physical CPUs."""

from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from time import perf_counter_ns
from uuid import uuid4

X86 = 'i686-linux-android'
X64 = 'x86_64-linux-android'
ARM = 'arm-linux-androideabi'
ARM64 = 'aarch64-linux-android'
HOST = (X86, X64)
ARCHIVES = {
    X86: {
        'libm.a': '50487b580fd93917d3e7dab7ff6a3ab541d82a6b71088de120256c59eb909a16',
        'libc.a': 'fb3323866c8ba817a104b5e072320a76a3c8c1a4283818e2e6f46103db97b732',
        'libclang_rt.builtins-i686-android.a': '3277ab2c9c7db28e5367a2f3a3bba336207596a76242e8ffc97dcdd6cddd6c92',
    },
    X64: {
        'libm.a': '738000a19883f89e0e6767090625532e89d876487414eeb77f7d454d1dbe5d65',
        'libc.a': 'be982fead4075f4bfc5c545696e551d8c19a838a6ed5697f350169362be302aa',
        'libclang_rt.builtins-x86_64-android.a': '82419d3e4735288342b2042c7418c3f49e352a721f43ce3966918a835580326a',
    },
    ARM64: {
        'libm.a': 'dd99450402f54803dd03cef5f4c5243d07154e392c1991c95377f50681ee36cd',
        'libc.a': 'de7c0e37b3b16392937ca3bec76a7f4acbe3df65585b0bdbce4d1616b6d085e8',
        'libclang_rt.builtins-aarch64-android.a': '9c94855d5c2e6db3797dc4b45fc4122927bd508944ac8ca4f4519c68a58f2ab1',
    },
    ARM: {
        'libm.a': '5a6c8f66cb70a7ee4a1fbe881a7a7a2b728cd3c9cce3918e4914588d17945c15',
        'libc.a': 'cc996d4fcc2561a6eabc685e82120e45e6c4394c62a529e43e4c8da9181866a7',
        'libclang_rt.builtins-arm-android.a': 'e5c3aaa24cd139d04a9ddd66d48439d52d95ece837bb47481a76c2f2e0aec402',
    },
}


def archives(tools, abi):
    for name in ARCHIVES[abi]:
        base = tools / ('lib/clang/19/lib/linux' if name.startswith('libclang') else 'sysroot/usr/lib/' + abi)
        yield base / name


def exported_name(abi, name):
    # The LP32 NDK arpa/nameser.h redirects the ns_* functions to __ns_*.
    # Keep public spellings in the shared C program and only use the exact
    # ABI spelling for ELF validation and the library inventory.
    # The four operator new signatures encode size_t as unsigned int on
    # LP32 and unsigned long on LP64. Avoid rewriting unrelated overloads.
    if abi in (X86, ARM) and name in ('_Znwm', '_Znam', '_ZnwmRKSt9nothrow_t', '_ZnamRKSt9nothrow_t'):
        return name[:4] + 'j' + name[5:]
    if abi in (X86, ARM) and name.startswith('ns_'):
        return '__' + name
    return name


def exported_names(abi, names):
    exports = {exported_name(abi, name): name for name in names}
    if len(exports) != len(names):
        raise ValueError(f'Ambiguous NDK symbol for {abi}')
    return exports


def build(tools, abi, source, names):
    """Require real calls before linking, and their definitions in the static ELF."""
    target = 'armv7a-linux-androideabi' if abi == ARM else abi
    compiler = [tools / 'bin/clang', '--target=' + target + '35']
    obj = source.parent / (abi + '.o')
    binary = source.parent / abi
    subprocess.run([*compiler, '-std=c99', '-O2', '-fno-builtin', '-c', source, '-o', obj], check=True)
    subprocess.run([*compiler, '-static', obj, '-lm', '-o', binary], check=True)

    def symbols(file, flag):
        return set(subprocess.check_output([tools / 'bin/llvm-nm', '--format=just-symbols', flag, file],
                                           text=True).splitlines())

    missing = exported_names(abi, names).keys() - (symbols(obj, '--undefined-only') & symbols(binary, '--defined-only'))
    if missing:
        raise ValueError(f'{abi} missing NDK calls: {sorted(missing)}')
    headers = subprocess.check_output([tools / 'bin/llvm-readelf', '-l', binary], text=True)
    if 'INTERP' in headers or 'DYNAMIC' in headers:
        raise ValueError(f'{abi} requires dynamic libraries')
    return binary


def launches(commands, samples, observe=None):
    outputs = {}
    timings = {key: [] for key in commands}
    order = list(commands)
    for round_index in range(samples + 1):
        for key in order:
            start = perf_counter_ns()
            if observe is None:
                text = subprocess.check_output(commands[key], text=True, timeout=30)
            else:
                text = observe(commands[key])
            elapsed = perf_counter_ns() - start
            if not round_index:
                outputs[key] = text
            elif text != outputs[key]:
                raise ValueError(f'Non-repeatable output from {key}')
            else:
                timings[key].append(elapsed)
        if round_index:
            order = order[1:] + order[:1]
    return outputs, timings


def host_runs(binaries, runner, image, native, samples, *, observer=None):
    # 32-bit Bionic pthread_mutex_t requires PIDs below 65536. Enter one
    # private PID namespace before timing, without changing the host PID limit.
    command = ['unshare', '--user', '--map-current-user', '--pid', '--fork',
               sys.executable, '-B', __file__, str(samples), *[binaries[abi] for abi in HOST], runner, image, native]
    if observer is not None:
        if observer not in ('cxxabi', 'assertions'):
            raise ValueError(f'Unknown NDK child observer: {observer}')
        command.append('--observe-' + observer)
    # The reference opens relative filenames. Isolate them from the checkout
    # and use the same fixed POSIX timezone and environment probe on every CPU.
    env = dict(os.environ, TZ='UTC0', ZIRAN_NDK_TEST='api35')
    env.pop('ZIRAN_NDK_ABSENT', None)
    with tempfile.TemporaryDirectory(prefix='ndk-files-') as work:
        result = subprocess.check_output(command, cwd=work, env=env, text=True, timeout=120)
        if any(Path(work).iterdir()):
            raise ValueError('NDK reference left files behind')
    return json.loads(result)


def lock_device(lock, timeout=300):
    # Queue on the same open file description used by other Moto tests.
    # The parent keeps the lock through remote cleanup after flock exits.
    fd = lock.fileno()
    subprocess.run(['flock', '--exclusive', '--timeout', str(timeout), str(fd)],
                   pass_fds=(fd,), check=True)


def moto_runs(binary, samples):
    """Use the shared physical Moto only during the explicitly requested probe."""
    serial = 'ZE2223BQZT'
    adb = ['adb', '-s', serial]
    work = '/data/local/tmp/ziran-ndk-' + uuid4().hex
    remote = work + '/probe'

    def shell(*args):
        return subprocess.check_output([*adb, 'shell', *args], text=True, timeout=20).strip()

    with (Path.home() / '.cache/harmony/moto.lock').open('a') as lock:
        lock_device(lock)
        if shell('getprop', 'ro.serialno') != serial or shell('getprop', 'ro.kernel.qemu') == '1':
            raise RuntimeError('Expected the attached Moto e6 play')
        abi = shell('getprop', 'ro.product.cpu.abi')
        api = int(shell('getprop', 'ro.build.version.sdk'))
        if abi != 'armeabi-v7a':
            raise RuntimeError(f'Unexpected device ABI: {abi}')
        shell('mkdir', '-m', '700', work)
        try:
            subprocess.run([*adb, 'push', binary, remote], stdout=subprocess.DEVNULL, check=True, timeout=30)
            shell('chmod', '700', remote)
            if shell('sha256sum', remote).split()[0] != sha256(binary.read_bytes()).hexdigest():
                raise ValueError('NDK probe changed in transit')
            command = f'cd {work} && unset ZIRAN_NDK_ABSENT && TZ=UTC0 ZIRAN_NDK_TEST=api35 ./probe'
            outputs, times = launches({ARM: [*adb, 'shell', command]}, samples)
            if shell('ls', '-A', work) != 'probe':
                raise ValueError('NDK reference left files on Moto')
        finally:
            # The random, mode-0700 directory belongs to this invocation.
            # Failed path probes can leave nested directories and symlinks.
            shell('rm', '-rf', work)
            shell('test', '!', '-e', work)
    return outputs, times, dict(abi=abi, api=api, model='Moto e6 play')


if __name__ == '__main__':
    observe = None
    if sys.argv[-1] in ('--observe-cxxabi', '--observe-assertions'):
        import resource
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        if sys.argv[-1] == '--observe-assertions':
            from ndk_assertions import observe_exit
        else:
            from ndk_cxxabi import observe_exit
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        observe = observe_exit
        sys.argv.pop()
    _, count, x86, x64, runner, image, native = sys.argv
    print(json.dumps(launches({X86: [x86], X64: [x64], 'zx': [runner, image], 'native': [native]}, int(count), observe)))
