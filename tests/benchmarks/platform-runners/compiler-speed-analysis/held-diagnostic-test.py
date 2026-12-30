"""Private fixture only. Link the existing solver as oracle and wrap its entry for the probe."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import resource
import runpy
import subprocess
import tempfile
import time

D = runpy.run_path(str(Path(__file__).with_name('held-diagnostic.py')))
ROOT, HERE, HEADER, sha, fields = (D[k] for k in ('ROOT', 'HERE', 'HEADER', 'sha', 'FIELDS'))


def check(ok, message):
    if not ok:
        raise ValueError(message)


def validate(log):
    lines = log.splitlines()
    check(1 <= len(lines) <= 13 and lines[-1] == f'HELD_DONE {len(lines)-1}', 'round count')
    totals = Counter()
    rounds = []
    for i, line in enumerate(lines[:-1], 1):
        check(line.startswith('HELD_ROUND '), 'unexpected diagnostic')
        r = json.loads(line[11:])
        check(r['round'] == i and r['cpu_ns'] > 0 and 0 < r['meter_bytes'] <= 8192, 'round')
        rows = {}
        for kind, *values in r['rows']:
            check(0 <= kind < r['kinds'] and kind not in rows and len(values) == len(fields), 'kind')
            check(all(type(v) is int and v >= 0 for v in values), 'counter')
            visits, actions, eligible, mutated = values[:4]
            check(visits >= actions >= eligible >= mutated and visits > 0, 'guard counts')
            check(mutated <= sum(values[4:-1]) and bool(mutated) == any(values[4:-1]), 'events')
            check(not values[-1] or eligible, 'unguarded change request')
            rows[kind] = actions
            totals.update(dict(zip(fields, values)))
            if i > 1:
                check(visits == actions, 'structural replay')
        check(r['changed'] == int(any(row[-1] for row in r['rows'])), 'change requests')
        check(r['changed'] or i == len(lines)-1, 'continued after convergence')
        if i == 1:
            replay = {k: v for k, v in rows.items() if v}
        else:
            check(rows == replay and r['block_bytes'] == rounds[0]['block_bytes'] and
                  r['result_bytes'] >= rounds[-1]['result_bytes'], 'replay or scratch')
        # Each block has 1024 tags, 1024 pointers and a 16-byte header. A
        # two-slot N_NAME (21) or N_RETURN (9) may leave one unused slot at a boundary.
        slots, padding = r['slots'], r['padding']
        blocks = (slots + padding + 1023) // 1024
        check(slots == sum(replay.values()) + replay.get(9, 0) + replay.get(21, 0) and
              0 <= padding <= max(0, blocks - 1) and r['block_bytes'] == blocks * 9232,
              'block allocation')
        check(i == 1 or (slots, padding) == (rounds[0]['slots'], rounds[0]['padding']),
              'packed replay drift')
        delta = r['result_bytes'] - (rounds[-1]['result_bytes'] if rounds else 0)
        check(delta >= 0 and delta % 24 == 0 and delta // 24 <= sum(row[9] for row in r['rows']),
              'result allocation')
        rounds.append(r)
    check(not rounds or not rounds[-1]['changed'] or len(rounds) == 12, 'early stop')
    return rounds, totals


def forward():
    # Same collision and block boundary case as src/compiler/frontends/typescript/tests/sdk/held_results.py.
    lines = ['function invoke(f: () => void) { f(); }']
    for i in range(300):
        lines.append(f'function outer{i}() {{ const inner = () => read{i}(); return inner(); }}')
    for i in range(300):
        lines.append(f'function read{i}() {{ let x: string | number; x = 1; '
                     f'invoke(() => {{ x = "v{i}"; }}); return x + 2; }}')
    lines.extend(f'console.log(outer{i}());' for i in range(300))
    return '\n'.join(lines) + '\n'


def chain():
    callers = [f'function link{i}() {{ return link{i+1}(); }}' for i in range(15)]
    return '\n'.join(callers + ['function invoke(f: () => void) { f(); }',
                               'function link15() { let x: string | number; x = 1; '
                               'invoke(() => { x = "v"; }); return x + 2; }',
                               'console.log(link0());']) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-preimage', action='store_true',
                        help='verify the reviewed build and diagnostic inputs without compiling')
    args = parser.parse_args()
    start = time.monotonic()
    text, patch = D['instrument']()
    subprocess.run(['git', 'apply', '--check', '-'], cwd=ROOT/'src/compiler', input=patch,
                   text=True, check=True)
    base = Path(os.environ.get('XDG_CACHE_HOME') or Path.home()/'.cache')
    cache = base/'ziran/projects'/sha(os.fsencode(ROOT))/'compiler'
    archives = [cache/'compiler.a', *(ROOT/f'build/libziran-{k}.a' for k in
                                     D['FRONTENDS'])]
    manifest = cache/'compiler.json'
    fixture = HERE/'held-diagnostic-fixture.c'
    flow = HEADER.with_name('flow_effects.h')
    tools = [HERE/name for name in ('held-diagnostic.py', 'held-diagnostic.h',
                                    'held-diagnostic-test.py')]
    inputs = [*archives, manifest, fixture, flow, HEADER, ROOT/'build/ziran-compile', *tools]

    def hashes():
        return {p.name: sha(p.read_bytes()) for p in inputs}

    before = hashes()
    meta = json.loads(manifest.read_text())
    deps = meta['units']['src/compiler/semantics/checking/check.c']
    check(before['compiler.a'] == meta['digest'] and deps[str(HEADER.relative_to(ROOT))] ==
          D['PREIMAGE'], 'archive provenance')
    # Normalize relative include paths, checking even duplicate dependency entries.
    dependencies = {}
    for unit in ('check.c', 'check_flow.c'):
        for path, digest in meta['units']['src/compiler/semantics/checking/' + unit].items():
            file = (ROOT/path).resolve()
            if file.is_relative_to(ROOT):
                check(sha(file.read_bytes()) == digest, f'stale archive dependency {file.name}')
                dependencies[str(file.relative_to(ROOT))] = digest
    check(str(flow.relative_to(ROOT)) in dependencies, 'missing FlowDoubt dependency')
    report = {'inputs': before, 'dependencies': dependencies, 'patch': sha(patch.encode()), 'patched': sha(text.encode())}
    if args.check_preimage:
        reviewed = json.loads((HERE/'held-diagnostic-results.json').read_text())
        for key, value in report.items():
            check(reviewed[key] == value, f'preimage mismatch in {key}')
        print('Verified reviewed diagnostic inputs and build', before['ziran-compile'])
        return
    definition = flow.read_text().split('struct FlowDoubt {', 1)[1].split('};', 1)[0]
    source = fixture.read_text().replace('/* FLOW_DOUBT_DEFINITION */',
                                         'struct FlowDoubt {' + definition + '};')
    probe = '#define frontend_held_types __wrap_frontend_held_types\n#define check_covers diagnostic_covers\n' + text + '\n#undef frontend_held_types\n#undef check_covers\n'
    report['fixture_binaries'] = {}
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as directory:
        tmp = Path(directory)
        for arm in ('oracle', 'probe'):
            flags = ['-Wl,--wrap=frontend_held_types'] if arm == 'probe' else []
            unit = source.replace('/* SOLVER_UNDER_TEST */', probe if flags else '')
            subprocess.run(['cc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror', '-DZIRAN_NATIVE',
                            '-MMD', '-MF', tmp/'headers.d', '-Isrc', '-x', 'c', '-', '-x', 'none', *flags, '-Wl,--start-group',
                            *archives, '-Wl,--end-group', '-lm', '-o', tmp/arm], cwd=ROOT,
                           input=unit, text=True, check=True, timeout=30)
            headers = (tmp/'headers.d').read_text().split(':', 1)[1].replace(chr(92), ' ').split()
            used = {str((ROOT/h).resolve().relative_to(ROOT)) for h in headers}
            check(used and used <= dependencies.keys(), 'unverified project header')
            report['fixture_binaries'][arm] = sha((tmp/arm).read_bytes())
        for case, ts in [('snapshot', None), ('replacement', None), ('plain', 'const a = 1;\n'), ('forward', forward()), ('chain', chain())]:
            if ts:
                (tmp/'held.ts').write_text(ts)
            outputs = []
            for arm in ('oracle', 'probe'):
                env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(tmp/case/arm),
                           ZIRAN_C99_CACHE='0', ZIRAN_COMPILER_PROFILE='0')
                env.pop('HELD_SNAPSHOT', None)
                if not ts:
                    env['HELD_SNAPSHOT'] = case
                result = subprocess.run([tmp/arm], cwd=tmp, env=env, capture_output=True, timeout=20)
                check(result.returncode == 0, (case, arm, result.returncode))
                if ts:
                    outputs.append((tmp/'out.zx').read_bytes())
                    (tmp/'out.zx').unlink()
                else:
                    outputs.append(result.stdout)
                if arm == 'oracle':
                    check(not result.stderr, 'unexpected oracle diagnostics')
                else:
                    rounds, totals = validate(result.stderr.decode())
            check(outputs[0] and outputs[0] == outputs[1], 'oracle mismatch')
            if case == 'snapshot':
                # Two unresolved names and a parameter without an initializer skip replay.
                check([totals[k] for k in fields] == [31, 27, 25, 8, 6, 6, 1, 2, 1, 1, 1, 1, 9],
                      f'unexpected snapshot effects {totals}')
            elif case == 'replacement':
                check(rounds[-1]['result_bytes'] == 24 and totals['result'] == 2, 'result replacement')
            elif case == 'chain':
                check(len(rounds) == 12 and rounds[-1]['changed'], 'round cap')
            elif case == 'plain':
                check(not rounds, 'unexpected rounds')
            else:
                check(len(rounds) >= 3 and totals['result'] > 256 and rounds[0]['block_bytes'] > 32768,
                      'missing cross-block propagation')
            report[case] = dict(input_sha256=sha(ts.encode()) if ts else before[fixture.name], output=sha(outputs[0]), bytes=len(outputs[0]), rounds=len(rounds),
                                totals=totals, scratch=rounds[-1]['block_bytes'] + rounds[-1]['result_bytes'] if rounds else 0,
                                round_data=rounds, log_bytes=len(result.stderr))
    check(all(sha((ROOT/p).read_bytes()) == h for p, h in dependencies.items()), 'header drift')
    check(hashes() == before and D['instrument']() == (text, patch), 'inputs changed')
    report.update(child_peak_kib=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss,
                  seconds=round(time.monotonic()-start, 3))
    report['fields'] = ['kind', *fields]
    print('{\n' + ',\n'.join('  ' + json.dumps(k) + ': ' + json.dumps(v) for k, v in report.items()) + '\n}')


if __name__ == '__main__':
    main()
