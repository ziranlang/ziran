"""Independent cold Python check using the instrumented encode-control.patch build."""
from hashlib import file_digest
from itertools import permutations
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

here = Path(__file__).resolve().parent
root = here.parents[3]
compiler = root / 'build/ziran-compile'
controls = {'baseline': {'ZIRAN_COUNTER_BASELINE': '1'},
            'scalar': {'ZIRAN_ENCODE_SCALAR': '1'}, 'optimized': {}}


def digest(path):
    with path.open('rb') as stream:
        return file_digest(stream, 'sha256').hexdigest()


def capture(source, arm, diagnostic):
    with tempfile.TemporaryDirectory() as folder:
        env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_')}
        env.update(controls[arm], ZIRAN_ROOT=str(root), XDG_CACHE_HOME=folder,
                   ZIRAN_C99_CACHE='0', ZIRAN_COMPILER_PROFILE=str(int(diagnostic)))
        image = Path(folder) / 'out.zx'
        command = [compiler, 'build', source, '--target', 'zx', '-o', image]
        start = time.monotonic_ns()
        run = subprocess.run(command, env=env, cwd=root, capture_output=True, timeout=60, check=True)
        elapsed = time.monotonic_ns() - start
        row = dict(arm=arm, wall_ns=elapsed, image_sha256=digest(image))
        if diagnostic:
            profile, = [json.loads(line) for line in run.stderr.splitlines() if line.startswith(b'{"compiler_profile":')]
            records = profile['records']
            flags = [r['count'] for r in records if r['phase'] == 'encode.control']
            if flags != [list(controls).index(arm) + 1] or profile['incomplete'] or profile['abandoned_scopes']:
                raise ValueError('invalid diagnostic control or profile')
            if sum(r['self_ns'] for r in records) + profile['unscoped_ns'] != profile['elapsed_ns']:
                raise ValueError('inconsistent profile accounting')
            for record in records:
                record['module'] = record['module'].replace(str(source), '$INPUT').replace(str(root), '$ROOT')
            row['profile'] = profile
        env['ZIRAN_COMPILER_PROFILE'] = '0'
        subprocess.run([compiler, 'inspect', image], cwd=root, env=env, check=True,
                       stdout=subprocess.DEVNULL, timeout=60)
        return row


def main():
    fixture = json.loads((here / 'languages-final.json').read_text())['cases']['py']['versions']['original']
    binary = digest(compiler)
    rows = []
    with tempfile.TemporaryDirectory() as work:
        source = Path(work) / 'main.py'
        source.write_text(fixture['text'])
        for trial, order in enumerate([tuple(controls)] + list(permutations(controls)) * 2):
            for arm in order:
                row = capture(source, arm, trial == 0)
                if digest(source) != fixture['sha256'] or digest(compiler) != binary:
                    raise ValueError('input or compiler changed')
                if rows and rows[0]['image_sha256'] != row['image_sha256']:
                    raise ValueError('nonidentical images')
                rows.append(dict(trial=trial, **row))
    with (root / 'build/python-encode-check.json').open('x') as output:
        json.dump(dict(compiler_sha256=binary, source_sha256=fixture['sha256'], rows=rows), output, indent=2)
        output.write('\n')
    for arm in controls:
        print(arm, median(r['wall_ns'] for r in rows if r['trial'] and r['arm'] == arm) / 1e6)


if __name__ == '__main__':
    main()
