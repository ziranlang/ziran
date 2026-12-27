"""Measure checked ZX01 AOT and cleverWASM JIT export calls on one Linux CPU."""
import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess

from build import check_image, digest, external_contract, EXTERNAL_CASES
from budget import execute, failure, MemoryExceeded

PAIRS, WARMUPS, SAMPLES = 4, 3, 5
TIMEOUT = 15
CLEVER = 'cbfb4f91e87743de56dfb0b502912af7e0beee0c'
CORPUS = '3756a7903f2264a7c1895a33ae2d6ef412fa23b8'


def checkpoint(path, data):
    temp = path.with_suffix('.tmp')
    temp.write_text(json.dumps(data))
    temp.replace(path)


def sample(command, expected, env, *, host_calls=None):
    try:
        proc = execute(command, phase='runtime ' + Path(command[0]).name,
                       env=env, timeout=TIMEOUT, check=False)
        elapsed = proc.resources['elapsed_ns']
    except MemoryExceeded as error:
        return {'error': 'Runtime memory allowance exceeded', **failure(error)}
    except subprocess.TimeoutExpired as error:
        return {'error': f'Exceeded {TIMEOUT} s per process', **failure(error)}
    diagnostic = dict(returncode=proc.returncode, stderr=proc.stderr.decode(errors='replace'),
                      resources=proc.resources)
    if proc.returncode:
        if Path(command[0]).name == 'clever-jit':
            errors = {2: 'Load or JIT failure', 3: 'Incomplete native compilation', 4: 'Invalid export result'}
            if proc.returncode in errors:
                return {'error': errors[proc.returncode], **diagnostic}
        return {'error': f'Process exit {proc.returncode}', **diagnostic}
    try:
        calls = [json.loads(line) for line in proc.stdout.splitlines()]
        if len(calls) != WARMUPS + SAMPLES:
            raise ValueError
        for call in calls:
            if type(call['value']) is not int or call['value'] != expected:
                return {'error': f"Expected {expected}, received {call['value']}", **diagnostic}
            if type(call['ns']) is not int or call['ns'] <= 0:
                raise ValueError
            if host_calls is not None and (type(call.get('host_calls')) is not int
                                           or call['host_calls'] != host_calls):
                return {'error': 'Incorrect external callback count', **diagnostic}
    except (KeyError, TypeError, ValueError):
        return {'error': 'Invalid sample data', **diagnostic}
    # The first export is cold within this process. Keep all warmups out of the score.
    evidence = {'host_calls': [r['host_calls'] for r in calls]} if host_calls is not None else {}
    return {'warmup_ms': [r['ns'] / 1e6 for r in calls[:WARMUPS]],
            'ms': [r['ns'] / 1e6 for r in calls[WARMUPS:]], 'process_ms': elapsed / 1e6,
            **evidence, **diagnostic}


def execution_contract(work, case, folder, build):
    contract = build.get('execution_contract')
    if contract is None:
        if case['id'] in EXTERNAL_CASES:
            raise ValueError('Missing external-call execution contract')
        return None
    if contract != external_contract(case, work / 'zx-host'):
        raise ValueError('External-call execution contract changed')
    if (digest(folder / 'graph.json') != build['graph_sha256']
            or digest(folder / 'bench.c') != build['source_sha256']
            or digest(folder / 'bench.zx') != build['graph_image_sha256']):
        raise ValueError('External guest graph or adapter changed')
    return contract


def zx_command(work, app, contract):
    if contract is None:
        return [work / 'ziran-run', '--config', app / 'launch.json']
    return [work / contract['driver'], app / 'launch.json', str(contract['calls']),
            str(contract['imported']), str(contract['argument'])]


def call_targets(functions, body_id, name, skip=()):
    """Distinct direct call edges from one body to bodies carrying a name."""
    targets = set()
    for block in functions[body_id]['blocks']:
        for instruction in block['instructions']:
            if instruction['op'] == 'call':
                target = instruction['operands'][0]
                if target not in skip and functions[target]['name'] == name:
                    targets.add(target)
    return targets


