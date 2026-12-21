"""Run separately compiled i386, x32 and LP64 ZX hosts in a diskless Linux guest."""

from hashlib import sha256
import json
import lzma
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[3]
ABIS = {'64': 'CASE_LP64', '32': 'CASE_I386', 'x32': 'CASE_X32'}
INIT = '''#!/busybox sh
set -e
/busybox mount -t proc proc /proc
/busybox mount -t sysfs sys /sys
/busybox mount -t devtmpfs dev /dev
/busybox mount -t tmpfs tmpfs /tmp
/busybox ip link set lo up
/busybox mkdir /dev/pts /volume
/busybox mount -t devpts devpts /dev/pts
/busybox sh /modules.sh
/busybox dd if=/quota.img of=/dev/ram0 bs=1M 2>/dev/null
/busybox mount -t ext4 /dev/ram0 /volume
/busybox mkswap /dev/ram1 >/dev/null
export GLIBC_TUNABLES=glibc.pthread.rseq=0
echo "KERNEL $(/busybox uname -r)"
for abi in 64 32 x32; do
    for target in zx native; do
        echo "BEGIN $abi $target"
        /busybox mkdir /tmp/$abi-$target
        cd /tmp/$abi-$target
        if [ "$target" = zx ]; then
            /busybox timeout 30 /busybox setsid /run-$abi /cases-$abi.zx
        else
            /busybox timeout 30 /busybox setsid /native-$abi
        fi
        echo "END $abi $target"
    done
done
/busybox poweroff -f
'''


def prepare_guest(fs):
    """Build disposable volumes and copy only the guest kernel's distro modules."""
    release = os.environ.get('LINUX_MODULES_RELEASE', platform.release())
    root = os.environ.get('LINUX_MODULES_ROOT', '/')
    modules = {}
    for name in ('brd', 'quota_v2', 'ext4', 'ts_kmp'):
        deps = subprocess.check_output(['/usr/sbin/modprobe', '-d', root, '--set-version', release,
                                        '--show-depends', name], text=True)
        for line in deps.splitlines():
            if not line.startswith('insmod '):
                continue
            path = Path(line.split()[1])
            data = lzma.decompress(path.read_bytes()) if path.suffix == '.xz' else path.read_bytes()
            file = path.name.removesuffix('.xz')
            (fs / file).write_bytes(data)
            modules[file] = sha256(data).hexdigest()
    commands = ['set -e']
    for file in modules:
        if file != 'ts_kmp.ko':
            args = ' rd_nr=2 rd_size=32768' if file == 'brd.ko' else ''
            commands.append(f'/busybox insmod /{file}{args}')
    (fs / 'modules.sh').write_text('\n'.join(commands) + '\n')
    subprocess.run(['/usr/sbin/mkfs.ext4', '-q', '-F', '-O', 'quota',
                    '-E', 'lazy_itable_init=0,lazy_journal_init=0', fs / 'quota.img', '32M'],
                   check=True, capture_output=True)
    return modules


def sources(*, native=True):
    units = re.findall(r'^ZX_(?:CORE|POSIX_HOST|JSON_HOST) (?:\+|:)= (.+)$',
                       (ROOT / 'Makefile').read_text(), re.M)
    if not units:
        raise ValueError('Missing ZX runtime source list')
    runtime = ' '.join(units).split() + ['src/zx/execute.c']
    if native:
        runtime.extend(['src/zx/compiled.c', 'src/zx/compiled_main.c'])
    return runtime


def case_source(source, abi, macro, entries):
    names = [entry.split(':')[1].split('=')[0] for entry in entries if entry.startswith(abi + ':')]
    if not names or not all(re.fullmatch(r'\w+', name) for name in names):
        raise ValueError(f'Invalid Linux {abi} names')
    table = ', '.join(json.dumps(name) for name in names)
    numbers = ', '.join(re.search(r'(\d+)\)?$', entry)[1] for entry in entries if entry.startswith(abi + ':'))
    return (f'#define {macro} 1\n#define CASE_GUEST 1\n'
            f'#define GUEST_ABI_NAMES {table}\n#define GUEST_ABI_NUMBERS {numbers}\n#define GUEST_ABI_COUNT {len(names)}\n'
            + source.read_text())


