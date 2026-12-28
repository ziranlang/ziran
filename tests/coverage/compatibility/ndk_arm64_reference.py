"""Cross-link the static Android reference programs without awarding execution credit."""

import argparse
from importlib import import_module
import os
from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_targets as targets


# These reference-only programs have no paired coverage capture. Keep their
# names out of the runtime benchmark registry until they have executors.
EXTRA = ('auxv', 'child_processes', 'command_streams', 'credentials', 'execinfo',
         'heap', 'namespaces', 'pidfd', 'sessions', 'thread_lifecycle', 'unwind')
SUITES = ('base', *behavior.PROBES, *EXTRA)


def declarations(probe):
    if probe is None:
        return {name: 'libc.so' if name == 'ldexp' or name in behavior.LIBC else 'libm.so'
                for name, _, _ in behavior.cases()}
    return {name: probe.LIBRARIES.get(name, 'libc.so') for name in probe.groups()}


def build(tools, entries, suite, root):
    abi = targets.ARM64
    probe = import_module('ndk_' + suite) if suite in EXTRA else None
    if suite != 'base' and probe is None:
        probe = behavior.extra_program(**{suite: True})
    libraries = declarations(probe)
    required = {f'{abi}/{libraries[name]}:{symbol}'
                for symbol, name in targets.exported_names(abi, libraries).items()}
    if not required or not required <= entries:
        raise ValueError(f'{suite} missing ARM64 exports {sorted(required - entries)}')
    behavior.reference_inputs(tools, probe, abi)
    source = root / 'calls.c'
    source.write_text((probe or behavior).program())
    binary = getattr(probe, 'build', targets.build)(tools, abi, source, set(libraries))
    # Check ELFCLASS64, ELFDATA2LSB and EM_AARCH64 independently of the filename.
    with binary.open('rb') as stream:
        header = stream.read(20)
    if header[:6] != b'\x7fELF\x02\x01' or header[18:20] != b'\xb7\x00':
        raise ValueError(f'{suite} did not produce an AArch64 executable')
    return required, probe, binary


def link(tools, entries, suite, root):
    required, _, _ = build(tools, entries, suite, root)
    return required


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suites', nargs='*', help='Static probe names, default to all programs')
    args = parser.parse_args()
    suites = args.suites or SUITES
    if len(set(suites)) != len(suites) or not set(suites) <= set(SUITES):
        parser.error('Expected distinct names from ' + ', '.join(SUITES))
    pin = inventory('android-ndk', symbols=True)
    entries = {key.split('@@')[0] for key in pin['symbols'] if key.startswith(targets.ARM64 + '/')}
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    linked = set()
    for suite in suites:
        with tempfile.TemporaryDirectory(prefix='ndk-arm64-' + suite + '-') as scratch:
            linked.update(link(tools, entries, suite, Path(scratch)))
    print(f'{len(suites)} static ARM64 programs, {len(linked)} distinct exports linked, none executed')


if __name__ == '__main__':
    main()