def wrapper_executes_callee(functions, wrapper_id, implementation_id):
    """Prove from the compiler's graph that the wrapper executes its callee
    exactly once per entry and returns the callee's result. The callee call
    must be the wrapper's only call; the only other control ops are
    single-edge jumps and returns passing the call's result back. A
    conditional branch, throw, try or await anywhere leaves the executed path
    unproven."""
    blocks = functions[wrapper_id]['blocks']
    visited = set()
    current = 0
    call_result = None
    while type(current) is int and 0 <= current < len(blocks) and current not in visited:
        visited.add(current)
        instructions = blocks[current]['instructions']
        if not instructions:
            return None
        for instruction in instructions[:-1]:
            if instruction['op'] in ('line', 'undefined'):
                continue
            if (instruction['op'] != 'call' or call_result is not None
                    or instruction['operands'][:1] != [implementation_id]
                    or instruction.get('result') is None):
                return None
            call_result = instruction['result']
        end = instructions[-1]
        if end['op'] == 'return':
            if call_result is not None and end['operands'] == [call_result]:
                return 'unique unconditional wrapper call returning the callee result'
            return None
        if end['op'] != 'jump' or len(end.get('edges', [])) != 1:
            return None
        current = end['edges'][0]['target']
    return None


def typed_external_chain(graph, export, wrapper, guest):
    """Check both forwarding calls when the static guest has no ABI clone.

    The export takes and returns f64 at the ABI boundary. Only the exact
    f64 -> i32 -> call -> f64 sequence passes, including the data flow. The
    typed bench_call must forward its argument and return the guest result.
    """
    functions = graph['functions']
    signatures = graph.get('signatures', [])
    if len({functions[i]['module'] for i in (export, wrapper, guest)}) != 1:
        return False
    for index, kind in [(export, 'f64'), (wrapper, 'i32'), (guest, 'i32')]:
        sig = functions[index]['signature']
        if (not 0 <= sig < len(signatures) or signatures[sig] !=
                {'parameters': [kind], 'result': kind, 'convention': 0}):
            return False
    for index, kind, target in [(export, 'f64', wrapper), (wrapper, 'i32', guest)]:
        blocks = functions[index]['blocks']
        if len(blocks) != 1 or blocks[0]['parameters'] != [{'id': 0, 'type': kind}]:
            return False
        expected = ([('convert', [6, 0], 1), ('call', [target, 1], 2),
                     ('convert', [4, 2], 3), ('return', [3], None)] if index == export else
                    [('call', [target, 0], 1), ('return', [1], None)])
        if [(op['op'], op['operands'], op.get('result'))
                for op in blocks[0]['instructions']] != expected:
            return False
    return True


def external_bodies(graph, source, entered, calls):
    """Resolve the external-call chain inside one captured guest graph.

    Compiled ABI wrappers share their names with the adapter originals, so
    names alone are ambiguous. The exported body comes from the export's
    writes, and the same-name implementation and the original guest come from
    direct call edges, with signatures pairing each implementation with its
    guest side. Each call must enter the export. An inlined typed wrapper
    requires proof of both forwarding calls from that export. A
    guest implementation without its own frames counts as inlined only when
    the wrapper's executed path to it is proven; otherwise it is marked
    unproven instead of assumed.
    """
    functions = graph['functions']
    names = [function['name'] for function in functions]
    matches = re.findall(r'u32 bench_call\(u32 argument\) \{ return (w2c_guest_\w+)\(argument\); \}',
                         source)
    if len(matches) != 1:
        raise ValueError('Missing original external guest entry')
    guest_name = matches[0]
    exports = [export for module in graph['modules'] for export in module['exports']
               if export['name'] == 'bench_call']
    if len(exports) != 1:
        raise ValueError('Missing bench_call export')
    written = {write.get('body') for write in exports[0]['writes']}
    if len(written) != 1 or None in written:
        raise ValueError('External export does not resolve to one guest wrapper')
    export_id = written.pop()
    wrappers = call_targets(functions, export_id, 'bench_call', skip={export_id})
    if len(wrappers) != 1:
        raise ValueError('Export does not call one same-name implementation')
    wrapper_id = wrappers.pop()
    implementations = call_targets(functions, wrapper_id, guest_name)
    if len(implementations) != 1:
        raise ValueError('Same-name implementation does not call one original guest')
    implementation_id = implementations.pop()
    originals = [i for i, name in enumerate(names)
                 if name == guest_name and i != implementation_id]
    typed = not originals and typed_external_chain(graph, export_id, wrapper_id, implementation_id)
    if typed:
        original_id = implementation_id
    elif len(originals) == 1:
        original_id = originals[0]
        signatures = [function['signature'] for function in functions]
        if (signatures[original_id] != signatures[export_id]
                or signatures[implementation_id] != signatures[wrapper_id]):
            raise ValueError('Implementation signatures do not pair with their guest side')
    else:
        raise ValueError('Original guest body missing or ambiguous')
    wrapper_entries = entered.get(wrapper_id, 0)
    wrapper_inlined = typed and wrapper_entries == 0
    if entered.get(export_id) != calls or (not wrapper_inlined and wrapper_entries != calls):
        raise ValueError('Original external guest bodies were not compiled and entered')
    entries = entered.get(implementation_id, 0)
    if entries == 0:
        proof = wrapper_executes_callee(functions, wrapper_id, implementation_id)
        inlined, reason = ((True, proof) if proof
                           else (None, 'unproven: no provably unconditional path to the callee'))
    elif entries < calls:
        raise ValueError('Original external guest bodies were not compiled and entered')
    else:
        inlined, reason = False, 'entered as its own compiled frame'
    return dict(external_export_body=export_id, external_wrapper_body=wrapper_id,
                original_guest_body=implementation_id,
                original_guest_source_body=original_id,
                external_export_entries=entered[export_id],
                external_wrapper_entries=wrapper_entries,
                external_wrapper_inlined=wrapper_inlined,
                original_guest_entries=entries,
                guest_implementation_inlined=inlined,
                guest_implementation_proof=reason)


