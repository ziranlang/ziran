"""Attribute distinct libc frame PCs using exact build-ID data and summarize paths."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import runpy
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent
helpers = runpy.run_path(str(HERE / 'resolve-library-pcs.py'))
digest, build_id = helpers['digest'], helpers['build_id']
sampler = runpy.run_path(str(HERE / 'gdb-callgraph.py'))
LIB = Path('/lib/x86_64-linux-gnu/libc.so.6')
REFERENCE = HERE / 'library-debug-attribution.json'


def resolve(offsets, reference):
    identity = build_id(LIB)
    if not (reference['valid'] and identity == reference['build_id']
            and digest(LIB) == reference['library_sha256']):
        raise ValueError('mismatched libc')
    if not offsets:
        return {}
    with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
        image = Path(tmp) / 'libc.debug'
        url = 'https://debuginfod.debian.net/buildid/' + identity + '/debuginfo'
        sp.run(['curl', '-q', '--fail', '--location', '--silent', '--show-error',
                '--max-time', '45', '--output', image, url], check=True, timeout=50)
        if build_id(image) != identity or digest(image) != reference['debug_sha256']:
            raise ValueError('mismatched debug object')
        lines = sp.check_output(['addr2line', '-f', '-C', '-e', image], text=True,
                                input=''.join(hex(pc) + '\n' for pc in offsets),
                                timeout=30).splitlines()
        if len(lines) != 2 * len(offsets):
            raise ValueError('incomplete symbol resolution')
        return dict(zip(offsets, lines[::2]))


def summarize(graph, names):
    leaves, inclusive, edges, callers = (Counter() for _ in range(4))
    for path in graph['paths']:
        n = path['count']
        frames = [(obj, names[pc] if obj == LIB.name else hint)
                  for obj, hint, pc in path['leaf_first']]
        leaves[frames[0]] += n
        for frame in set(frames):
            inclusive[frame] += n
        for child, parent in zip(frames, frames[1:]):
            edges[parent + child] += n
        if frames[0][0] == LIB.name:
            nearest = next((symbol for obj, symbol in frames if obj == 'ziran-compile'), '??')
            callers[nearest, frames[0][1]] += n
    if (sum(leaves.values()) != graph['samples'] or
            sum(edges.values()) != graph['conservation']['edges'] or
            sum(callers.values()) != sum(v for (obj, _), v in leaves.items() if obj == LIB.name)):
        raise ValueError('inconsistent resolved totals')

    def rows(counter):
        return [[*key, value] for key, value in sorted(counter.items(), key=lambda item: (-item[1], item[0]))]

    return dict(samples=graph['samples'], unwind=graph['unwind'], leaves=rows(leaves),
                inclusive=rows(inclusive), caller_to_callee=rows(edges),
                nearest_compiler_to_libc_leaf=rows(callers))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('inputs', nargs='+', type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('choose a new output')
    reference = json.loads(REFERENCE.read_text())
    graphs, offsets, files = {}, set(), {}
    for path in args.inputs:
        data = json.loads(path.read_text())
        case = data['case']
        if (not data['valid'] or case in graphs or data['compiler_sha256'] != sampler['SHA'] or
                data['control']['image_sha256'] != data['sampled']['image_sha256']):
            raise ValueError('invalid or duplicate capture')
        files[path.name] = digest(path)
        graph = data['sampled']['graph']
        if sampler['validate'](graph, sampler['BIN']) != graph['conservation']:
            raise ValueError('graph totals changed')
        if LIB.name in graph['objects'] and graph['objects'][LIB.name] != reference['library_sha256']:
            raise ValueError('libc identity changed')
        offsets.update(pc for row in graph['paths'] for obj, _, pc in row['leaf_first'] if obj == LIB.name)
        graphs[case] = graph
    names = resolve(sorted(offsets), reference)
    cases = {k: summarize(graph, names) for k, graph in graphs.items()}
    result = dict(valid=True, unscored=True, inputs=files, driver_sha256=digest(Path(__file__)),
                  reference_sha256=digest(REFERENCE), build_id=reference['build_id'],
                  debug_sha256=reference['debug_sha256'], libc={hex(k): v for k, v in names.items()},
                  cases=cases)
    with args.output.open('x') as stream:
        json.dump(result, stream, separators=(',', ':'))
        stream.write('\n')
    print('libc offsets', len(names), 'unresolved', sum(name == '??' for name in names.values()))
    for case, report in cases.items():
        print(case, report['samples'], report['unwind'])
        for key in ('leaves', 'inclusive', 'nearest_compiler_to_libc_leaf'):
            print(key, report[key][:8])


if __name__ == '__main__':
    main()
