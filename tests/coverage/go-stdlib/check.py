"""Compare Go examples on the default SDK or typed ZX against the Go toolchain."""
import argparse
import json
import os
import subprocess
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
root = here.parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--typed', action='store_true', help='compile with gonative and the SDK C99 frontend')
parser.add_argument('programs', nargs='*', help='example names without .go (default: every example)')
args = parser.parse_args()
frontend = root / 'src/compiler/frontends/go'
os.environ['ZIRAN_ROOT'] = str(root)
os.environ['GOROOT'] = subprocess.check_output(['go', 'env', 'GOROOT'], text=True).strip()
if not args.typed:
    subprocess.check_call(['python3', frontend / 'tests/sdk/go_modules.py'])
passed = set()
failed = set()
with tempfile.TemporaryDirectory() as tmp:
    shared = here / 'programs'
    native = frontend / 'native/tests'
    sources = {file.stem: file for file in sorted(shared.glob('*.go'))}
    if args.typed:
        typed = ('addresses', 'atomic', 'binary', 'buffered', 'buffers', 'calendar', 'certificates', 'cipher_api', 'codecs',
                 'commands', 'crypto_api', 'ed25519_verify', 'embedded', 'faults', 'file_deadlines', 'file_methods', 'files', 'flags',
                 'http_files', 'http_handlers', 'http_messages', 'http_unix', 'integers', 'interfaces', 'json_api',
                 'json_records', 'log_methods', 'logger_fatal', 'logger_fatalf', 'logger_fatalln',
                 'mapping', 'panics', 'pinning', 'pixels', 'precision', 'process',
                 'radix', 'random', 'regexp', 'rsa_keys', 'socket_control', 'socket_files', 'sockets', 'sql_values',
                 'standard_packages', 'structured', 'synchronization', 'syscall_paths', 'syscall_values', 'unix_network', 'url')
        for name in typed:
            key = 'native_' + name if name in ('files', 'process') else name
            if key in sources:
                parser.error(f'duplicate program name: {key}')
            sources[key] = native / (name + '.go')
    if args.programs:
        unknown = set(args.programs) - sources.keys()
        if unknown:
            parser.error('unknown programs: ' + ', '.join(sorted(unknown)))
        sources = {name: sources[name] for name in args.programs}
    # Each directory can have its own files.go and process.go. Keep their
    # direct calls separate even when the caller selects just one of them.
    calls = {}
    for directory in (shared, native):
        files = {file.stem: name for name, file in sources.items() if file.parent == directory}
        if files:
            command = ['go', 'run', here / 'calls.go', '--', *(sources[name] for name in files.values())]
            ids = json.loads(subprocess.check_output(command, cwd=root))
            for stem, name in files.items():
                calls[name] = ids[stem]
    # The independent typed examples also exercise packages outside the pinned inventory.
    inventory = json.loads((here / 'inventory.json').read_text())
    selected = {row['id'] for row in inventory['features'] if '.' not in row['category'].split('/')[0]}
    # These console programs need the process provider. The runner also has
    # an order-only prerequisite for the optional HTML provider, which none
    # of these images use. Keep its build independent of the Go tests.
    directory = Path(os.environ.get('BUILD_DIR', 'build'))
    compiler, runner = directory / 'ziran-compile', directory / 'ziran-run'
    subprocess.run(['make', '-s', '-o', directory / 'zx-html.so', compiler, runner,
                    directory / 'zx-process.so'], cwd=root, check=True)
    if args.typed:
        tool = Path(tmp) / 'gonative'
        subprocess.run(['go', 'build', '-o', tool, '.'], cwd=frontend / 'native', check=True, timeout=120)
    for name, ids in calls.items():
        file = sources[name]
        ids = selected.intersection(ids)
        if not ids:
            parser.error(f'{name} has no calls in the pinned standard library inventory')
        fixture = file.with_suffix('.stdin')
        stdin = fixture.read_bytes() if fixture.exists() else b''
        status = 0
        # Native examples also use Go's builtin println, which writes to
        # stderr. Match the frontend suite's combined output comparison.
        combined = file.parent == native
        ref_dir = run_dir = root
        if name in ('native_files', 'mapping', 'http_files'):
            ref_dir, run_dir = (Path(tmp) / (name + suffix) for suffix in ('-go', '-zx'))
            ref_dir.mkdir()
            run_dir.mkdir()
        if 'runtime.Breakpoint' in ids:
            binary = Path(tmp) / 'reference'
            subprocess.run(['go', 'build', '-o', binary, file], cwd=root, check=True, timeout=60)
            expected = subprocess.check_output(['python3', here / 'trap.py', binary], cwd=root, timeout=30)
        elif any(key == 'os.Exit' or key.startswith(('log.Fatal', 'log.Logger.Fatal')) for key in ids):
            binary = Path(tmp) / 'reference'
            subprocess.run(['go', 'build', '-o', binary, file], cwd=root, check=True, timeout=60)
            ref = subprocess.run([binary], input=stdin, cwd=root, capture_output=True, timeout=60)
            assert ref.returncode > 0 and not ref.stderr, file
            expected, status = ref.stdout, ref.returncode
        else:
            ref = subprocess.run(['go', 'run', file], input=stdin, cwd=ref_dir, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT if combined else None, timeout=60)
            if ref.returncode:
                parser.error(f'{name} failed in Go ({ref.returncode}): {ref.stdout[-800:]!r}')
            expected = ref.stdout
            if combined and not expected:
                parser.error(f'{name} produced no reference output')
        image = Path(tmp) / (name + '.zx')
        source = file
        if args.typed:
            source = image.with_suffix('.c')
            build = subprocess.run([tool, '-root', frontend / 'native', '-o', source, file],
                                   cwd=root, capture_output=True, timeout=120)
            if build.returncode:
                print(name, 'typed lowering:', build.stderr.decode(errors='replace')[:400])
                failed.update(ids)
                continue
        build = subprocess.run([compiler, 'build', source, '-o', image], cwd=root, capture_output=True, timeout=120)
        if args.typed:
            source.unlink()
        if build.returncode:
            print(name, build.stderr.decode(errors='replace')[:400])
            failed.update(ids)
            continue
        command = [root / runner, image]
        if 'runtime.Breakpoint' in ids:
            command = ['python3', here / 'trap.py', runner, image]
        # Generating a fresh 2048-bit RSA key takes a variable number of trials.
        timeout = 180 if name == 'rsa_keys' else 30
        try:
            result = subprocess.run(command, input=stdin, cwd=run_dir, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT if combined else subprocess.PIPE, timeout=timeout)
        except subprocess.TimeoutExpired:
            print(name, 'execution timed out after', timeout, 'seconds')
            failed.update(ids)
            continue
        if result.returncode != status or result.stdout != expected or (status and result.stderr):
            at = next((i for i, (a, b) in enumerate(zip(expected, result.stdout)) if a != b),
                      min(len(expected), len(result.stdout)))
            sample = slice(max(0, at - 60), at + 180)
            print(name, 'at byte', at, 'expected', status, expected[sample], 'got', result.returncode,
                  result.stdout[sample], (result.stderr or b'')[:250])
            failed.update(ids)
        else:
            passed.update(ids)
            print('pass', name + '.go', len(ids))
print('typed ZX' if args.typed else 'SDK ZX', len(calls), 'programs,', len(passed - failed), 'passed,', len(failed), 'failed,',
      len(selected - passed - failed), 'untested in this run')
if failed:
    raise SystemExit(1)
