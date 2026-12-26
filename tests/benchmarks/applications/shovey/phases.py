#!/usr/bin/env python3
"""Time phases of a validated Shovey campaign separately from its scored runs."""

import argparse
from datetime import datetime, timezone
import hashlib
import json
import math
from pathlib import Path
import shutil
from statistics import median
import tempfile

import run


PHASES = ('setup', 'actions', 'encode', 'print', 'other', 'total')
REPLAY = 'game/puzzle/level_replay.lua'


def instrument(source):
    """Add the same five clock reads per level to both players' Lua code."""
    head, separator, loop = source.partition('function replay.verifyCampaign(campaign)\n')
    if not separator:
        raise SystemExit('Missing Shovey campaign entry')
    for anchor, replacement in [
        ('    local number =', '    local start = now()\n    local number ='),
        ('    for at = 1, #solution do', '    local ready = now()\n    for at = 1, #solution do'),
        ('    print(string.format("level %d', '''    local finished = now()
    local encoded = engine.ShoveySave(campaign, game)
    local saved = now()
    print(string.format("level %d'''),
        ('moves or -1, engine.ShoveySave(campaign, game)))', '''moves or -1, encoded))
    local printed = now()
    setup, actions = setup + (ready - start), actions + (finished - ready)
    encode, output = encode + (saved - finished), output + (printed - saved)'''),
        ('  print(string.format("replayed %d', '''  print(string.format("replayed phases %.6f %.6f %.6f %.6f",
    setup * 1000, actions * 1000, encode * 1000, output * 1000))
  print(string.format("replayed %d'''),
    ]:
        if loop.count(anchor) != 1:
            raise SystemExit(f'Unexpected campaign source near {anchor!r}')
        loop = loop.replace(anchor, replacement)
    return head + separator + '''  local now = love.timer.getTime
  local setup, actions, encode, output = 0, 0, 0, 0
''' + loop


def verify_file(path, digest):
    if run.sha256(path) != digest:
        raise SystemExit(f'Input changed since the measured run: {path}')


def stage_game(scratch, work, expected):
    # The scored copy already contains resolved links. Preserve their exact
    # bytes and check the entire game before adding the phase instrumentation.
    tree = work / 'shovey'
    shutil.copytree(scratch / 'shovey', tree, ignore=shutil.ignore_patterns('build'))
    if run.game_inputs(tree) != expected:
        raise SystemExit('Game files changed since the measured run')
    return tree


