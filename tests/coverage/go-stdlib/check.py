"""Quick local differential check for the same programs as the frozen report."""
import json
import os
import subprocess
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
root = here.parents[2]
os.environ['GOROOT'] = subprocess.check_output(['go', 'env', 'GOROOT'], text=True).strip()
subprocess.check_call(['python3', str(root / 'src/compiler/frontends/go/tests/sdk/go_modules.py')])
passed = set()
failed = set()
with tempfile.TemporaryDirectory() as tmp:
    calls = json.loads(subprocess.check_output(['go', 'run', here / 'calls.go'], cwd=root))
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
        build = subprocess.run(['./ziran', 'build', file, '-o', image], cwd=root, capture_output=True, timeout=120)
        if build.returncode:
            print(file.name, build.stderr.decode()[:180])
            failed.update(ids)
            continue
        command = ['./ziran', 'run', image]
        if 'runtime.Breakpoint' in ids:
            runner = Path(os.environ.get('BUILD_DIR', 'build')) / 'ziran-run'
            subprocess.run(['make', '-s', runner, runner.parent / 'zx-process.so'], cwd=root, check=True, timeout=120)
            command = ['python3', here / 'trap.py', runner, image]
        result = subprocess.run(command, input=stdin, cwd=root, capture_output=True, timeout=30)
        if result.returncode != status or result.stdout != expected or (status and result.stderr):
            print(file.name, 'expected', expected, 'got', result.stdout[:250], result.stderr[:180])
            failed.update(ids)
        else:
            passed.update(ids)
            print('pass', file.name, len(ids))
print(len(passed - failed), 'passed,', len(failed), 'failed')
if failed:
    raise SystemExit(1)
