"""Measure Linux syscall behavior through both production ZX execution paths."""

from hashlib import sha256
import json
from pathlib import Path
import platform
import re
import struct
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE / "linux-cases.c"


def command(arguments, **kwargs):
    result = subprocess.run(
        [str(item) for item in arguments], cwd=ROOT, capture_output=True,
        text=True, timeout=240, **kwargs
    )
    if result.returncode:
        raise RuntimeError(
            f"{' '.join(str(item) for item in arguments)} failed:\n"
            f"{result.stdout[-4000:]}{result.stderr[-4000:]}"
        )
    return result.stdout


def execute(executable, directory, expected):
    result = subprocess.run(
        [str(item) for item in executable], cwd=directory, capture_output=True,
        text=True, timeout=30
    )
    if result.returncode:
        raise RuntimeError(f"Linux behavior program failed: {result.stderr[-4000:]}")
    rows = [json.loads(line) for line in result.stdout.splitlines()]
    if {row['name'] for row in rows} != expected:
        raise ValueError("Linux behavior output does not match its declared checks")
    if any(row['passed'] not in (0, 1) or not row['detail'] for row in rows):
        raise ValueError("Invalid Linux behavior evidence")
    return rows


def boundary_checks(temporary):
    cases = [
        ('fractional-integer', 'zx_list(1.5)', 'expected an integer'),
        ('integer-precision', 'zx_list(9007199254740992.0)', 'expected an integer'),
        ('negative-integer-precision', 'zx_list(-9007199254740992.0)', 'expected an integer'),
        ('word-range', 'zx_list(zx_list(4294967296.0, 0))', 'unsigned 32-bit'),
        ('buffer-offset', 'zx_list(zx_props("buffer", zxv_new_bytes(zx(8)), "offset", 9))', 'outside the view'),
        ('pointer-range', 'zx_list(zx_props("buffer", zxv_new_bytes(zx(8)), "pointers", zx_list(zx_list(1, 0))))', 'outside the buffer'),
        ('pointer-overlap', 'zx_list(zx_props("buffer", zxv_new_bytes(zx(16)), "pointers", zx_list(zx_list(0, 0), zx_list(1, 0))))', 'fields overlap'),
        ('argument-count', 'zx_list(0, 0, 0, 0, 0, 0, 0)', 'up to six arguments'),
        ('throwing-getter', 'zx_list(\"allocated\", throwing)', 'descriptor throw'),
        ('detached-buffer', 'zx_list(previous, descriptor)', 'buffer changed'),
        ('embedded-nul', 'zx_list(zxv_concat(zx("a"), zxv_concat(zxv_char(0), zx("b"))))', 'NUL bytes'),
    ]
    results = []
    for name, arguments, expected in cases:
        source = temporary / 'boundary.c'
        source.write_text(
            '#define LINUX_ARGUMENTS ' + arguments + '\n'
            + (HERE / 'linux-boundary.c').read_text()
        )
        output = temporary / 'boundary.zx'
        command([ROOT / 'ziran', 'build', source, '--target', 'zx', '-o', output])
        result = subprocess.run([ROOT / 'build/ziran-run', output], cwd=temporary,
                                capture_output=True, text=True, timeout=10)
        if result.returncode == 0 or expected not in result.stderr:
            raise ValueError(f'Linux boundary check failed: {name}: {result.stderr[-1000:]}')
        results.append(dict(name=name, passed=True))
    return results


def measure(inventory, guest=False):
    if platform.system() != "Linux" or platform.machine() != "x86_64" or struct.calcsize('P') != 8:
        raise RuntimeError("The current Linux behavior fixtures require the x86_64 LP64 ABI")
    entries = inventory['symbols']
    expanded = command(['cc', '-E', '-P', '-nostdinc', '-Isrc/compiler/frontends/c99/include', SOURCE])
    expected = set(re.findall(r'record\(\s*"(\w+)"', expanded))
    if not expected:
        raise ValueError('Empty Linux behavior suite')
    sources = [SOURCE, HERE / 'linux-boundary.c', HERE / 'linux_behavior.py', HERE / 'native.py',
               ROOT / 'src/platform/posix/linux.h', ROOT / 'src/platform/posix/linux_syscalls.h',
               ROOT / 'src/compiler/frontends/c99/include/ziran_linux.h',
               ROOT / 'src/compiler/frontends/c99/include/ziran_value.h',
               ROOT / 'src/compiler/frontends/c99/lower.c', ROOT / 'src/compiler/driver/natives.c',
               ROOT / 'src/platform/posix/host.c']
    if guest:
        from linux_guest import measure_guest, sources as guest_sources
        sources.extend([HERE / 'linux_guest.py', ROOT / 'Makefile', ROOT / 'src/zx/main.c',
                        ROOT / 'src/zx/launch.c', *(ROOT / unit for unit in guest_sources())])
    before = {path: sha256(path.read_bytes()).hexdigest() for path in sources}
    # Build once per executor, run sequentially, and leave no files/processes.
    command(["make", "-s", "build/ziran-run"])
    runs, dispatch = {}, {}
    host, metadata = platform.release(), {}
    with tempfile.TemporaryDirectory(prefix="ziran-linux-") as temporary:
        temporary = Path(temporary)
        if guest:
            runs, host, metadata, dispatch = measure_guest(command, temporary, SOURCE, entries)
        else:
            runs['64'] = {}
            for target in ("zx", "native"):
                output = temporary / ("cases.zx" if target == 'zx' else "cases")
                command([ROOT / 'ziran', 'build', SOURCE, '--target', target, '-o', output])
                working = temporary / target
                working.mkdir()
                executable = [ROOT / 'build/ziran-run', output] if target == 'zx' else [output]
                runs['64'][target] = execute(executable, working, expected)
        boundaries = boundary_checks(temporary)
    for abi, targets in runs.items():
        pinned = {entry.split(':')[1].split('=')[0] for entry in entries if entry.startswith(abi + ':')}
        measured = {row['name'] for rows in targets.values() for row in rows}
        if not measured <= pinned:
            raise ValueError(f'Unpinned {abi} cases: {measured - pinned}')
    results = []
    for entry in entries:
        abi, symbol = entry.split(':', 1)
        name, number = symbol.split('=', 1)
        cases = {target: [row for row in rows if row['name'] == name]
                 for target, rows in runs.get(abi, {}).items()}
        if cases and not any(cases.values()):
            cases = {}
        status = ('pass' if all(row['passed'] for rows in cases.values() for row in rows) else 'fail') if cases else 'untested'
        results.append(dict(id=entry, abi=abi, name=name, number=number, status=status, cases=cases))
        if guest:
            results[-1]["dispatch"] = dispatch[entry]
    if any(sha256(path.read_bytes()).hexdigest() != digest for path, digest in before.items()):
        raise ValueError('Linux coverage inputs changed during execution; rerun the suite')
    counts = {status: sum(row['status'] == status for row in results)
              for status in ('pass', 'fail', 'untested')}
    return {key: item for key, item in inventory.items() if key != 'symbols'} | dict(
        dispatch_verified=len(dispatch), verified=counts['pass'], failed=counts['fail'], untested=counts['untested'],
        missing=counts['fail'] + counts['untested'], host=host, guest=metadata,
        abi='x86_64 LP64, i386, x32' if guest else 'x86_64 LP64', executors=['zx', 'native'], boundary_checks=boundaries,
        sources=[dict(path=str(path.relative_to(ROOT)), sha256=before[path])
                 for path in sources], results=results)