def profile(work, app, expected, env, contract=None):
    output = app.parent / 'entries.tsv'
    output.unlink(missing_ok=True)
    result = sample(zx_command(work, app, contract), expected,
                    dict(env, ZIRAN_EXECUTION_PROFILE=str(output)),
                    host_calls=contract['host_calls_per_sample'] if contract else None)
    if 'error' in result:
        return {'error': result['error'], 'profile_process': result}
    diagnostic = {key: result[key] for key in ['returncode', 'stderr', 'resources']}
    if not output.exists():
        return {'error': 'Missing execution counters', 'profile_process': diagnostic}
    with output.open() as stream:
        entries = list(csv.DictReader(stream, delimiter='\t'))
    counts = {key: sum(int(row[key]) for row in entries) for key in ['interpreted', 'compiled']}
    if counts['interpreted'] or not counts['compiled']:
        return {'error': 'Execution was not fully compiled', 'profile_process': diagnostic}
    counts['compiled_bodies'] = sum(row['function_id'] != 'loaded' and int(row['compiled']) > 0
                                    for row in entries)
    if not counts['compiled_bodies']:
        return {'error': 'No compiled guest body', 'profile_process': diagnostic}
    counts['profile_process'] = diagnostic
    if contract:
        try:
            graph = json.loads((app.parent / 'graph.json').read_text())['graph']
            source = (app.parent / 'bench.c').read_text()
            entered = {int(row['function_id']): int(row['compiled']) for row in entries
                       if row['function_id'] != 'loaded'}
            counts.update(external_bodies(graph, source, entered, contract['calls']))
            if counts['guest_implementation_inlined'] is None:
                raise ValueError(counts['guest_implementation_proof'])
            totals = re.findall(r'^external_identity_calls=(\d+)$', result['stderr'], re.M)
            expected_calls = contract['calls'] * contract['host_calls_per_sample']
            if len(totals) != 1 or int(totals[0]) != expected_calls:
                raise ValueError('External profile callback total differs')
            counts.update(external_identity_calls=expected_calls,
                          profile_host_calls=result['host_calls'],
                          external_driver_sha256=contract['driver_sha256'])
        except (KeyError, TypeError, ValueError) as error:
            return {'error': 'Invalid external execution profile: ' + str(error),
                    'profile_process': diagnostic}
    return counts


