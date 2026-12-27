"""Check Android descriptor readiness on physical x86 CPUs before executor comparison."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_channel_cases
from ndk_children import observe
import ndk_io
import ndk_targets as targets

SUITES = (ndk_channel_cases,)


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    entries = {entry.split('@@')[0] for entry in pin['symbols']}
    checks = ndk_io.groups(SUITES)
    with tempfile.TemporaryDirectory(prefix='ndk-readiness-') as scratch:
        root = Path(scratch)
        work = root / 'work'
        work.mkdir()
        source = root / 'calls.c'
        source.write_text(ndk_io.program(SUITES))
        for abi in (*targets.HOST, targets.ARM):
            behavior.reference_inputs(tools, None, abi)
            missing = {f'{abi}/libc.so:{s}' for s in targets.exported_names(abi, checks)} - entries
            if missing:
                raise ValueError(f'Unknown Android exports: {sorted(missing)}')
            binary = targets.build(tools, abi, source, set(checks))
            if abi == targets.ARM:
                print(abi, 'linked only')
                continue
            output = subprocess.check_output([binary], cwd=work, text=True, timeout=10)
            rows = ndk_io.parse(output, SUITES)
            failures = [(name, label) for name, values in rows.items()
                        for label, value in zip(checks[name], values, strict=True) if not value]
            if failures or any(work.iterdir()):
                raise ValueError(f'{abi} failed checks {failures} or left files in the working directory')
            print(abi, len(checks), 'exports,', sum(map(len, checks.values())), 'checks', flush=True)


if __name__ == '__main__':
    observe(main)
