"""Run a libc postcondition probe on pinned Bionic archives."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_targets as targets


def verify(probe):
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    entries = {entry.split('@@')[0] for entry in pin['symbols']}
    checks = probe.groups()
    with tempfile.TemporaryDirectory(prefix=probe.__name__ + '-') as scratch:
        root = Path(scratch)
        source = root / 'calls.c'
        source.write_text(probe.program())
        for abi in (*targets.HOST, targets.ARM):
            behavior.reference_inputs(tools, probe, abi)
            missing = {f'{abi}/libc.so:{s}' for s in targets.exported_names(abi, checks)} - entries
            if missing:
                raise ValueError(f'Unknown Android exports: {sorted(missing)}')
            build = getattr(probe, 'build', targets.build)
            binary = build(tools, abi, source, set(checks))
            if abi == targets.ARM:
                print(abi, 'linked only')
                continue
            rows = probe.parse(subprocess.check_output([binary], cwd=root, text=True, timeout=10))
            failures = [(name, label) for name, values in rows.items()
                        for label, value in zip(checks[name], values, strict=True) if not value]
            if failures:
                raise ValueError(f'{abi} failed checks {failures}')
            print(abi, len(checks), 'exports,', sum(map(len, checks.values())), 'checks', flush=True)
