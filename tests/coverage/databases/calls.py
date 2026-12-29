"""Record direct C API calls made by successful ZX clients, independently of linking."""
import argparse
from datetime import UTC, datetime
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from client import DATA, ENV, ROOT, HEADERS

# The fixture performs its own assertions. Measure calls at the caller boundary,
# after including the public header, so implementation helpers cannot add hits.
FIXTURES = {
    'sqlite-c': ('sqlite', ['portable', 'str', 'statement']),
    'postgresql': ('libpq', ['client', 'results', 'conninfo', 'encoding']),
    'mysql': ('mysql', ['client', 'options', 'trace', 'statements', 'results']),
    'duckdb': ('duckdb', ['values']),
}


def run(work, header, names, source):
    if not names or any(not re.fullmatch(r'[A-Za-z_]\w*', name) for name in names):
        raise ValueError('Invalid API names')
    wrapper = work / 'instrument.c'
    defines = '\n'.join(f'#define {name}(...) (zx_coverage_hit({i}), {name}(__VA_ARGS__))'
                        for i, name in enumerate(names))
    wrapper.write_text(f'''#include <{header}>
#include <stdio.h>
static unsigned char zx_hits[{len(names)}];
static void zx_coverage_hit(int i) {{ zx_hits[i] = 1; }}
{defines}
#define main zx_fixture
#include "{os.path.relpath(source, work)}"
#undef main
int main(void) {{
  int rc = zx_fixture();
  printf("\\nZX-CALLS %d ", rc);
  for (int i = 0; i < {len(names)}; ++i) putchar(zx_hits[i] ? '1' : '0');
  putchar('\\n');
  return rc;
}}
''')
    proc = subprocess.run([ROOT / 'ziran', 'run', wrapper], cwd=ROOT, env=ENV,
                          capture_output=True, timeout=90)
    if proc.returncode:
        raise RuntimeError(f'{source.name} failed: {proc.stderr[-1000:]!r} {proc.stdout[-200:]!r}')
    match = re.search(rb'\nZX-CALLS 0 ([01]+)\n\Z', proc.stdout)
    if not match or len(match[1]) != len(names) or b'1' not in match[1]:
        raise RuntimeError(f'{source.name} produced no valid call trace')
    return [name for name, flag in zip(names, match[1]) if flag == ord('1')]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    subprocess.run([ROOT / 'ziran', 'run', DATA / 'example.c'], cwd=ROOT, env=ENV, check=True, timeout=90)
    clients = json.loads((DATA / 'client.json').read_bytes())
    output = DATA / 'calls.json'
    records = {}
    with TemporaryDirectory(prefix='zx-client-calls-') as directory:
        work = Path(directory)
        control = work / 'control.c'
        control.write_text('int main(void) { char out[8]; if (0) mysql_hex_string(out,"a",1); '
                           'return mysql_escape_string(out,"a",1) != 1; }\n')
        if run(work, 'mysql.h', ['mysql_hex_string', 'mysql_escape_string'], control) != ['mysql_escape_string']:
            raise RuntimeError('The inactive branch was counted or the executed call was lost')
        for key, (module, files) in FIXTURES.items():
            rows = clients[key]['functions']
            names = [name for name, row in rows.items() if row['status'] == 'pass']
            tests = {}
            for filename in files:
                source = ROOT / 'modules' / module / 'tests' / (filename + '.c')
                hits = run(work, HEADERS[key], names, source)
                tests[source.relative_to(ROOT).as_posix()] = {
                    'sha256': sha256(source.read_bytes()).hexdigest(), 'calls': hits}
                print(source.name, len(hits), 'calls')
            records[key] = tests
            print(key, len({f for fixture in tests.values() for f in fixture['calls']}), '/', len(rows))
    if args.check:
        if json.loads(output.read_bytes())['clients'] != records:
            raise SystemExit('Client execution coverage changed. Rerun calls.py.')
    else:
        snapshot = dict(utc=datetime.now(UTC).date().isoformat(), clients=records)
        output.write_text(json.dumps(snapshot, indent=2) + '\n')


if __name__ == '__main__':
    main()