def check(work, case, index, env):
    folder = work / 'zx' / str(index)
    build = json.loads((folder / 'build.json').read_text())
    if 'error' not in build:
        # Check the actual launch image before assigning a version to this run.
        app = folder / 'app'
        launch = json.loads((app / 'launch.json').read_text())
        image = app / launch['image']
        sha256 = digest(image)
        if check_image(image) != build['image_bytes'] or sha256 != digest(folder / 'bench.zx'):
            raise ValueError('Unexpected packaged image for ' + case['id'])
        build.update(image_sha256=sha256, aot_sha256=digest(app / launch['aot']))
        try:
            contract = execution_contract(work, case, folder, build)
            build.update(profile(work, app, int(case['expected'][0]) & 0xffffffff, env, contract))
        except (KeyError, ValueError) as error:
            build['error'] = 'Invalid execution contract: ' + str(error)
    checkpoint(folder / 'validation.json', build)
    print('Validation', index, case['id'], build.get('error', 'compiled'), flush=True)
    return build


def measure(work, case, index, env, build):
    folder = work / 'zx' / str(index)
    app = folder / 'app'
    wasm = work / case['wasm']
    expected = int(case['expected'][0]) & 0xffffffff
    imported = int(case['id'] == 'calls/wasm-to-host')
    contract = execution_contract(work, case, folder, build) if 'error' not in build else None
    commands = {
        'clever': [work / 'clever-jit', wasm, case['export'], str(WARMUPS + SAMPLES),
                   str(imported), *map(str, case['args'])],
        'zx': zx_command(work, app, contract)}
    row = dict(id=case['id'], group=case['family'], name=case['id'].split('/', 1)[1],
               work=case.get('category', 'Core benchmark'), sha256=case['sha256'],
               export=case['export'], args=case['args'], expected=expected,
               build=build, zx=[], clever=[])
    for pair in range(PAIRS):
        for key in (['zx', 'clever'] if (pair + index) % 2 == 0 else ['clever', 'zx']):
            if key == 'zx' and 'error' in build:
                continue
            row[key].append(sample(commands[key], expected, env,
                host_calls=contract['host_calls_per_sample'] if key == 'zx' and contract else None))
    return row


def main(work, output, cpu):
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_')}
    cases = json.loads((work / 'cases.json').read_text())
    if len(cases) != 162 or len({row['id'] for row in cases}) != len(cases):
        raise ValueError('Incomplete corpus')
    for case in cases:
        if (digest(work / case['wasm']) != case['sha256'] or len(case['expected']) != 1
                or len(case['args']) > 1):
            raise ValueError(case['id'])
    report = dict(schema=1, platform={'id': 'linux', 'execution': 'native'},
                  cpu=next(line.split(':')[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                           if line.startswith('model name')), affinity=cpu, system=platform.platform(),
                  ziran=json.loads((work / 'revision.json').read_text()),
                  clever=CLEVER, corpus=CORPUS, host_sha256=digest(work / 'clever-jit'),
                  pairs=PAIRS, warmups=WARMUPS, samples=SAMPLES, timeout=TIMEOUT, workloads=[])
    for key in ['runner', 'compiler']:
        binary = 'ziran-run' if key == 'runner' else 'ziran-compile'
        if report['ziran'][key] != digest(work / binary):
            raise ValueError(binary + ' changed after build')
    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '1'))) as pool:
        profiles = list(pool.map(lambda i: check(work, cases[i], i, env), range(len(cases))))
    if not any('compiled' in profile for profile in profiles):
        raise ValueError('No validated ZX01 package')
    report['ziran']['format'] = 'ZX01'
    os.sched_setaffinity(0, {cpu})
    ratios = []
    for index, case in enumerate(cases):
        row = measure(work, case, index, env, profiles[index])
        report['workloads'].append(row)
        medians = {}
        for key in ['zx', 'clever']:
            times = [v for batch in row[key] for v in batch.get('ms', [])]
            if len(times) == PAIRS * SAMPLES:
                medians[key] = statistics.median(times)
        if len(medians) == 2:
            ratios.append(medians['zx'] / medians['clever'])
        print(index, case['id'], medians, row['build'].get('error', ''), flush=True)
        checkpoint(work / 'progress.json', report)
    report['measured'] = datetime.now(timezone.utc).isoformat(timespec='seconds')
    staging = output.with_suffix('.tmp')
    staging.write_text(json.dumps(report, indent=2) + '\n')
    staging.replace(output)
    if ratios:
        print('Comparable', len(ratios), 'ZX / cleverWASM geomean', statistics.geometric_mean(ratios))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cpu', type=int, default=max(os.sched_getaffinity(0)))
    args = parser.parse_args()
    main(args.work.resolve(), args.output, args.cpu)
