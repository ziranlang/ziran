#!/usr/bin/env python3
"""Check the typed Document selection API and its live UTF-16 range."""
from js_json_adapter import compare, run


if __name__ == '__main__':
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_selection.ts')
    compare('document selection', output, 'true\ntrue\n😀\ntrue\n3\n0\n')
    print('PASS document selection')
