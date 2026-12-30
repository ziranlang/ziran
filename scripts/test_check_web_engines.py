"""Offline checks for legacy and per-variant web engine records."""
import gzip
import hashlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

if __package__:
    from . import check_web_engines as check
else:
    import check_web_engines as check


NAMES = ('console', 'console-patterns', 'console-async', 'console-async-patterns',
         'view', 'view-patterns', 'view-async', 'view-async-patterns')
REQUIRED = ['src/platform/web/native.c'] + [
    f'tools/web/{name}.ts' for name in ('engines', 'host-cache', 'natives', 'parts', 'zoneinfo')]
MODULE = 'modules/ui/café.c'
FILES = {'native-module.mjs': b'export {}', 'native-module.wasm': b'\0asm zx-addresses'}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def folder(parts):
    return digest(json.dumps(parts, ensure_ascii=False, separators=(',', ':')).encode())


def record(legacy=False):
    sources = {p: digest((p + '\n').encode()) for p in [MODULE, *REQUIRED]}
    engines = {n: {f: digest(data) for f, data in FILES.items()} for n in NAMES}
    result = dict(emcc='emcc 6', sources=sources, engines=engines)
    if legacy:
        return result
    variants = {}
    for name in NAMES:
        inputs = sorted(sources) if name.startswith('view') else REQUIRED.copy()
        variants[name] = dict(inputs=inputs, tool=digest(name.encode()))
    result.update(format=2, variants=variants)
    fingerprint(result)
    return result


def fingerprint(r):
    for name, variant in r['variants'].items():
        selected = {p: r['sources'][p] for p in variant['inputs']}
        variant['fingerprint'] = folder([2, r['emcc'], name, variant['tool'], selected,
                                         r['engines'][name]])


class WebEngines(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        for path in record()['sources']:
            file = self.root / path
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes((path + '\r\n').encode())
        self.urls = []

    def fetch(self, request, timeout):
        self.urls.append(request.full_url)
        suffix = Path(request.full_url[:-3]).suffix
        return io.BytesIO(gzip.compress(FILES['native-module' + suffix]))

    def run_check(self, r, *args):
        (self.root / 'tools/web/engines.json').write_text(json.dumps(r), encoding='utf-8')
        self.urls.clear()
        with patch.multiple(check, ROOT=self.root, urlopen=self.fetch), \
                patch.object(sys, 'argv', ['check_web_engines.py', *args]), \
                patch('sys.stdout', new_callable=io.StringIO) as output:
            check.main()
        return output.getvalue()

    def test_registry_urls(self):
        for legacy in (True, False):
            with self.subTest(legacy=legacy):
                r = record(legacy)
                self.run_check(r)
                expected = []
                for name in NAMES:
                    key = (folder([r['emcc'], r['sources']]) if legacy else
                           r['variants'][name]['fingerprint'])
                    base = f'{check.REGISTRY}/api/packages/ziran/generic/web-engine/{key}'
                    expected.extend(f'{base}/{name}.{ext}.gz' for ext in ('mjs', 'wasm'))
                self.assertCountEqual(self.urls, expected)

    def test_modules_before_checkout(self):
        (self.root / MODULE).unlink()
        (self.root / '.gitmodules').write_text(
            '[submodule "u"]\npath = modules/u\n[submodule "ui"]\npath = modules/ui\n')
        for legacy in (True, False):
            self.assertEqual(self.run_check(record(legacy), '--modules'), 'modules/ui\n')
            self.assertFalse(self.urls)

    def test_legacy_checks(self):
        r = record(legacy=True)
        r['engines']['view']['native-module.mjs'] = digest(b'wrong')
        with self.assertRaisesRegex(SystemExit, 'not the recorded file'):
            self.run_check(r)
        with patch.dict(FILES, {'native-module.wasm': b'\0asm'}):
            with self.assertRaisesRegex(SystemExit, 'cannot be cut'):
                self.run_check(record(legacy=True))
        (self.root / MODULE).write_bytes(b'changed')
        with self.assertRaisesRegex(SystemExit, 'has changed'):
            self.run_check(record(legacy=True))
        self.assertFalse(self.urls)

    def test_invalid_records(self):
        for case, change in {
            'format': lambda r: r.update(format=3),
            'source order': lambda r: r.update(sources=dict(reversed(r['sources'].items()))),
            'emcc': lambda r: r.update(emcc=2),
            'missing variant': lambda r: r['variants'].pop('console'),
            'extra engine': lambda r: r['engines'].update(extra=r['engines']['view']),
            'missing file': lambda r: r['engines']['view'].pop('native-module.mjs'),
            'extra file': lambda r: r['engines']['view'].update(extra=digest(b'')),
            'source digest': lambda r: r['sources'].update({MODULE: 'z' * 64}),
            'file digest': lambda r: r['engines']['view'].update({'native-module.wasm': 'a'}),
            'tool digest': lambda r: r['variants']['view'].update(tool='x' * 64),
            'order': lambda r: r['variants']['view']['inputs'].reverse(),
            'duplicate': lambda r: r['variants']['view']['inputs'].insert(0, MODULE),
            'unused source': lambda r: r['sources'].update({'unused.c': digest(b'')}),
        }.items():
            with self.subTest(case=case):
                r = record()
                change(r)
                fingerprint(r)  # Keep hashes consistent to isolate structural checks.
                self.assert_invalid(r)

    def test_required_inputs(self):
        for path in REQUIRED:
            with self.subTest(path=path):
                r = record()
                r['variants']['console']['inputs'].remove(path)
                fingerprint(r)
                self.assert_invalid(r)

    def test_unknown_input_and_stale_fingerprint(self):
        r = record()
        r['variants']['view']['fingerprint'] = 'z' * 64
        self.assert_invalid(r)
        r = record()
        del r['sources'][MODULE]
        self.assert_invalid(r)
        r = record()
        r['variants']['view']['tool'] = digest(b'changed')
        self.assert_invalid(r)

    def assert_invalid(self, r):
        with self.assertRaises(ValueError):
            check.validate(r)


if __name__ == '__main__':
    unittest.main()
