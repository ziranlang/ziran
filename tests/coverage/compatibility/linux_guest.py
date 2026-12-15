"""Run separately compiled i386, x32 and LP64 ZX hosts in a diskless Linux guest."""

from hashlib import sha256
import json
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


def sources():
    units = re.findall(r'^ZX_(?:CORE|POSIX_HOST) (?:\+|:)= (.+)$',
                       (ROOT / 'Makefile').read_text(), re.M)
    if not units:
        raise ValueError('Missing ZX runtime source list')
    return ' '.join(units).split() + ['src/zx/execute.c']


def build(command, directory, fs, source, abi, macro):
    cc = os.environ.get('CC', 'cc')
    args = shlex.split(os.environ.get(f'LINUX_CFLAGS_{abi}', ''))
    flags = [cc, '-m' + abi, *args, '-std=gnu11', '-O2', '-Isrc', '-static']
    case = directory / f'cases-{abi}.c'
    case.write_text(f'#define {macro} 1\n#define CASE_GUEST 1\n' + source.read_text())
    expanded = command([cc, '-E', '-P', '-nostdinc', '-Isrc/compiler/c99/include', case])
    expected = re.findall(r'record\(\s*"(\w+)"', expanded)
    image = fs / f'cases-{abi}.zx'
    command([ROOT / 'ziran', 'build', case, '--target', 'zx', '-o', image])
    emitted = directory / f'native-{abi}.c'
    command([ROOT / 'build/ziran-compile', 'emit-native', image, '-o', emitted])
    command([*flags, *sources(), 'src/zx/main.c', 'src/zx/launch.c', '-lm', '-ldl',
             '-o', fs / f'run-{abi}'])
    command([*flags, '-DZIRAN_NATIVE', *sources(), emitted, '-lm', '-ldl',
             '-o', fs / f'native-{abi}'])
    return expected


def measure_guest(command, directory, source):
    kernel = Path(os.environ.get('LINUX_KERNEL', '/boot/vmlinuz-' + platform.release()))
    busybox = Path(os.environ.get('LINUX_BUSYBOX', '/usr/bin/busybox'))
    if 'INTERP' in command(['readelf', '-l', busybox]):
        raise ValueError('Set LINUX_BUSYBOX to a static BusyBox binary')
    fs = directory / 'initramfs'
    for name in ['usr/bin', 'dev', 'sys', 'proc', 'tmp']:
        (fs / name).mkdir(parents=True)
    for name in ['busybox', 'usr/bin/true']:
        shutil.copy2(busybox, fs / name)
    (fs / 'init').write_text(INIT)
    (fs / 'init').chmod(0o755)
    expected = {abi: build(command, directory, fs, source, abi, macro)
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
    runs = {}
    for abi, names in expected.items():
        runs[abi] = {}
        for target in ['zx', 'native']:
            key = f'{abi} {target}'
            body = console.partition(f'BEGIN {key}\n')[2].partition(f'END {key}\n')
            if not body[1]:
                raise ValueError(f'Incomplete guest run {key}: {console[-1500:]}')
            rows = [json.loads(line) for line in body[0].splitlines()]
            if not names or [row['name'] for row in rows] != names or any(
                    row['passed'] not in (0, 1) or not row['detail'] for row in rows):
                raise ValueError(f'Guest results differ from declared cases for {key}')
            runs[abi][target] = rows
    metadata = dict(kernel_sha256=sha256(kernel.read_bytes()).hexdigest(),
                    busybox_sha256=sha256(busybox.read_bytes()).hexdigest())
    return runs, version[1], metadata
