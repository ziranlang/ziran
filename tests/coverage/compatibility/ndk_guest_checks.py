"""Run untimed libc postcondition checks on the same image across three runtimes."""

from pathlib import Path
import tempfile

import ndk_behavior as behavior


def verify(probe):
    checks = probe.groups()
    with tempfile.TemporaryDirectory(prefix='ndk-guest-') as scratch:
        root = Path(scratch)
        source, image, binary = root / 'calls.c', root / 'calls.zx', root / 'calls'
        source.write_text(probe.program())
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
        for runtime, command in [
            ('ZX', [behavior.RUNNER, image]),
            ('native', [binary]),
            ('portable', ['node', behavior.ROOT / 'tests/coverage/portable.ts', image]),
        ]:
            rows = probe.parse(behavior.command(*command))
            failures = [(name, label) for name, labels in checks.items()
                        for label, value in zip(labels, rows[name], strict=True) if value != 1]
            if failures:
                raise ValueError(f'{runtime} failed checks {failures}')
            print(runtime, sum(map(len, checks.values())), 'checks passed', flush=True)
