#!/usr/bin/env python3
"""Validate and import public matched CPU replay reports without running code."""

import argparse
from datetime import date
import hashlib
import json
import math
from pathlib import Path
import re
import statistics
import sys

METRICS = ['decode', 'setup', 'actions', 'save', 'total']
PARTICIPANTS = {'candidate', 'baseline', 'love'}
FIELDS = {
    'root': 'schema_version id status measured_date scope replay build environment measurement provenance rounds summary',
    'replay': 'boards actions state_sha256 state_serialization state_verification board_output_retained',
    'build': 'candidate_revision compiler_source_revision native_functions image_sha256 executables_retained baseline_executable_sha256 candidate_executable_sha256 function_partition baseline_revision_context revision_attribution',
    'environment': 'platform architecture cpu_affinity cpu_model stock_love_package stock_luajit_package stock_luajit_version jit_active_verified input_files jit_evidence',
    'measurement': 'unit metric columns total phase_definitions definition_source excluded rounds aggregation clock order_note',
    'provenance': 'evidence harness_sha256 samples_sha256 input_sha256 stock_executable_sha256 verification limitations',
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'), allow_nan=False).encode()


def sample_digest(rounds):
    return hashlib.sha256(canonical(rounds)).hexdigest()


def fields(value, expected, optional=()):
    required = set(expected.split())
    require(isinstance(value, dict) and required <= set(value)
            and set(value) <= required | set(optional), 'unexpected or missing fields')


def positive_int(value):
    return type(value) is int and value > 0


def sha256(value):
    return isinstance(value, str) and re.fullmatch('[0-9a-f]{64}', value) is not None


def public_text(value):
    if isinstance(value, str):
        require(len(value) <= 2000 and not any(c in value for c in ('/home/', '/mnt/', '/tmp/', '.codex', 'rollout-', 'task_id', 'session_id')), 'non-public metadata')
    elif isinstance(value, dict):
        for item in value.values():
            public_text(item)
    elif isinstance(value, list):
        for item in value:
            public_text(item)


def summarize(rounds):
    medians = {}
    for participant in sorted(PARTICIPANTS):
        samples = [s['cpu_ms'] for r in rounds for s in r['samples']
                   if s['participant'] == participant]
        medians[participant] = dict(zip(METRICS, map(statistics.median, zip(*samples))))
    return {
        'median_cpu_ms': medians,
        'candidate_over_love': {k: medians['candidate'][k] / medians['love'][k] for k in METRICS},
        'candidate_reduction_percent': {
            k: 100 * (1 - medians['candidate'][k] / medians['baseline'][k]) for k in METRICS
        },
    }


def validate(report):
    fields(report, FIELDS['root'])
    public_text(report)
    require(type(report['schema_version']) is int and report['schema_version'] == 1, 'unsupported schema')
    require(report['status'] == 'report-only', 'receipt evidence must remain report-only')
    require(report['id'] == 'shovey-replay-linux', 'invalid report id')
    require(date.fromisoformat(report['measured_date']).isoformat() == report['measured_date'],
            'invalid date')
    require(isinstance(report['scope'], str) and report['scope'], 'missing scope')
    for key in ('replay', 'build', 'environment', 'measurement', 'provenance'):
        optional = ('baseline_image_sha256', 'baseline_compiler_sha256',
                    'candidate_compiler_sha256') if key == 'build' else ()
        fields(report[key], FIELDS[key], optional)
    replay = report['replay']
    require(positive_int(replay['boards']) and replay['boards'] == 176 and
            positive_int(replay['actions']) and replay['actions'] == 25792, 'invalid workload')
    require(sha256(replay['state_sha256']), 'invalid state digest')
    require(replay['state_serialization'] == str(replay['boards']) + ' board lines joined by LF with a trailing LF', 'ambiguous state serialization')
    require(replay['board_output_retained'] is False, 'receipt-only board retention mismatch')
    build = report['build']
    require(positive_int(build['native_functions']), 'invalid function count')
    require(re.fullmatch('[0-9a-f]{7,40}', build['candidate_revision']) is not None, 'invalid revision')
    require(re.fullmatch('[0-9a-f]{40}', build['compiler_source_revision']) is not None, 'invalid compiler source revision')
    require(all(sha256(build[k]) for k in ('image_sha256', 'baseline_executable_sha256', 'candidate_executable_sha256')), 'invalid build digest')
    for key in ('baseline_image_sha256', 'baseline_compiler_sha256',
                'candidate_compiler_sha256'):
        if key in build:
            require(sha256(build[key]), 'invalid build digest: ' + key)
    require(build['executables_retained'] is False, 'receipt-only executable retention mismatch')
    fields(build['function_partition'], 'c_module game_lua harness_lua')
    partition = build['function_partition'].values()
    require(all(positive_int(v) for v in partition) and sum(partition) == build['native_functions'], 'function partition mismatch')
    env = report['environment']
    require(env['platform'] == 'linux' and isinstance(env['architecture'], str), 'invalid platform')
    require(isinstance(env['cpu_affinity'], list) and env['cpu_affinity'] and all(type(v) is int and v >= 0 for v in env['cpu_affinity']) and len(set(env['cpu_affinity'])) == len(env['cpu_affinity']), 'invalid CPU affinity')
    require(env['cpu_model'] is None or isinstance(env['cpu_model'], str), 'invalid CPU model')
    require(env['jit_active_verified'] is True, 'unverified stock JIT')
    require(re.fullmatch(r'11\.5(?:-[0-9]+)?', env['stock_love_package']) is not None,
            'unexpected stock LÖVE version')
    measurement = report['measurement']
    require(measurement['unit'] == 'ms' and measurement['metric'] == 'replay_cpu_time', 'invalid metric or unit')
    require(measurement['columns'] == METRICS, 'invalid measurement columns')
    fields(measurement['phase_definitions'], 'decode setup actions save')
    rounds = report['rounds']
    require(isinstance(rounds, list) and len(rounds) >= 3 and len(rounds) % 3 == 0, 'expected complete three-round groups')
    require(type(measurement['rounds']) is int and measurement['rounds'] == len(rounds), 'round count mismatch')
    for number, round_ in enumerate(rounds, 1):
        fields(round_, 'round order samples')
        require(type(round_['round']) is int and round_['round'] == number, 'invalid round number')
        order = round_['order']
        require(isinstance(order, list) and len(order) == 3 and set(order) == PARTICIPANTS, 'invalid participant rotation')
        require(isinstance(round_['samples'], list) and len(round_['samples']) == 3, 'incomplete round')
        for sample, participant in zip(round_['samples'], order):
            fields(sample, 'participant cpu_ms state_digest_prefix state_sha256')
            require(sample['participant'] == participant, 'sample order mismatch')
            require(sample['state_digest_prefix'] == replay['state_sha256'][:10], 'state mismatch')
            require(sample['state_sha256'] == replay['state_sha256'], 'full state mismatch')
            values = sample['cpu_ms']
            require(isinstance(values, list) and len(values) == 5, 'invalid measurement columns')
            require(all(type(v) in (int, float) and math.isfinite(v) and v > 0 for v in values), 'invalid CPU measurement')
            require(abs(sum(values[:4]) - values[4]) <= 0.0021, 'CPU total mismatch')
    # Six rounds cover all permutations. A three-round block is a Latin
    # square. The first half of a complete permutation run need not be one.
    for start in range(0, len(rounds), 6):
        orders = [tuple(r['order']) for r in rounds[start:start + 6]]
        require(len(set(orders)) == len(orders), 'duplicate participant order')
        for position in zip(*orders):
            require(all(position.count(p) == len(orders) // 3 for p in PARTICIPANTS),
                    'participant positions are not balanced')
    provenance = report['provenance']
    require(sha256(provenance['harness_sha256']) and sha256(provenance['samples_sha256']), 'invalid provenance digest')
    require(sha256(provenance['stock_executable_sha256']), 'invalid stock executable digest')
    inputs = provenance['input_sha256']
    require(isinstance(inputs, dict) and inputs, 'missing input digests')
    require(all(isinstance(k, str) and re.fullmatch('[a-z][a-z0-9_]*', k)
                and sha256(v) for k, v in inputs.items()), 'invalid input digest')
    require(inputs.get('actions_lua') == provenance['harness_sha256'],
            'harness input digest mismatch')
    require(provenance['samples_sha256'] == sample_digest(rounds), 'sample checksum mismatch')
    require(isinstance(provenance['limitations'], list) and provenance['limitations'] and all(isinstance(v, str) and v for v in provenance['limitations']), 'missing evidence limitations')
    require(canonical(report['summary']) == canonical(summarize(rounds)), 'summary mismatch')
    for section in ('replay', 'build', 'environment', 'measurement', 'provenance'):
        for key, value in report[section].items():
            if key in {'state_verification', 'revision_attribution', 'baseline_revision_context', 'stock_love_package', 'stock_luajit_package', 'stock_luajit_version', 'input_files', 'jit_evidence', 'total', 'definition_source', 'excluded', 'aggregation', 'clock', 'order_note', 'evidence', 'verification'}:
                require(isinstance(value, str) and value, 'missing descriptive metadata')
    require(all(isinstance(v, str) and v for v in measurement['phase_definitions'].values()), 'invalid phase definitions')
    return report


def load_json(path):
    def pairs(items):
        result = {}
        for key, value in items:
            require(key not in result, 'duplicate JSON key')
            result[key] = value
        return result
    return json.loads(Path(path).read_text(), object_pairs_hook=pairs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    check = commands.add_parser('validate')
    check.add_argument('report', type=Path)
    import_ = commands.add_parser('import', help='Validate and normalize a public report to a new file')
    import_.add_argument('report', type=Path)
    import_.add_argument('output', type=Path, help='New file only; existing files are never overwritten')
    args = parser.parse_args()
    try:
        report = validate(load_json(args.report))
        if args.command == 'import':
            with args.output.open('x') as output:
                output.write(json.dumps(report, indent=2, allow_nan=False) + chr(10))
    except (ValueError, OSError, KeyError, IndexError, TypeError) as error:
        print('FAIL replay evidence: ' + type(error).__name__, file=sys.stderr)
        return 1
    print('PASS matched CPU replay: ' + str(len(report['rounds'])) + ' rounds; report-only')
    return 0


if __name__ == '__main__':
    sys.exit(main())
