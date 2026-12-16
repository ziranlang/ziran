#!/usr/bin/env python3
"""Exercise IANA TSV boundaries and retained CSV/quoted TSV consumers on ZX."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

import formats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--backends', action='store_true', help='Also run the same module contract image on native, portable JS and Chromium')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='ziran-tsv-consumers-') as tmp:
        scratch = Path(tmp)
        tools = {}
        for key, name in [('compiler', 'ziran-compile'), ('runner', 'ziran-run')]:
            tools[key] = scratch / name
            shutil.copy2(formats.ROOT / 'build' / name, tools[key])
        rows = [dict(id='unicode-crlf', operation='parse', input='Name\tText\r\ncafé\té😀\r\n', expected=[['Name', 'Text'], ['café', 'é😀']])]
        rows += [dict(id=i, operation='reject', input=text, expected='reject') for i, text in [
            ('missing-data', 'A\tB\n'), ('missing-final-eol', 'A\tB\nx\ty'),
            ('empty-name', '\tB\nx\ty\n'), ('bare-cr', 'A\tB\rx\ty\r'),
            ('empty-document', ''), ('one-column', 'Name\nPaul\n'),
            ('blank-line', 'A\tB\n\nx\ty\n')]]
        rows += [dict(id=i, operation='format-reject', input=value, expected='reject') for i, value in [
            ('output-tab', [['A', 'B'], ['a\tb', 'c']]),
            ('output-line-break', [['A', 'B'], ['a\nb', 'c']]),
            ('output-empty', [['A', 'B'], ['', 'c']]),
            ('output-ragged', [['A', 'B'], ['x']]), ('output-no-data', [['A', 'B']]),
            ('output-nonarray', None), ('output-row-nonarray', [['A', 'B'], None]),
            ('output-field-null', [['A', 'B'], [None, 'x']])]]
        env = dict(os.environ, ZIRAN_ROOT=str(formats.ROOT))
        all_results = {}
        suites = [('tsv', rows), ('tsv-dialect', json.loads((formats.HERE / 'tsv-dialect.json').read_text())), ('csv', formats.fixtures('csv'))]
        for name, cases in suites:
            results = formats.execute(name, cases, scratch, tools)
            all_results[name] = results
            failed = [r for r in results if r['status'] != 'pass']
            print(name, len(results), 'cases;', len(failed), 'failures')
            assert not failed, failed
        module_test = formats.ROOT / 'modules/csv/tests/tsv.ts'
        image = scratch / 'tsv-contract.zx'
        subprocess.run([str(tools['compiler']), 'source', str(module_test), '-o', str(image)], cwd=formats.ROOT, env=env, check=True, timeout=180)
        actual = subprocess.check_output([str(tools['runner']), str(image)], cwd=formats.ROOT, env=env, text=True, timeout=180)
        assert actual.strip() == 'PASS IANA TSV and quoted dialect core contracts', actual
        print(actual.strip())
        all_results['module_contract'] = dict(output=actual, source_sha256=hashlib.sha256(module_test.read_bytes()).hexdigest())
        if args.backends:
            backend = scratch / 'paths.json'
            helper = Path(__file__).with_name('markdown_paths.ts')
            subprocess.run(['node', '--experimental-transform-types', str(helper), str(image), str(backend), str(tools['compiler'])], cwd=formats.ROOT, env=env, check=True, timeout=1200)
            observations = json.loads(backend.read_text())
            for name in ('native', 'portable', 'browser'):
                assert observations[name] == actual, (name, observations[name], actual)
            all_results['module_backends'] = observations
            all_results['backend_helper_sha256'] = hashlib.sha256(helper.read_bytes()).hexdigest()
            print('Same contract image passed native, portable JS and Chromium')
        output = dict(results=all_results, artifacts={k: hashlib.sha256(p.read_bytes()).hexdigest() for k,p in tools.items()})
        Path('/tmp/ziran-tsv-consumers.json').write_text(json.dumps(output, indent=2)+'\n')


if __name__ == '__main__':
    main()