def build(command, directory, fs, source, abi, macro, entries):
    cc = os.environ.get('CC', 'cc')
    args = shlex.split(os.environ.get(f'LINUX_CFLAGS_{abi}', ''))
    flags = [cc, '-m' + abi, *args, '-std=gnu11', '-O2', '-Isrc', '-static']
    case = directory / f'cases-{abi}.c'
    case.write_text(case_source(source, abi, macro, entries))
    expanded = command([cc, '-E', '-P', '-nostdinc', '-Isrc/compiler/frontends/c99/include', case])
    expected = re.findall(r'record\(\s*"(\w+)"', expanded)
    image = fs / f'cases-{abi}.zx'
    command([ROOT / 'ziran', 'build', case, '--target', 'zx', '-o', image])
    ir = directory / f'native-{abi}.ll'
    obj = directory / f'native-{abi}.o'
    command([ROOT / 'build/ziran-compile', 'emit-native', image, '-o', ir])
    command(['clang', '-m' + abi, '-c', '-O2', '-Wno-override-module', ir, '-o', obj])
    command([*flags, *sources(native=False), 'src/zx/main.c', 'src/zx/launch.c', '-lm', '-ldl',
             '-o', fs / f'run-{abi}'])
    command([*flags, '-DZIRAN_NATIVE', obj, *sources(), '-lm', '-ldl',
             '-o', fs / f'native-{abi}'])
    return expected


def measure_guest(command, directory, source, entries):
    kernel = Path(os.environ.get('LINUX_KERNEL', '/boot/vmlinuz-' + platform.release()))
    busybox = Path(os.environ.get('LINUX_BUSYBOX', '/usr/bin/busybox'))
    if 'INTERP' in command(['readelf', '-l', busybox]):
        raise ValueError('Set LINUX_BUSYBOX to a static BusyBox binary')
    fs = directory / 'initramfs'
    for name in ['usr/bin', 'dev', 'sys', 'proc', 'tmp']:
        (fs / name).mkdir(parents=True)
    for name in ['busybox', 'usr/bin/true']:
        shutil.copy2(busybox, fs / name)
    modules = prepare_guest(fs)
    (fs / 'init').write_text(INIT)
    (fs / 'init').chmod(0o755)
    expected = {abi: build(command, directory, fs, source, abi, macro, entries)
                for abi, macro in ABIS.items()}
    archive = directory / 'initramfs.cpio'
    paths = sorted(str(file.relative_to(fs)) for file in fs.rglob('*'))
    with archive.open('wb') as output:
        subprocess.run(['cpio', '--quiet', '-o', '-H', 'newc'], cwd=fs, check=True,
                       input=('\n'.join(paths) + '\n').encode(), stdout=output)
    console = command(['qemu-system-x86_64', '-accel', 'kvm', '-cpu', 'host',
                       '-m', '512', '-nodefaults', '-no-reboot', '-display', 'none',
                       '-serial', 'stdio', '-kernel', kernel, '-initrd', archive,
                       '-append', 'console=ttyS0 quiet panic=-1 syscall.x32=y'])
    version = re.search(r'^KERNEL (\S+)$', console, re.M)
    if not version:
        raise ValueError('Linux guest did not boot: ' + console[-1000:])
    runs, dispatch, comparisons = {}, {}, {}
    for abi, names in expected.items():
        runs[abi] = {}
        for target in ['zx', 'native']:
            key = f'{abi} {target}'
            body = console.partition(f'BEGIN {key}\n')[2].partition(f'END {key}\n')
            if not body[1]:
                raise ValueError(f'Incomplete guest run {key}: {console[-1500:]}')
            output = [json.loads(line) for line in body[0].splitlines()]
            rows = [row for row in output if 'name' in row]
            calls = [row for row in output if 'dispatch' in row]
            pinned = [entry for entry in entries if entry.startswith(abi + ':')]
            if len(output) != len(rows) + len(pinned) or len(calls) != len(pinned):
                raise ValueError(f'Incomplete dispatch results for {key}')
            for entry, call in zip(pinned, calls):
                name, number = entry.split(':')[1].split('=')
                expected_number = int(re.fullmatch(r'(?:\(__X32_SYSCALL_BIT \+ )?(\d+)\)?', number)[1])
                if call['dispatch'] != name or call['number'] != expected_number:
                    raise ValueError(f'Incorrect kernel dispatch for {key} {entry}: {call}')
                dispatch.setdefault(entry, {})[target] = call['number']
                if 'named' in call:
                    comparisons.setdefault(entry, {})[target] = dict(named=call['named'], numeric=call['numeric'])
            if not names or [row['name'] for row in rows] != names or any(
                    row['passed'] not in (0, 1) or not row['detail'] for row in rows):
                raise ValueError(f'Guest results differ from declared cases for {key}')
            runs[abi][target] = rows
    metadata = dict(modules=modules, probe_wait_status=comparisons, kernel_sha256=sha256(kernel.read_bytes()).hexdigest(),
                    busybox_sha256=sha256(busybox.read_bytes()).hexdigest())
    return runs, version[1], metadata, dispatch
