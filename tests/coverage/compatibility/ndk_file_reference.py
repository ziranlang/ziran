"""Check Bionic file semantics and fixture cleanup without claiming executor coverage."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
from ndk_children import observe
import ndk_checked_failures as checked
import ndk_files as files
import ndk_fdsan_cases
import ndk_io
import ndk_storage_cases
import ndk_temp_cases
import ndk_transfer_cases
import ndk_xattr_cases
import ndk_canonical_cases
import ndk_targets as targets


def invalid_calls():
    # Sizes exceed the advertised capacity while staying within actual storage.
    # A missing guard must produce an ordinary return, never a buffer overflow.
    yield '__getcwd_chk(dst, 4, 3)'
    yield '__readlink_chk("missing", dst, 4, 3)'
    yield '__readlinkat_chk(-1, "missing", dst, 4, 3)'
    yield '__umask_chk(01000)'
    yield '__open_2("missing", O_CREAT)'
    yield '__openat_2(AT_FDCWD, "missing", O_CREAT)'
    yield '__read_chk(-1, dst, 4, 3)'
    yield '__write_chk(-1, src, 4, 3)'
    for op in ('pread', 'pwrite'):
        for suffix in ('', '64'):
            yield f'__{op}{suffix}_chk(-1, dst, 4, 0, 3)'


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    suites = (*files.SUITES, ndk_storage_cases, ndk_temp_cases, ndk_transfer_cases, ndk_fdsan_cases,
              ndk_xattr_cases, ndk_canonical_cases)
    checks = ndk_io.groups(suites)
    calls = list(invalid_calls())
    guards = {call.split('(')[0] for call in calls}
    if not guards <= checks.keys():
        raise ValueError('Every failure control requires a successful call')
    calls.extend(ndk_fdsan_cases.violations())
    guards.update(('android_fdsan_exchange_owner_tag', 'android_fdsan_close_with_tag', 'close'))
    entries = {entry.split('@@')[0] for entry in pin['symbols']}
    with tempfile.TemporaryDirectory(prefix='ndk-files-') as scratch:
        root = Path(scratch)
        work = root / 'work'
        work.mkdir()
        source = root / 'calls.c'
        source.write_text(ndk_io.program(suites))
        invalid = root / 'invalid.c'
        invalid.write_text(checked.program(calls, declarations=(*files.SUITES, ndk_fdsan_cases)))
        for abi in targets.HOST:
            if {p.name: behavior.digest(p) for p in targets.archives(tools, abi)} != targets.ARCHIVES[abi]:
                raise ValueError('Unexpected NDK libraries')
            missing = {f'{abi}/libc.so:{s}' for s in targets.exported_names(abi, checks)} - entries
            if missing:
                raise ValueError(f'Unknown NDK exports: {sorted(missing)}')
            binary = targets.build(tools, abi, source, set(checks))
            output = subprocess.check_output([binary], cwd=work, text=True, timeout=30)
            for name, values in ndk_io.parse(output, suites).items():
                for label, passed in zip(checks[name], values, strict=True):
                    if not passed:
                        raise ValueError(f'{abi} {name} failed {label}')
            if any(work.iterdir()):
                raise ValueError(f'{abi} left file fixtures behind')
            print(f'{abi}: {len(checks)} exports, {sum(map(len, checks.values()))} checks', flush=True)
            binary = targets.build(tools, abi, invalid, guards)
            checked.verify(abi, [binary], work, calls)
            if any(work.iterdir()):
                raise ValueError(f'{abi} left files behind after rejected calls')


if __name__ == '__main__':
    observe(main)
