#!/usr/bin/env python3
"""Explicit cross-runtime contracts. Default: discovery only; no timed work."""
import argparse
from datetime import datetime, timezone
import gzip
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import shlex
import signal
import statistics
import subprocess as sp
import sys
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
BUILD = ROOT / 'build'
CASES = ['hello', 'integer', 'float', 'control', 'calls', 'strings',
         'collections', 'io', 'allocation']
INPUT = bytes(range(256)) * 16
ROUNDS = 2000
RUNTIMES = ['c', 'zx01', 'uxn', 'wasm-node', 'lua', 'luajit', 'jvm', 'dis']
UXN_CASES = {'hello', 'integer', 'control', 'calls', 'strings', 'collections', 'io'}


def sha(path):
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for chunk in iter(lambda: stream.read(65536), b''):
            digest.update(chunk)
    return digest.hexdigest()


def footprint(path):
    # Streaming deterministic gzip, including the gzip header/trailer.
    class Counter:
        count = 0

        def write(self, data):
            self.count += len(data)
            return len(data)

        def flush(self):
            pass

    target = Counter()
    with gzip.GzipFile(filename='', fileobj=target, mode='wb', compresslevel=9,
                       mtime=0) as zipped, Path(path).open('rb') as source:
        shutil.copyfileobj(source, zipped, 65536)
    return dict(path=str(path), bytes=Path(path).stat().st_size,
                gzip_9=target.count, sha256=sha(path))


def completed(command, data=b'', cwd=ROOT):
    command = list(map(str, command))
    with sp.Popen(command, stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE,
                  cwd=cwd, start_new_session=True) as process:
        try:
            stdout, stderr = process.communicate(data, timeout=30)
        except sp.TimeoutExpired:
            # Includes compiler children and the measured launcher child.
            # The new session belongs exclusively to this invocation.
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            stdout, stderr = process.communicate()
            raise sp.TimeoutExpired(command, 30, output=stdout, stderr=stderr)
        return sp.CompletedProcess(command, process.returncode, stdout, stderr)


def run(command, data=b'', cwd=ROOT):
    result = completed(command, data, cwd)
    result.check_returncode()
    return result.stdout


def abort_capture(report, output, error, **context):
    def text(value):
        return value.decode(errors='replace') if isinstance(value, bytes) else value

    report['capture_status'] = 'failed; invalid for performance comparison'
    report['failure'] = dict(context, error_type=type(error).__name__,
                            reason=str(error),
                            command=list(map(str, getattr(error, 'cmd', []))),
                            exit_code=getattr(error, 'returncode', None),
                            timeout_seconds=getattr(error, 'timeout', None),
                            stdout=text(getattr(error, 'stdout', None)),
                            stderr=text(getattr(error, 'stderr', None)))
    with output.open('x') as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
    print(json.dumps(report['failure']), file=sys.stderr, flush=True)
    print(f'Failed capture preserved in {output}; no valid comparison report.',
          file=sys.stderr, flush=True)
    raise SystemExit(1)


