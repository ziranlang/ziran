"""Check post-freeze build rules and capture code against their recorded Git blobs."""
import ast
import hashlib
import json
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, 'scripts')
from coverage_validation import archived_makefile, script_build_rules, javascript_driver_matches


def entry(snapshot, path):
    item, = [i for i in snapshot['inputs'] if i['path'] == path]
    return item


def graph(snapshot, path):
    row = entry(snapshot, path)
    data = subprocess.check_output(['git', 'cat-file', 'blob', snapshot['commit'] + ':' + path])
    if not row['tracked'] or row['modified'] or hashlib.sha256(data).hexdigest() != row['sha256']:
        raise ValueError('Unverified coverage capture tool')
    names = {'git', 'digest', 'javascript_inputs', 'package_sources', 'directory_inputs', 'capture'}
    functions = [ast.dump(f) for f in ast.parse(data).body if isinstance(f, ast.FunctionDef) and f.name in names]
    if len(functions) != len(names):
        raise ValueError('Missing coverage capture function')
    return functions


def verify(old, new):
    if entry(old, 'Makefile')['sha256'] != entry(new, 'Makefile')['sha256']:
        if not archived_makefile(old, new, script_build_rules):
            raise ValueError('Changed JavaScript build rules')
    path = 'tests/coverage/run.ts'
    if entry(old, path)['sha256'] != entry(new, path)['sha256'] and not javascript_driver_matches(old, new):
        raise ValueError('Unverified JavaScript coverage driver')
    path = 'scripts/site_coverage.py'
    if entry(old, path)['sha256'] != entry(new, path)['sha256'] and graph(old, path) != graph(new, path):
        raise ValueError('Changed JavaScript input capture')


if __name__ == '__main__':
    verify(*(json.loads(Path(file).read_text()) for file in sys.argv[1:]))
