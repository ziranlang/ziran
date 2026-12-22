#!/usr/bin/env python3
"""Check ziran/bytes/buffer against the output of Node's Buffer: interpreted, on the web
and compiled ahead of time."""
from js_json_adapter import ROOT, run
from number_methods import compare

if __name__ == '__main__':
    compare('buffer')
    source, program = ROOT / 'tests/zx-image/buffer_methods.js', ROOT / 'build/buffer-methods'
    run('build/ziran-compile', 'build', str(source), '--target', 'native', '-o', str(program))
    if run(str(program)) != source.with_suffix('.txt').read_text():
        raise AssertionError('compiled ahead of time')
    print('PASS buffer methods, compiled ahead of time')
