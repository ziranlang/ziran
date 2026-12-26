#!/usr/bin/env python3
"""Verify seven-pair Shovey reports and the exact retained scored artifacts."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import shutil
import subprocess
from statistics import median

import run


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_reports(report_bytes, phase_bytes):
    report = json.loads(report_bytes)
    phases = json.loads(phase_bytes)
    digest = hashlib.sha256(report_bytes).hexdigest()
    require(phases['report_sha256'] == digest, 'Phase parent SHA does not match scored bytes')
    require(report['schema'] == 1 and report['application']['id'] == 'shovey', 'Not a Shovey schema-1 report')
    require(report['validation']['passed'] is True, 'Scored workload did not validate')
    score = report['performance']
    require(score['pairs'] == 7 and score['configuration'] == 'zx01-aot',
            'Expected seven ZX01 AOT pairs')
    require(all(report['artifacts']['zx'][name]['format'] == 'ZX01' for name in ('image', 'bench_image')),
            'Image format differs from scored configuration')
    metrics = report['metrics']
    require(len(metrics) == len({m['id'] for m in metrics}) == 26, 'Expected 26 distinct metrics')
    runs = report['scenarios'][0]['runs']
    reference = runs['zx'][0]['game']
    require(reference['level'] == 1 and reference['moves'] == reference['solution_digits'] == 51
            and reference['won'] is True and reference['lost'] is False and reference['player_cell'] == 226
            and reference['checkpoint_sha256'] == '0aa0b3750611bb1bdf9d292cc880c5cf31121d1a761f8ba56a256f00c74dedc3',
            'Expected the Classic 1 reference win')
    move_frames = [move['frame'] for move in runs['zx'][0]['moves_ms']]
    campaign = report['campaign_replay']
    require(len(campaign['levels']) == 176, 'Expected all 176 campaign levels')
    require([level['level'] for level in campaign['levels']] == [*range(1, 176), 1003],
            'Invalid campaign level order')
    board_hash = campaign['runs']['zx'][0]['rows_sha256']
    run.check_campaign_reference(campaign['levels'], board_hash)
    for side in ('zx', 'love'):
        require(len(runs[side]) == len(campaign['runs'][side]) == 7, 'Incomplete run series: ' + side)
        for i, row in enumerate(runs[side], 1):
            require(row['run'] == i and not row['exit_code'] and not row['timed_out'], 'Failed scored run')
            require(row['validation']['passed'] and row['game'] == reference, 'Scored checkpoint or state mismatch')
            frames = row['frames']
            total = reference['frames']
            require(frames['total'] == len(frames['draws_ms']) == len(frames['updates_ms']) == total
                    and len(frames['intervals_ms']) == total - 1, 'Incomplete frame samples')
            require(len(row['moves_ms']) == 51 and [move['key'] for move in row['moves_ms']] == reference['keys']
                    and [move['frame'] for move in row['moves_ms']] == move_frames, 'Move sequence or frame differs')
            expected = ('zx', 'love') if i % 2 else ('love', 'zx')
            require(row['position'] == expected.index(side) + 1, 'Scored launch order did not alternate')
            if side == 'love':
                require(row['jit_enabled'] and row['lua_jit'], 'Stock LuaJIT was inactive')
        for i, row in enumerate(campaign['runs'][side], 1):
            expected = ('zx', 'love') if i % 2 else ('love', 'zx')
            require(row['index'] == i and row['position'] == expected.index(side) + 1,
                    'Campaign launch order did not alternate')
            require(row['rows_sha256'] == board_hash, 'Campaign final boards differ')
            require(row['elapsed_us'] > 0 and row['cpu_us'] > 0 and row['peak_rss_bytes'] > 0, 'Invalid campaign sample')
        for metric in metrics:
            values = metric[side]
            count = 1 if metric['id'] == 'payload_bytes' else 7
            require(len(values) == count and all(type(v) in (int, float) and math.isfinite(v) and v >= 0 for v in values), 'Invalid metric: ' + metric['id'])
    expected_score = run.performance(runs)
    for key in ('metric', 'target', 'pairs', 'median_us', 'speedup', 'verdict'):
        require(score[key] == expected_score[key], 'Incorrect score field: ' + key)
    process = next(row for row in metrics if row['id'] == 'process_ms')
    for side in ('zx', 'love'):
        require(process[side] == [round(row['seconds'] * 1000, 4) for row in runs[side]], 'Process chart samples differ from scored launches')
    execution = report['participants']['zx']['execution']
    require(execution['tier'] == 'compiled' and execution['interpreted'] == 0 and execution['compiled'] > 0, 'Scored code was not fully compiled')
    require(phases['rows_sha256'] == board_hash, 'Phase final boards differ')
    require(phases['harness_sha256'] == report['inputs']['harness']['shovey/phases.py'], 'Phase harness differs')
    require(phases['unit'] == 'ms' and phases['columns'] == ['setup', 'actions', 'encode', 'print', 'other', 'total'], 'Unexpected phase columns')
    for side in ('zx', 'love'):
        samples = phases['samples'][side]
        require(len(samples) == 7, 'Incomplete phase series')
        for row in samples:
            require(len(row) == 6 and all(type(v) in (int, float) and math.isfinite(v) and v >= 0 for v in row), 'Invalid phase values')
            require(abs(sum(row[:5]) - row[5]) < 1e-5, 'Phase total is inconsistent')
    writes, without_writes = {}, {}
    for side, series in runs.items():
        writes[side] = median(sum(move['write'] for move in row['moves_ms']) for row in series)
        without_writes[side] = median(row['seconds'] * 1000 - sum(move['write'] for move in row['moves_ms']) for row in series)
    return {
        'report_sha256': digest,
        'phases_sha256': hashlib.sha256(phase_bytes).hexdigest(),
        'performance': score,
        'move_writes_ms': writes,
        'process_minus_move_writes_ms': without_writes,
        'first_draw_ms': {
            side: median(row['startup']['process_to_first_draw_completed_ms'] for row in series)
            for side, series in runs.items()
        },
        'winning_handler_ms': {
            side: median(row['moves_ms'][-1]['total'] for row in series)
            for side, series in runs.items()
        },
        'campaign_ms': {
            side: median(row['elapsed_us'] / 1000 for row in series)
            for side, series in campaign['runs'].items()
        },
        'phase_medians_ms': {
            side: [median(v) for v in zip(*rows)]
            for side, rows in phases['samples'].items()
        },
    }


def body_group(module):
    # SDK sources such as modules/lua/lua.c are linked from outside the game
    # tree and can have a relative path instead of a package URI.
    if module.startswith(('package://', '../', '/')):
        return 'dependencies'
    return 'harness' if module.startswith('bench/') else 'game'


def execution_bodies(report, scratch):
    compiler = scratch / 'ziran-compile'
    require(run.sha256(compiler) == report['inputs']['compiler_sha256'], 'Retained compiler changed')
    image = scratch / 'shovey/build/shovey.zx'
    require(run.sha256(image) == report['artifacts']['zx']['bench_image']['sha256'], 'Scored image changed')
    info = json.loads(subprocess.check_output([compiler, 'inspect', image, '--details'], env=run.build_environment(compiler)))
    groups = {name: {'linked': 0, 'entered': 0, 'compiled_entries': 0, 'interpreted_entries': 0} for name in ('game', 'dependencies', 'harness')}
    entries = report['participants']['zx']['execution']['functions']
    for index, function in enumerate(info['functionTable']):
        module = info['modules'][function['module']]['id']
        row = groups[body_group(module)]
        interpreted, compiled = entries.get(str(index), [0, 0])
        row['linked'] += 1
        row['entered'] += int(interpreted + compiled > 0)
        row['interpreted_entries'] += interpreted
        row['compiled_entries'] += compiled
    return {'scope': 'Root-runtime closure entries; native host/provider calls and unentered bodies are outside execution proof', 'groups': groups, 'loaded_entries': entries.get('loaded', [0, 0])}


def verify_artifacts(report, scratch):
    expected = {}
    zx = report['artifacts']['zx']
    love = report['artifacts']['love']
    expected[scratch / 'ziran-compile'] = report['inputs']['compiler_sha256']
    expected[Path(shutil.which('love'))] = report['participants']['love']['executable_sha256']
    for name, digest in report['inputs'].get('luajit', {}).get('headers', {}).items():
        expected[Path(name)] = digest
    expected[scratch / 'shovey/build/shovey.zx'] = zx['bench_image']['sha256']
    expected[scratch / 'shovey/build/shovey-runtime/program.so'] = zx['aot']['bench_sha256']
    expected[scratch / 'player/shovey.zx'] = zx['image']['sha256']
    expected[scratch / 'player/shovey'] = zx['launcher']['sha256']
    expected[scratch / 'player/shovey-assets.zip'] = zx['assets_zip']['sha256']
    expected[scratch / 'player/shovey-runtime/program.so'] = zx['aot']['player_sha256']
    for name, record in zx['runtime_files'].items():
        if name != 'program.so':
            expected[scratch / 'player/shovey-runtime' / name] = record['sha256']
            expected[scratch / 'shovey/build/shovey-runtime' / name] = record['sha256']
    if 'zx-data.so' in zx['runtime_files']:
        expected[scratch / 'zx-data.so'] = zx['runtime_files']['zx-data.so']['sha256']
    expected[scratch / 'shovey.love'] = love['love_zip']['sha256']
    for name in ('providers.json', 'providers.zx', 'shovey.so'):
        expected[scratch / name] = love[name]['sha256']
    for name, digest in report['inputs']['game'].items():
        expected[scratch / 'shovey' / name] = digest
    for path, digest in expected.items():
        require(path.is_file() and run.sha256(path) == digest, 'Retained artifact changed: ' + str(path))
    return len(expected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path)
    parser.add_argument('phases', type=Path)
    parser.add_argument('--scratch', type=Path, required=True)
    parser.add_argument('--output', type=Path)
    options = parser.parse_args()
    raw = options.report.read_bytes()
    try:
        result = verify_reports(raw, options.phases.read_bytes())
        result['verified_artifacts'] = verify_artifacts(json.loads(raw), options.scratch.resolve())
        result['bodies'] = execution_bodies(json.loads(raw), options.scratch.resolve())
    except (ValueError, KeyError, IndexError, TypeError, OSError) as error:
        raise SystemExit('Shovey verification failed: ' + str(error)) from error
    result['passed'] = True
    text = json.dumps(result, indent=2, allow_nan=False) + '\n'
    if options.output:
        require(options.output.resolve() not in (options.report.resolve(), options.phases.resolve()), 'Keep verification separate from measured inputs')
        options.output.write_text(text)
    print(text, end='')


if __name__ == '__main__':
    main()
