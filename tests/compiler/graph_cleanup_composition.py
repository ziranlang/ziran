"""Exact cleanup census on current production graphs.

Run graph_cleanup.py first to build the shared-pass test executable.
"""
import hashlib
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TYPES = dict(void=0, bool=1, i32=4, i64=5, f32=6, f64=7, dyn=8, text=9,
             bytes=10, fn=11, cell=12, array=15, object=16, null=17)
FIELDS = ('blocks', 'parameters', 'instructions', 'block_fields',
          'terminator_operands', 'instruction_bytes', 'padding')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('images', nargs='*', type=Path)
    paths = parser.parse_args().images
    if paths:
        measure(paths)
        return
    with tempfile.TemporaryDirectory(prefix='graph-composition-') as directory:
        for app in ('explorer', 'kanban', 'terminal', 'workbook'):
            entry = 'src/app.tsx' if app == 'workbook' else f'{app}.tsx'
            source = ROOT.parents[1] / 'kryon' / app / entry
            output = Path(directory) / f'{app}.zx'
            subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '-o', output],
                           cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), check=True)
            paths.append(output)
        measure(paths)


def measure(paths):
    totals = [dict.fromkeys(FIELDS, 0), dict.fromkeys(FIELDS, 0)]
    for path in paths:
        path = path.resolve()
        app = path.parent.name if path.stem == 'index-web' else path.stem
        result = subprocess.run([ROOT / 'build/ziran-compile', 'inspect', path, '--graph'],
                                capture_output=True, check=True)
        graph = json.loads(result.stdout)['graph']
        data = bytearray()
        for function in graph['functions']:
            words = [len(function['blocks'])]
            for block in function['blocks']:
                words += [len(block['parameters'])]
                words += [TYPES[p['type']] for p in block['parameters']]
                words += [len(block['instructions'])]
                for op in block['instructions']:
                    n = len(op['operands'])
                    words += [op['opcode'] | TYPES[op['type']] << 8 | min(n, 65535) << 16]
                    if n >= 65535:
                        words += [n]
                    words += op['operands']
            data += struct.pack('=I', len(words))
            data += struct.pack('=' + 'I' * len(words), *words)
        result = subprocess.run([ROOT / 'build/graph-cleanup', '--measure'],
                                input=data, capture_output=True, check=True)
        rows = [dict(zip(FIELDS, map(int, row.split())))
                for row in result.stdout.decode().splitlines()]
        for i in range(2):
            for key in FIELDS:
                totals[i][key] += rows[i][key]
        print(json.dumps(dict(app=app, sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                              before=rows[0], after=rows[1])))
    print(json.dumps(dict(total_before=totals[0], total_after=totals[1])))


if __name__ == '__main__':
    main()
