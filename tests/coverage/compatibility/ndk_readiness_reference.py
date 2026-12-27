"""Check Android descriptor readiness on physical x86 CPUs before executor comparison."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_channel_cases
import ndk_clock_cases
import ndk_epoll_cases
import ndk_identity_cases
from ndk_children import observe
import ndk_io
import ndk_checked_failures as checked
import ndk_poll_cases
import ndk_sigwait_cases
import ndk_targets as targets
import ndk_wait_cases

SUITES = (ndk_channel_cases, ndk_poll_cases, ndk_epoll_cases, ndk_clock_cases, ndk_wait_cases,
          ndk_identity_cases, ndk_sigwait_cases)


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
        invalid = root / 'invalid.c'
        calls = list(ndk_poll_cases.invalid_calls())
        invalid.write_text(checked.program(calls, declarations=(ndk_poll_cases,)))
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
            binary = targets.build(tools, abi, invalid, {'__poll_chk', '__ppoll_chk', '__ppoll64_chk'})
            checked.verify(abi, [binary], work, calls)


if __name__ == '__main__':
    observe(main)
