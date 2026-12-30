"""Quick local differential check for the same programs as the frozen report."""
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
os.environ['GOROOT'] = subprocess.check_output(['go', 'env', 'GOROOT'], text=True).strip()
if not args.typed:
    subprocess.check_call(['python3', frontend / 'tests/sdk/go_modules.py'])
passed = set()
failed = set()
with tempfile.TemporaryDirectory() as tmp:
    calls = json.loads(subprocess.check_output(['go', 'run', here / 'calls.go'], cwd=root))
    if args.programs:
        unknown = set(args.programs) - calls.keys()
        if unknown:
            parser.error('unknown programs: ' + ', '.join(sorted(unknown)))
        calls = {name: calls[name] for name in args.programs}
    if args.typed:
        tool = Path(tmp) / 'gonative'
        subprocess.run(['go', 'build', '-o', tool, '.'], cwd=frontend / 'native', check=True, timeout=120)
    for name, ids in calls.items():
        file = here / 'programs' / (name + '.go')
        fixture = file.with_suffix('.stdin')
        stdin = fixture.read_bytes() if fixture.exists() else b''
        status = 0
        if 'runtime.Breakpoint' in ids:
            binary = Path(tmp) / 'reference'
            subprocess.run(['go', 'build', '-o', binary, file], cwd=root, check=True, timeout=60)
            expected = subprocess.check_output(['python3', here / 'trap.py', binary], cwd=root, timeout=30)
        elif any(key == 'os.Exit' or key.startswith('log.Fatal') for key in ids):
            binary = Path(tmp) / 'reference'
            subprocess.run(['go', 'build', '-o', binary, file], cwd=root, check=True, timeout=60)
            ref = subprocess.run([binary], input=stdin, cwd=root, capture_output=True, timeout=60)
            assert ref.returncode > 0 and not ref.stderr, file
            expected, status = ref.stdout, ref.returncode
        else:
            expected = subprocess.check_output(['go', 'run', file], input=stdin, cwd=root, timeout=60)
        image = Path(tmp) / (file.stem + '.zx')
        source = file
        if args.typed:
            source = image.with_suffix('.c')
            build = subprocess.run([tool, '-root', frontend / 'native', '-o', source, file],
                                   cwd=root, capture_output=True, timeout=120)
            if build.returncode:
                print(file.name, 'typed lowering:', build.stderr.decode(errors='replace')[:400])
                failed.update(ids)
                continue
        build = subprocess.run(['./ziran', 'build', source, '-o', image], cwd=root, capture_output=True, timeout=120)
        if args.typed:
            source.unlink()
        if build.returncode:
            print(file.name, build.stderr.decode(errors='replace')[:400])
            failed.update(ids)
            continue
        command = ['./ziran', 'run', image]
        if 'runtime.Breakpoint' in ids:
            runner = Path(os.environ.get('BUILD_DIR', 'build')) / 'ziran-run'
            subprocess.run(['make', '-s', runner, runner.parent / 'zx-process.so'], cwd=root, check=True, timeout=120)
            command = ['python3', here / 'trap.py', runner, image]
        result = subprocess.run(command, input=stdin, cwd=root, capture_output=True, timeout=30)
        if result.returncode != status or result.stdout != expected or (status and result.stderr):
            print(file.name, 'expected', status, expected[:350], 'got', result.returncode, result.stdout[:350], result.stderr[:250])
            failed.update(ids)
        else:
            passed.update(ids)
            print('pass', file.name, len(ids))
print('typed ZX' if args.typed else 'SDK ZX', len(calls), 'programs,', len(passed - failed), 'passed,', len(failed), 'failed')
if failed:
    raise SystemExit(1)
