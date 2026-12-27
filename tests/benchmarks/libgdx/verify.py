"""Check all recorded libGDX workloads against the current benchmark inputs."""
import argparse
import json
from pathlib import Path
import re
from statistics import median

import benchmark

ENGINES = ('libgdx-jvm', 'java-zx', 'typescript-zx')


def check_samples(report):
    if set(report['samples_ns']) != set(ENGINES) or set(report['median_ns']) != set(ENGINES):
        raise ValueError('expected exactly the JVM, Java ZX and TypeScript ZX results')
    for engine in ENGINES:
        durations = report['samples_ns'][engine]
        if len(durations) != 6 or any(type(ns) is not int or ns <= 0 for ns in durations):
            raise ValueError(f'{engine} requires six positive integer durations')
        if median(durations) != report['median_ns'][engine]:
            raise ValueError(f'{engine} median does not match samples')
    for engine in ENGINES[1:]:
        image = report['images'][engine]
        if not re.fullmatch('[0-9a-f]{64}', image['sha256']) or image['bytes'] <= 0 or image['build_ns'] <= 0:
            raise ValueError(f'{engine} lacks build evidence')


def check_replay(game):
    suite = benchmark.suite
    final = game['final']
    if (game['ticks'] != suite.REPLAY_TICKS or game['checkpoints'] != suite.REPLAY_CHECKPOINTS
            or game['mismatches'] != [] or set(final) != set(suite.REPLAY_FIELDS)
            or int(final['score']) < 1 or int(final['missed']) != 3):
        raise ValueError('incomplete or divergent Petal Catch replay')


def check_report(report, key, scope, count, inputs, java):
    check_samples(report)
    if report['scope'] != scope or report['cases'] != count:
        raise ValueError(f'expected {scope}, {count} cases')
    headless = key in ('layout', 'tables', 'scroll', 'viewports', 'textures', 'regions', 'polygon-sprites', 'nine-patch', 'bitmap-fonts', 'texture-atlas', 'drawables', 'mesh-data', 'shaders', 'gl-profile', 'executable-probes')
    native = key in ('frustum', 'matrix4', 'cameras', 'scroll', 'viewports', 'mesh-data', 'shaders', 'executable-probes')
    suite = benchmark.suite
    if key == 'replay':
        check_replay(report['replay'])
    if (report['version'] != suite.VERSION or report['jar_sha256'] != suite.SHA or
            report.get('headless_sha256') != (suite.HEADLESS_SHA if headless else None) or
            report['natives_sha256'] != (suite.NATIVES_SHA if native else None) or report['java'] != java):
        raise ValueError('reference library or Java version differs')
    saved = report['inputs']
    changed = [p for p in sorted(inputs.keys() | saved.keys()) if inputs.get(p) != saved.get(p)]
    if changed:
        raise ValueError(f'{len(changed)} changed inputs, first five {changed[:5]}')


def verify(directory):
    count = len(benchmark.all_probes())
    expected = {key: (scope, len(list(benchmark.group_probes(group))))
                for key, (scope, group) in benchmark.WORKLOADS.items()}
    expected['executable-probes'] = 'all executable probes', count
    expected['replay'] = benchmark.REPLAY_SCOPE, benchmark.suite.REPLAY_CHECKPOINTS
    inputs = benchmark.inputs()
    java = benchmark.suite.lines('java', '--version')[0]
    errors = []
    for key, (scope, cases) in expected.items():
        path = directory / (key + '.json')
        try:
            check_report(json.loads(path.read_text()), key, scope, cases, inputs, java)
        except (OSError, KeyError, TypeError, ValueError) as error:
            errors.append(f'{path.name}: {error}')
    if inputs != benchmark.inputs():
        errors.append('benchmark inputs changed during verification')
    if errors:
        raise ValueError('\n'.join(errors))
    return (f'{len(benchmark.WORKLOADS)} groups plus aggregate, {count} probes, '
            f'{benchmark.suite.REPLAY_CHECKPOINTS} replay checkpoints, six rounds per engine')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    try:
        print(verify(parser.parse_args().directory))
    except ValueError as error:
        raise SystemExit(str(error)) from None