def oracle(kind, n, data=INPUT):
    if kind == 0:
        return b'Hello, world!\n'
    if kind == 1:
        value = sum((i * 17 + 3) % 65536 for i in range(n)) % 65536
    elif kind == 2:
        # Exact dyadic f64 additions; integer eighths are an independent oracle.
        value = sum(i % 32 for i in range(n))
    elif kind == 3:
        value = sum(i if i % 3 == 0 else -i for i in range(n)) % 65536
    elif kind == 4:
        value = sum((55, 89, 144)[i % 3] for i in range(n)) % 65536
    elif kind == 5:
        value = n * sum(b'portable ZX01') % 65536
    elif kind == 6:
        # At iteration i a slot contains its most recent writer, or zero.
        value = 0
        for i in range(n):
            slot = (i * 7) % 256
            writer = i - (i - slot) % 256
            value += writer % 65536 if writer >= 0 else 0
        value %= 65536
    elif kind == 7:
        value = sum(data) % 65536
    else:
        value = (256 * n * (n - 1) // 2 + n * 255 * 256 // 2) % 65536
    return f'{value}\n'.encode()


def uxn_source(case, rounds):
    if case not in UXN_CASES or not 0 <= rounds <= 65535:
        raise ValueError('Unsupported Uxn contract or 16-bit round count')
    name = 'hello.tal' if case == 'hello' else f'uxn-{case}.tal'
    return (HERE / name).read_text().replace('@rounds 0000', f'@rounds {rounds:04x}')


def summary(values):
    ordered = sorted(values)
    return dict(n=len(values), median=statistics.median(values),
                p95=ordered[math.ceil(.95 * len(values)) - 1],
                minimum=min(values), maximum=max(values))


def observation(profile_pids):
    memory = dict(line.split(':', 1) for line in Path('/proc/meminfo').read_text().splitlines())
    profiles = {}
    for pid in profile_pids:
        process = Path('/proc') / str(int(pid))
        try:
            profiles[str(pid)] = dict(alive=True,
                command=process.joinpath('cmdline').read_bytes().replace(b'\0', b' ').decode(errors='replace').strip(),
                affinity=sorted(os.sched_getaffinity(int(pid))))
        except (FileNotFoundError, ProcessLookupError):
            profiles[str(pid)] = dict(alive=False)
    return dict(at=datetime.now(timezone.utc).isoformat(),
                available_memory_bytes=int(memory['MemAvailable'].split()[0]) * 1024,
                psi={kind: Path('/proc/pressure', kind).read_text() for kind in ('cpu', 'memory', 'io')},
                affinity=sorted(os.sched_getaffinity(0)), profile_processes=profiles)


def markdown(report):
    lines = ['# ZX01 comparison capture', '',
             f"Captured {report['measured_at']} on {report['device']['host']}.", '',
             'Workload artifact bytes / deterministic gzip-9 bytes follow. '
             'These are sizes, not speed scores. Startup sizes and all hashes '
             'are in the JSON. Each verified cell passed both variants against '
             'an independent Python oracle.', '',
             '| Contract | ' + ' | '.join(RUNTIMES) + ' |',
             '| --- | ' + ' | '.join('---' for _ in RUNTIMES) + ' |']
    for case, cells in report['matrix'].items():
        values = []
        for runtime in RUNTIMES:
            cell = cells[runtime]
            if cell['status'] == 'verified':
                size = cell['variants']['workload']['artifact']
                values.append(f"{size['bytes']:,} / {size['gzip_9']:,}")
            else:
                values.append(cell['status'])
        lines.append('| ' + case + ' | ' + ' | '.join(values) + ' |')
    lines += ['', '| Runtime executable | Bytes | gzip-9 |', '| --- | ---: | ---: |']
    for runtime, row in report['runtime_files'].items():
        size = row['executable']
        label = 'c native Hello reference' if runtime == 'c' else runtime
        lines.append(f"| {label} | {size['bytes']:,} | {size['gzip_9']:,} |")
    timed = any(cell['samples'] for cells in report['matrix'].values() for cell in cells.values())
    if timed:
        start = report['timing_start']
        end = report['timing_end']
        lines += ['', 'Observed condition: ' + report['conditions'].get('description', 'See JSON conditions') +
                  f" Available memory at timing start/end: {start['available_memory_bytes']/2**20:,.0f} / "
                  f"{end['available_memory_bytes']/2**20:,.0f} MiB. CPU affinity: {start['affinity']}. "
                  'Aggregate PSI and named profiling process state are retained in JSON.']
        lines += ['', f"Every timed row has {report['pairs']} startup and {report['pairs']} workload processes. "
                  'Times below include loading, execution, stdout and shutdown. '
                  'Source constants permit constant folding in every implementation. '
                  'Peak RSS is child-only Linux KiB; no outliers are removed.', '',
                  '| Contract | Host | Startup median / p95 ms | Workload median / p95 ms | Workload peak RSS median / p95 / max KiB | Launch-inclusive rounds/s median |',
                  '| --- | --- | ---: | ---: | ---: | ---: |']
        for case, cells in report['matrix'].items():
            for runtime, cell in cells.items():
                if not cell['samples']:
                    continue
                startup = cell['statistics']['startup']['launch_exit_ns']
                workload = cell['statistics']['workload']['launch_exit_ns']
                rss = cell['statistics']['workload']['peak_kib']
                rate = cell.get('launch_inclusive_rounds_per_second')
                throughput = f"{rate['median']:,.0f}" if rate else 'not defined'
                lines.append(f"| {case} | {runtime} | {startup['median']/1e6:.3f} / {startup['p95']/1e6:.3f} | "
                             f"{workload['median']/1e6:.3f} / {workload['p95']/1e6:.3f} | "
                             f"{rss['median']:,.0f} / {rss['p95']:,.0f} / {rss['maximum']:,.0f} | {throughput} |")
    lines += ['', 'Runtime executables exclude shared libraries. Exact ELF closures '
              'are separate in JSON; dynamically loaded dependencies and complete '
              'installation footprints remain unmeasured. C artifacts are native '
              'executables, rather than portable images. LuaJIT uses the explicitly '
              'identified installed-library embedding on this machine. Wasm uses '
              'V8 through a Node host. All implementations receive source constants; '
              'JVM/Lua workload templates retain the full branch structure; '
              'Hello has dedicated minimal source in every participant.', '',
              'Raw process samples and median/nearest-rank p95 are in JSON.' if timed else
              'No timed samples were captured. Process startup, throughput, peak RSS '
              'and allocation counts are unmeasured in this capture.', '',
              'Separate loading and execution-only intervals remain unmeasured here. '
              'Saved core, typed, Wasm, UI, Uxn, production and application evidence '
              'is indexed with original file hashes and explicit saved/not-rerun '
              'freshness labels. No UI parity or general runtime winner is claimed.', '',
              '| Saved suite | Recorded capture time | Original measurement scope |',
              '| --- | --- | --- |']
    for name, row in report['saved_evidence'].items():
        if row.get('status') == 'unavailable':
            continue
        link = os.path.relpath(ROOT / row['path'], ROOT / 'tests/benchmarks/suites')
        lines.append(f"| [{name}]({link}) | {row['recorded_time']} | {row['scope']} |")
    lines += ['', 'These saved captures were not rerun or certified against this SDK. '
              'Their original raw samples and source/tool hashes define their scope. '
              'Selected saved measurements, including real core allocation counters '
              'and the application result, are copied into JSON without merging '
              'them into the new process comparison.', '',
              '| Saved core client | ZX median ms | Reference median ms | ZX allocated objects / accounted bytes |',
              '| --- | ---: | ---: | ---: |']
    for case, row in report['saved_evidence'].get('core', {}).get('selected_metrics', {}).items():
        zx = statistics.median(row['timings']['zx']['samples_ms'])
        reference = statistics.median(row['timings']['reference']['samples_ms'])
        heap = row['heap']
        lines.append(f"| {case} | {zx:.3f} | {reference:.3f} | "
                     f"{heap['allocated_objects']:,} / {heap['accounted_bytes']:,} |")
    lines += ['', 'Core process times include imports and shutdown; allocation counters '
              'come from a separate instrumented run. The math reference uses NumPy; '
              'the other selected references use CPython.']
    ui = report['saved_evidence'].get('ui', {}).get('selected_metrics')
    if ui:
        lines += ['', f"Saved counter native UI: cold-start median {ui['cold_start_ms']['median']:.3f} ms "
                  f"across {ui['sessions']} sessions; peak RSS maximum {ui['peak_rss_max_kib']:,} KiB. "
                  'No equivalent Uxn/JVM/Dis UI was measured.']
    app = report['saved_evidence'].get('application', {}).get('selected_metrics')
    if app:
        score = app['performance']
        lines += ['', f"Saved Shovey rendered win, {score['pairs']} pairs: ZX01 AOT launch-to-exit median "
                  f"{score['median_us']['zx']/1000:,.3f} ms; stock LOVE/LuaJIT "
                  f"{score['median_us']['love']/1000:,.3f} ms. These are the original application "
                  'results, including startup, rendering, audio, saves and shutdown.']
    lines += ['',
              'See [contracts and reproduction](../zx01/comparison/README.md).', '']
    return '\n'.join(lines)


def discover():
    names = ['cc', 'clang-19', 'node', 'lua', 'lua5.1', 'lua5.4', 'luajit',
             'java', 'javac', 'limbo', 'emu', 'wasmtime', 'wasmer', 'wat2wasm']
    return {name: shutil.which(name) for name in names}


def dependencies(binary):
    result = sp.run(['ldd', str(binary)], capture_output=True, timeout=10)
    text = result.stdout.decode(errors='replace') + result.stderr.decode(errors='replace')
    paths = sorted(set(re.findall(r'(/[^\s()]+)', text)))
    return dict(scope='ELF ldd closure only; excludes dynamically opened libraries, '
                      'runtime data, SDK/compiler, caches and Java class modules',
                files=[footprint(p) for p in paths if Path(p).is_file()],
                ldd=text, complete_runtime_installation_bytes=None)


def sdk_receipt(path):
    receipt = json.loads(path.read_text())
    if not receipt.get('build_commands') or not receipt.get('source_sha256'):
        raise ValueError('SDK receipt needs build_commands and source_sha256')
    # Require complete C/header input coverage, including submodule sources.
    required = set()
    for scope in ('src/compiler', 'src/zx', 'zx-runtime'):
        required.update(str(p.relative_to(ROOT)) for p in (ROOT / scope).rglob('*')
                        if p.is_file() and p.suffix in ('.c', '.h', '.def'))
    required.update(['Makefile', 'tools/compiler-cache.py'])
    if not required.issubset(receipt['source_sha256']):
        raise ValueError('SDK receipt omits current compiler/runtime source inputs')
    for name, digest in receipt['source_sha256'].items():
        if sha(ROOT / name) != digest:
            raise ValueError('SDK source changed: ' + name)
    for name in ('build/ziran-compile', 'build/zx-core'):
        if sha(ROOT / name) != receipt['artifact_sha256'][name]:
            raise ValueError('SDK binary changed: ' + name)
    return receipt


def saved_evidence():
    paths = {
        'uxn': 'tests/benchmarks/suites/zx01-uxn.json',
        'loading': 'tests/benchmarks/suites/zx01-current-load.json',
        'production': 'tests/benchmarks/suites/zx01-production.json',
        'core': 'site/assets/core-results.json',
        'typed': 'tests/benchmarks/suites/typed-frame.json',
        'wasm': 'tests/benchmarks/suites/cleverwasm-current-20261217-fixed65.json',
        'ui': 'tests/benchmarks/suites/gui-current-20261218.json',
        'application': 'tests/benchmarks/suites/shovey-current-20261219-verification.json',
        'application_raw': 'site/assets/shovey-benchmarks-linux.json',
        'application_phases': 'site/assets/shovey-phases-linux.json',
    }
    rows = {}
    for name, relative in paths.items():
        path = ROOT / relative
        if not path.is_file():
            rows[name] = dict(status='unavailable', path=relative)
            continue
        data = json.loads(path.read_text())
        rows[name] = dict(path=relative, sha256=sha(path),
                          freshness='saved evidence; not rerun or certified current by this capture',
                          recorded_sdk=data.get('sdk'),
                          recorded_time=data.get('measured', data.get('timestamp',
                              'Not recorded in JSON; file date is not a capture timestamp')),
                          scope='Original suite contract only; no inferred UI/runtime parity')
        if name in ('uxn', 'loading'):
            rows[name]['saved_medians'] = data.get('medians')
            rows[name]['saved_pairs'] = data.get('pairs')
        if name == 'core':
            rows[name]['scope'] = 'Saved core clients: fresh-process ZX versus CPython; math reference uses NumPy'
            rows[name]['recorded_tools'] = data['tools']
            rows[name]['selected_metrics'] = {
                case: dict(timings=data['cases'][case]['timings'],
                           heap=data['cases'][case]['heap'],
                           image_sha256=data['cases'][case]['image_sha256'],
                           source_sha256=data['cases'][case]['source_sha256'])
                for case in ('bytes', 'math', 'text')}
        elif name == 'typed':
            rows[name]['scope'] = 'Saved typed before/after cases; not a cross-runtime comparison'
            rows[name]['selected_metrics'] = [
                {k: row[k] for k in ('case', 'mode', 'median_ms', 'after_over_before')}
                for row in data['rows']]
        elif name == 'wasm':
            rows[name]['scope'] = 'Saved cleverWASM suite: original warm exports and packaging, 65 matched contracts'
            rows[name]['recorded_sdk'] = data['ziran']
            rows[name]['matched'] = data['matched']
        elif name == 'ui':
            rows[name]['scope'] = 'Saved actual UI sessions, including counter; no Uxn/JVM/Dis parity'
            rows[name]['recorded_sdk'] = data['current']
            rows[name]['selected_metrics'] = data['apps']['counter']['native']['current']
        elif name == 'application':
            rows[name]['scope'] = 'Saved Shovey verification: 7 rendered win pairs; ZX01 AOT versus stock LOVE/LuaJIT'
            rows[name]['selected_metrics'] = {
                k: data[k] for k in ('performance', 'first_draw_ms', 'move_writes_ms',
                                    'campaign_ms', 'report_sha256', 'phases_sha256')}
        elif name == 'application_raw':
            rows[name]['scope'] = 'Original Shovey scored report with raw samples, artifacts and environment'
        elif name == 'application_phases':
            rows[name]['scope'] = 'Separate instrumented Shovey campaign phases; not the rendered score'
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--references', action='store_true', help='Build tiny native/Wasm/JVM references')
    parser.add_argument('--current-sdk', type=Path, metavar='RECEIPT', help='Coordinated fresh build receipt')
    parser.add_argument('--pairs', type=int, default=0)
    parser.add_argument('--cpu', type=int)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--markdown', type=Path)
    parser.add_argument('--conditions', type=Path, help='Coordinator window/profiling conditions JSON')
    args = parser.parse_args()
    if args.output.exists():
        parser.error('Preserve existing result; output must not exist')
    if args.markdown and args.markdown.exists():
        parser.error('Preserve existing Markdown result')
    if args.pairs < 0 or (args.pairs and (args.pairs < 32 or args.cpu is None or not args.current_sdk or not args.conditions)):
        parser.error('Timing requires >=32 pairs, reserved --cpu, --current-sdk RECEIPT and --conditions JSON')
    managed_affinity = sorted(os.sched_getaffinity(0))
    if args.cpu is not None:
        if args.cpu not in os.sched_getaffinity(0):
            parser.error('CPU outside managed affinity')
        os.sched_setaffinity(0, {args.cpu})
    os.chdir(ROOT)
    for key in list(os.environ):
        if key.startswith('ZIRAN_') or key in ('BUILD_DIR', 'MAKEFLAGS'):
            del os.environ[key]
    os.environ.update(LC_ALL='C', ZIRAN_ROOT=str(ROOT), ZIRAN_COMPILER_JOBS='1')
    tools = discover()
    tools['python'] = sys.executable
    embedded_flags = []
    if not tools['luajit'] and shutil.which('pkg-config'):
        probe = sp.run(['pkg-config', '--cflags', '--libs', 'luajit'],
                       capture_output=True, timeout=10)
        if probe.returncode == 0:
            embedded_flags = shlex.split(probe.stdout.decode())
    report = dict(schema=1, measured_at=datetime.now(timezone.utc).isoformat(),
                  sdk=run(['git', 'rev-parse', 'HEAD']).decode().strip(),
                  gitlinks=run(['git', 'submodule', 'status', 'src/compiler', 'zx-runtime', 'spec/zx-spec']).decode(),
                  device=dict(host=platform.node(), platform=platform.platform(),
                              cpuinfo=Path('/proc/cpuinfo').read_text().split('\n\n')[0],
                              affinity=sorted(os.sched_getaffinity(0)),
                              managed_affinity_before_pin=managed_affinity, cpu=args.cpu),
                  tools=tools, sources={p.name: sha(p) for p in HERE.iterdir() if p.is_file()},
                  implementations={'wasm-node': 'V8 WebAssembly through Node; JS host loads, instantiates and prints',
                                   'luajit': 'Installed LuaJIT CLI' if tools['luajit'] else
                                   'Installed LuaJIT library through explicit minimal C embedding; CLI absent',
                                   'jvm': 'Installed JVM; source specialized to the same case and rounds as C/ZX/Wasm/Lua'},
                  toolchain={name: footprint(path) for name, path in tools.items() if path},
                  gzip=dict(level=9, mtime=0, filename='', zlib=zlib.ZLIB_RUNTIME_VERSION),
                  stdin=dict(bytes=len(INPUT), sha256=hashlib.sha256(INPUT).hexdigest()),
                  saved_evidence=saved_evidence(), matrix={}, builds=[], runtime_files={},
                  pairs=args.pairs,
                  limits=dict(command_timeout_seconds=30, timed_processes_concurrent=1,
                              timeout_cleanup='Kill only the invocation-owned process group',
                              memory_limit_bytes=None,
                              memory_limit_scope='No additional hard memory cap; managed host budget applies'),
                  definitions=dict(median='arithmetic mean of middle two for even n',
                                   p95='nearest rank ceil(0.95*n), no interpolation',
                                   process='CLOCK_MONOTONIC fork/exec through wait4; output and exit checked',
                                   execution='unmeasured separately; launch-to-exit is not execution-only',
                                   allocation='unmeasured; allocator and GC semantics differ',
                                   loading='unmeasured separately here; see saved real-loader suite',
                                   warmup='one untimed validation per command; no cache flush',
                                   order='rotate runtime order by pair and reverse on odd pairs',
                                   throughput='rounds / launch-to-exit seconds; includes startup; no aggregate score'))
    receipt = sdk_receipt(args.current_sdk) if args.current_sdk else None
    report['current_sdk_receipt'] = receipt
    conditions = json.loads(args.conditions.read_text()) if args.conditions else {}
    report['conditions'] = conditions
    enabled = args.references or receipt is not None

    def build(command, cwd=ROOT):
        report['builds'].append(dict(command=list(map(str, command)), cwd=str(cwd),
            input_sha256={str(p): sha(p) for p in map(Path, map(str, command))
                          if p.is_file() and p.suffix in ('.c', '.java', '.tal')}))
        try:
            run(command, cwd=cwd)
        except (sp.SubprocessError, OSError) as error:
            abort_capture(report, args.output, error, phase='preparation build', cwd=str(cwd))

    if enabled and embedded_flags:
        host = BUILD / 'zx01-comparison-luajit'
        build([tools['cc'], '-std=c99', '-O2', HERE / 'luajit-host.c',
               *embedded_flags, '-o', host])
        tools['luajit'] = str(host)
    report['versions'] = {}
    for name, flag in [('cc', '--version'), ('clang-19', '--version'), ('node', '--version'),
                       ('java', '-version'), ('javac', '-version')]:
        if tools[name]:
            probe = sp.run([tools[name], flag], capture_output=True, timeout=10)
            report['versions'][name] = (probe.stdout + probe.stderr).decode(errors='replace').strip()
    if embedded_flags:
        report['versions']['luajit-pkg-config'] = run(
            ['pkg-config', '--modversion', 'luajit']).decode().strip()

    uxn = None
    if enabled and (BUILD / 'zx01-uxn-tools.json').exists():
        spec = importlib.util.spec_from_file_location('official_uxn', HERE.parent / 'uxn/run.py')
        uxn = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(uxn)
        report['uxn_provenance'] = uxn.tools(False)
    if args.pairs:
        build([tools['cc'], '-std=c99', '-O2', HERE.parent / 'uxn/resource.c',
               '-o', BUILD / 'zx01-comparison-resource'])
    commands = {}
    for kind, case in enumerate(CASES):
        report['matrix'][case] = {}
        for runtime in RUNTIMES:
            cell = dict(status='unmeasured', reason='Discovery only', samples=[])
            report['matrix'][case][runtime] = cell
            if runtime == 'dis':
                cell.update(status='unavailable' if not tools['emu'] else 'unmeasured',
                            reason='No Dis contract implemented; Limbo/Inferno tools absent from PATH'
                            if not tools['emu'] else 'Dis executable discovered; equivalence not established')
                continue
            if runtime == 'uxn' and case not in UXN_CASES:
                cell.update(status='unsupported', reason='No equivalent Uxntal float or allocation '
                            'contract implemented; no emulation or substitute selected')
                continue
            if runtime == 'uxn' and not uxn:
                cell.update(status='unavailable', reason='Pinned official Uxn tools not validated')
                continue
            if runtime == 'zx01' and not receipt:
                cell['reason'] = 'Awaiting coordinated fresh current compiler/runtime build receipt'
                continue
            executable = {'c': tools['cc'], 'zx01': str(BUILD / 'zx-core'),
                          'wasm-node': tools['node'], 'lua': tools['lua'],
                          'luajit': tools['luajit'], 'jvm': tools['java'],
                          'uxn': str(BUILD / 'zx01-uxncli')}[runtime]
            if not executable:
                cell.update(status='unavailable', reason='Named runtime absent from PATH; no substitute selected')
                continue
            if runtime == 'jvm' and not tools['javac']:
                cell.update(status='unavailable', reason='javac absent; cannot build fresh class reference')
                continue
            if runtime == 'wasm-node' and (kind == 8 or not tools['clang-19']):
                cell.update(status='unsupported', reason='No guest allocator contract in freestanding Wasm path')
                continue
            if not enabled:
                continue
            cell.update(reason=None, variants={})
            for variant, n in [('startup', 0), ('workload', ROUNDS)]:
                expected = oracle(kind, n)
                data = INPUT if kind == 7 else b''
                stem = BUILD / f'zx01-comparison-{case}-{variant}'
                try:
                    if runtime in ('c', 'zx01', 'wasm-node'):
                        source = stem.with_suffix('.c')
                        template = 'hello-wasm.c' if kind == 0 and runtime == 'wasm-node' else 'hello.c' if kind == 0 else 'workload.c'
                        source.write_text((HERE / template).read_text().replace(
                            '#define BENCH_CASE 0', f'#define BENCH_CASE {kind}').replace(
                            '#define BENCH_ROUNDS 20000', f'#define BENCH_ROUNDS {n}'))
                        if runtime == 'c':
                            artifact = stem.with_suffix('.native')
                            build([executable, '-std=c99', '-O2', '-g0', source, '-o', artifact])
                            command = [artifact]
                        elif runtime == 'zx01':
                            artifact = stem.with_suffix('.zx')
                            build([BUILD / 'ziran-compile', 'encode', source, '-o', artifact])
                            command = [executable, artifact]
                        else:
                            artifact = stem.with_suffix('.wasm')
                            export = 'hello' if kind == 0 else 'input' if kind == 7 else 'workload'
                            build([tools['clang-19'], '--target=wasm32', '-std=c99', '-O2',
                                   '-nostdlib', '-Wl,--no-entry', '-Wl,--allow-undefined',
                                   '-Wl,--export=' + export,
                                   source, '-o', artifact])
                            command = [executable, HERE / 'wasm.mjs', artifact, kind]
                    elif runtime == 'uxn':
                        artifact = stem.with_suffix('.rom')
                        source = stem.with_suffix('.tal')
                        source.write_text(uxn_source(case, n))
                        build([BUILD / 'zx01-uxnasm', source, artifact], cwd=HERE)
                        command = [executable, artifact]
                    elif runtime == 'jvm':
                        classname = 'Zx01Comparison' + case.title() + variant.title()
                        source = BUILD / (classname + '.java')
                        java = (HERE / 'Workload.java').read_text()
                        if kind == 0:
                            java = 'public class Workload { public static void main(String[] args) { System.out.println("Hello, world!"); } }\n'
                        source.write_text(java.replace(
                            'public class Workload', 'public class ' + classname).replace(
                            'Integer.parseInt(args[0])', str(kind)).replace(
                            'Integer.parseInt(args[1])', str(n)))
                        artifact = source.with_suffix('.class')
                        build([tools['javac'], '-d', BUILD, source])
                        command = [executable, '-cp', BUILD, classname]
                    else:
                        artifact = stem.with_suffix('.lua')
                        lua = 'io.write("Hello, world!\\n")\n' if kind == 0 else (HERE / 'workload.lua').read_text()
                        artifact.write_text(lua.replace('tonumber(arg[1]), tonumber(arg[2])', f'{kind}, {n}'))
                        command = [executable, artifact, kind, n]
                    actual = run(command, data)
                    if actual != expected:
                        raise ValueError(f'{case}/{runtime}/{variant}: {actual!r} != {expected!r}')
                except (sp.SubprocessError, ValueError, OSError) as error:
                    detail = getattr(error, 'stderr', b'') or b''
                    cell.update(status='failed', reason=str(error)[-1500:],
                                stderr_tail=detail.decode(errors='replace')[-1500:])
                    abort_capture(report, args.output, error, phase='preparation validation',
                                  case=case, runtime=runtime, variant=variant)
                cell['variants'][variant] = dict(artifact=footprint(artifact),
                                                 reference_stdout=expected.decode(),
                                                 command=list(map(str, command)), rounds=n)
                commands[case, runtime, variant] = (command, expected, data)
            else:
                cell.update(status='verified', reason='Untimed output checked against independent Python oracle')
            print(case, runtime, cell['status'], flush=True)
    # A current ZX claim also requires agreement with native C for both variants.
    if enabled and uxn is not None:
        cells = {r: dict(status='unsupported', reason='Separate actual Uxntal scalar contract; '
                         'port not implemented for this runtime', samples=[]) for r in RUNTIMES}
        report['matrix']['uxn16'] = cells
        for runtime in ('c', 'zx01', 'uxn'):
            cell = cells[runtime]
            if runtime == 'zx01' and not receipt:
                cell.update(status='unmeasured', reason='Awaiting fresh SDK build receipt')
                continue
            cell['variants'] = {}
            for variant, rounds in [('startup', 0), ('workload', 60000)]:
                source = HERE.parent / 'uxn' / ('startup.c' if variant == 'startup' else 'program.c')
                stem = BUILD / ('zx01-comparison-uxn16-' + variant)
                if runtime == 'c':
                    artifact = stem.with_suffix('.native')
                    build([tools['cc'], '-std=c99', '-O2', source, '-o', artifact])
                    command = [artifact]
                elif runtime == 'zx01':
                    artifact = stem.with_suffix('.zx')
                    build([BUILD / 'ziran-compile', 'encode', source, '-o', artifact])
                    command = [BUILD / 'zx-core', artifact]
                else:
                    artifact = stem.with_suffix('.rom')
                    tal = HERE.parent / 'uxn' / ('startup.tal' if variant == 'startup' else 'workload.tal')
                    build([BUILD / 'zx01-uxnasm', tal, artifact], cwd=tal.parent)
                    command = [BUILD / 'zx01-uxncli', artifact]
                expected = uxn.reference(rounds)
                try:
                    if run(command) != expected:
                        raise ValueError('Uxn scalar output differs: ' + runtime)
                except (sp.SubprocessError, ValueError, OSError) as error:
                    abort_capture(report, args.output, error, phase='preparation validation',
                                  case='uxn16', runtime=runtime, variant=variant)
                cell['variants'][variant] = dict(artifact=footprint(artifact),
                    reference_stdout=expected.decode(), command=list(map(str, command)), rounds=rounds)
                commands['uxn16', runtime, variant] = (command, expected, b'')
            cell.update(status='verified', reason='Actual host output checked against independent Python oracle')
            print('uxn16', runtime, cell['status'], flush=True)
    for case, cells in report['matrix'].items():
        if cells['zx01']['status'] == 'verified' and cells['c']['status'] != 'verified':
            abort_capture(report, args.output, ValueError('Native C reference missing: ' + case),
                          phase='reference audit', case=case)
    for runtime in RUNTIMES:
        entry = next((v['command'][0] for cells in report['matrix'].values()
                      for k, c in cells.items() if k == runtime
                      for v in c.get('variants', {}).values()), None)
        if entry:
            report['runtime_files'][runtime] = dict(executable=footprint(entry), dependencies=dependencies(entry),
                scope='Native Hello reference executable; includes program' if runtime == 'c' else 'Runtime host executable')
    for cells in report['matrix'].values():
        for cell in cells.values():
            cell['metrics'] = dict(
                artifact_size='measured' if cell.get('variants') else 'unmeasured',
                output_validation='verified' if cell['status'] == 'verified' else cell['status'],
                validation_loading_time='unmeasured; no separate phase probe for this contract',
                process_time='measured' if args.pairs and cell['status'] == 'verified' else 'unmeasured',
                execution_only='unmeasured', allocation_counts='unmeasured',
                peak_rss='measured via Linux wait4' if args.pairs and cell['status'] == 'verified' else 'unmeasured')
    frozen = {str(p): sha(p) for p in HERE.iterdir() if p.is_file()}
    for row in report['saved_evidence'].values():
        if 'sha256' in row:
            frozen[str(ROOT / row['path'])] = row['sha256']
    for p in (HERE.parent / 'uxn').iterdir():
        if p.is_file():
            frozen[str(p)] = sha(p)
    for cells in report['matrix'].values():
        for cell in cells.values():
            for v in cell.get('variants', {}).values():
                frozen[v['artifact']['path']] = v['artifact']['sha256']
    for row in report['runtime_files'].values():
        frozen[row['executable']['path']] = row['executable']['sha256']
        for dependency in row['dependencies']['files']:
            frozen[dependency['path']] = dependency['sha256']
    for row in report['toolchain'].values():
        frozen[row['path']] = row['sha256']
    for record in report['builds']:
        frozen.update(record['input_sha256'])
    report['frozen_sha256'] = frozen
    if args.current_sdk:
        frozen[str(args.current_sdk.resolve())] = sha(args.current_sdk)
    if args.conditions:
        frozen[str(args.conditions.resolve())] = sha(args.conditions)
    if args.pairs:
        launcher = BUILD / 'zx01-comparison-resource'
        report['measurement_launcher'] = footprint(launcher)
        frozen[str(launcher)] = sha(launcher)
        report['timing_start'] = observation(conditions.get('profile_pids', []))
    for pair in range(args.pairs):
        for case, cells in report['matrix'].items():
            hosts = [r for r in RUNTIMES if cells[r]['status'] == 'verified']
            if hosts:
                offset = pair % len(hosts)
                hosts = hosts[offset:] + hosts[:offset]
            if pair % 2:
                hosts.reverse()
            for variant in ('startup', 'workload'):
                for runtime in hosts:
                    command, expected, data = commands[case, runtime, variant]
                    try:
                        result = completed([BUILD / 'zx01-comparison-resource', *command], data)
                    except (sp.SubprocessError, OSError) as error:
                        abort_capture(report, args.output, error, phase='timing',
                                      case=case, runtime=runtime, variant=variant, pair=pair)
                    match = re.fullmatch(rb'ZX01_RESOURCE (\d+) (\d+) (\d+)\n', result.stderr)
                    if result.returncode or result.stdout != expected or not match:
                        error = sp.CalledProcessError(result.returncode, command,
                                                     output=result.stdout, stderr=result.stderr)
                        abort_capture(report, args.output, error, phase='timing validation',
                                      case=case, runtime=runtime, variant=variant, pair=pair,
                                      expected_stdout=expected.decode())
                    elapsed, rss, cpu = map(int, match.groups())
                    cells[runtime]['samples'].append(dict(pair=pair, variant=variant,
                        launch_exit_ns=elapsed, peak_kib=rss, cpu_ns=cpu))
                    if variant == 'workload' and case not in ('hello', 'io'):
                        n = cells[runtime]['variants'][variant]['rounds']
                        cells[runtime]['samples'][-1]['launch_inclusive_rounds_per_second'] = n * 1e9 / elapsed
        print(f'Timing pair {pair + 1}/{args.pairs} complete', flush=True)
    if args.pairs:
        report['timing_end'] = observation(conditions.get('profile_pids', []))
        for cells in report['matrix'].values():
            for cell in cells.values():
                if cell['samples']:
                    cell['statistics'] = {variant: {metric: summary([
                        s[metric] for s in cell['samples'] if s['variant'] == variant])
                        for metric in ('launch_exit_ns', 'peak_kib', 'cpu_ns')}
                        for variant in ('startup', 'workload')}
                    rates = [s['launch_inclusive_rounds_per_second'] for s in cell['samples']
                             if 'launch_inclusive_rounds_per_second' in s]
                    if rates:
                        cell['launch_inclusive_rounds_per_second'] = summary(rates)
    try:
        for path, digest in frozen.items():
            if sha(path) != digest:
                raise ValueError('Input/tool changed during capture: ' + path)
        if {p.name: sha(p) for p in HERE.iterdir() if p.is_file()} != report['sources']:
            raise ValueError('Harness sources changed during capture')
        if args.current_sdk:
            sdk_receipt(args.current_sdk)
    except (ValueError, OSError) as error:
        abort_capture(report, args.output, error, phase='final fingerprint audit')
    report['capture_status'] = 'verified'
    with args.output.open('x') as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
    if args.markdown:
        with args.markdown.open('x') as stream:
            stream.write(markdown(report))


if __name__ == '__main__':
    main()