def prepare(scratch, work, report):
    """Keep both original packages intact. Reuse their compiler and provider binaries."""
    compiler = scratch / 'ziran-compile'
    inputs = report['inputs']
    verify_file(compiler, inputs['compiler_sha256'])
    for name in ('run.py', 'stock-require.lua'):
        verify_file(run.HERE / name, inputs['harness']['shovey/' + name])
    verify_file(shutil.which('love'), report['participants']['love']['executable_sha256'])
    love = report['artifacts']['love']
    verify_file(scratch / 'shovey.love', love['love_zip']['sha256'])
    for name in ('providers.json', 'providers.zx', 'shovey.so'):
        verify_file(scratch / name, love[name]['sha256'])
        shutil.copy2(scratch / name, work / name)
    player = scratch / 'player'
    zx = report['artifacts']['zx']
    verify_file(player / 'shovey-assets.zip', zx['assets_zip']['sha256'])
    verify_file(player / 'shovey', zx['launcher']['sha256'])
    runtime = player / 'shovey-runtime'
    verify_file(scratch / 'shovey/build/shovey.zx', zx['bench_image']['sha256'])
    verify_file(scratch / 'shovey/build/shovey-runtime/program.so', zx['aot']['bench_sha256'])
    files = {p.relative_to(runtime).as_posix(): run.sha256(p)
             for p in runtime.rglob('*') if p.is_file()}
    expected = {name: info['sha256'] for name, info in zx['runtime_files'].items()}
    expected['program.so'] = zx['aot']['player_sha256']
    if files != expected:
        raise SystemExit('Runtime files changed since the measured run')
    tree = stage_game(scratch, work, inputs['game'])
    replay = tree / REPLAY
    replay.write_text(instrument(replay.read_text()))
    build = tree / 'build'
    build.mkdir()
    log = work / 'compile.log'
    # The retained project already installed the exact locked module inputs.
    # A fresh directory gets a different cache key even with the same lock.
    env = run.build_environment(compiler)
    cache = Path(env.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/projects'
    stamp = (tree / 'modules/.ziran-installed').read_text().strip()

    def project(path):
        return cache / hashlib.sha256(str(path.resolve()).encode()).hexdigest()

    original = project(scratch / 'shovey') / 'packages' / stamp
    phase_cache = project(tree)
    phase_cache.mkdir()
    try:
        shutil.copytree(original, phase_cache / 'packages' / stamp)
        run.build_instrumented_image(tree, log, 'ZX01', compiler)
        run.assemble_runtime(tree, player, True, log, compiler)
    finally:
        shutil.rmtree(phase_cache)
    run.provider_config(tree)
    verify_file(work / 'providers.json', love['providers.json']['sha256'])
    package = run.build_love_package(tree)
    return {'source_sha256': run.sha256(replay), 'love_sha256': package['sha256'],
            'image_sha256': run.sha256(build / 'shovey.zx'),
            'aot_sha256': run.sha256(build / 'shovey-runtime/program.so')}


def measure(work, expected):
    commands = {'zx': ['/bin/sh', str(work / 'shovey/build/shovey')],
                'love': ['stdbuf', '-oL', '-eL', 'love', str(work / 'shovey.love')]}
    samples = {'zx': [], 'love': []}
    for index in range(1, 8):
        for key in (('zx', 'love') if index % 2 else ('love', 'zx')):
            result = run.run_one(commands[key], work / f'{key}-{index}', 460 + index,
                                 run.ZX_TIMEOUT if key == 'zx' else run.LOVE_TIMEOUT,
                                 campaign=True)
            lines = result['stdout_tail']
            rows = [s for s in lines if s.startswith('level ')]
            digest = hashlib.sha256('\n'.join(rows).encode()).hexdigest()
            summary = [s for s in lines if s.startswith('replayed ')]
            if (result['exit_code'] or result['timed_out'] or len(rows) != 176 or
                    digest != expected or len(summary) != 2 or
                    not summary[0].startswith('replayed phases ') or
                    summary[1] != 'replayed 176 levels: 176 won, 0 failed'):
                raise SystemExit(f'{key} replay {index} failed: {summary} {result["stderr_tail"][-500:]}')
            parts = [float(v) for v in summary[0].split()[2:]]
            total = result['seconds'] * 1000
            values = [*parts, total - sum(parts), total]
            if len(values) != len(PHASES) or not all(math.isfinite(v) and v >= 0 for v in values):
                raise SystemExit(f'Invalid phase timings in {key} replay {index}')
            samples[key].append(values)
            print(index, key, [round(t, 3) for t in values], flush=True)
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path)
    parser.add_argument('scratch', type=Path, help='retained --keep directory')
    parser.add_argument('--output', type=Path, required=True)
    options = parser.parse_args()
    if options.output.resolve() in (options.report.resolve(), run.DEFAULT_JSON.resolve()):
        parser.error('Choose a separate file for the diagnostic')
    raw = options.report.read_bytes()
    report = json.loads(raw)
    campaign = report['campaign_replay']
    if not campaign['runs']['zx']:
        parser.error('The report has no ZX01 campaign samples')
    expected = campaign['runs']['zx'][0]['rows_sha256']

    def valid_series(key):
        series = campaign['runs'][key]
        return len(series) == 7 and all(row['rows_sha256'] == expected for row in series)

    if (report['validation']['passed'] is not True or report['performance']['configuration'] != 'zx01-aot'
            or len(campaign['levels']) != 176 or not all(map(valid_series, ('zx', 'love')))):
        parser.error('Expected a validated seven-pair ZX01 AOT campaign')
    scratch = options.scratch.resolve()
    if options.output.resolve().is_relative_to(scratch):
        parser.error('Keep the diagnostic outside the measured build directory')
    with tempfile.TemporaryDirectory(dir=scratch, prefix='phases-') as tmp:
        work = Path(tmp)
        artifacts = prepare(scratch, work, report)
        samples = measure(work, expected)
    data = {'measured': datetime.now(timezone.utc).isoformat(timespec='seconds'),
            'report_sha256': hashlib.sha256(raw).hexdigest(), 'harness_sha256': run.sha256(__file__),
            'rows_sha256': expected, 'artifacts': artifacts, 'unit': 'ms',
            'columns': PHASES, 'samples': samples}
    options.output.write_text(json.dumps(data, indent=2, allow_nan=False) + '\n')
    print('Medians in milliseconds', *PHASES)
    for key, rows in samples.items():
        print(key, [round(median(v), 3) for v in zip(*rows)])


if __name__ == '__main__':
    main()
