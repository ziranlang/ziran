"""Compare the public ZX UTF-8 codec with Python's strict UTF-8 codec."""
import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'website/scripts'))
import site_reports as site

RFC = 'https://www.rfc-editor.org/rfc/rfc3629.html'
SOURCE = dict(name='UTF-8, a transformation format of ISO 10646', version='RFC 3629 (2003)',
              url='https://www.rfc-editor.org/rfc/rfc3629.txt', definitions=RFC + '#section-4',
              license='Internet Society (2003), RFC 3629 copyright statement',
              sha256='a2a3a39457d30420c812f87a38cc2b9194832f6982ef17e619de7d816879d6a6')

# Include both endpoints of every alternative in section 4, including the
# restricted second bytes of E0, ED, F0 and F4. Keep malformed cases separate.
RANGES = {
    'UTF8-1': (0, 0x7f), 'UTF8-2': (0x80, 0x7ff),
    'UTF8-3/E0': (0x800, 0xfff), 'UTF8-3/E1-EC': (0x1000, 0xcfff),
    'UTF8-3/ED': (0xd000, 0xd7ff), 'UTF8-3/EE-EF': (0xe000, 0xffff),
    'UTF8-4/F0': (0x10000, 0x3ffff), 'UTF8-4/F1-F3': (0x40000, 0xfffff),
    'UTF8-4/F4': (0x100000, 0x10ffff)
}


def fixtures():
    for key, (low, high) in RANGES.items():
        yield key, f'U+{low:04X} through U+{high:04X}', [chr(c).encode() for c in (low, high)]
    yield 'UTF8-octets', 'Empty and concatenated sequences', [b'', bytes(range(128)),
        ('a' * 63 + '🌊\r\nEspaña\t日本語\nنص\x00e\u0301').encode()]
    yield 'UTF8-char', 'Mixed character widths', ['A¢€𐍈'.encode(), '𐍈€¢A'.encode()]
    yield 'UTF8-tail', 'Every continuation byte', [bytes((0xc2, b)) for b in range(128, 192)]
    yield 'signature', 'Preserve U+FEFF in decoded text', ['\ufeffa'.encode(), 'a\ufeffb'.encode()]
    yield 'invalid/start', 'Invalid initial octets', [bytes([b]) for b in [*range(128, 194), *range(245, 256)]]
    yield 'invalid/overlong', 'Overlong encodings', [bytes.fromhex(s) for s in (
        'c080', 'c1bf', 'e08080', 'e09fbf', 'f0808080', 'f08fbfbf')]
    yield 'invalid/surrogate', 'Surrogates and CESU-8 pairs', [bytes.fromhex(s) for s in (
        'eda080', 'edbfbf', 'eda080edb080')]
    yield 'invalid/maximum', 'Beyond U+10FFFF and obsolete widths', [bytes.fromhex(s) for s in (
        'f4908080', 'f5808080', 'f888808080', 'fc8480808080')]
    sequences = [chr(c).encode() for c in (0x80, 0x800, 0x10000)]
    yield 'invalid/truncated', 'Truncated characters', [s[:i] for s in sequences for i in range(1, len(s))]
    yield 'invalid/tail', 'Invalid bytes in each continuation position', [
        s[:i] + bytes([b]) + s[i+1:] for s in sequences for i in range(1, len(s)) for b in (0x7f, 0xc0)]


def inventory():
    features = []
    for key, title, _ in fixtures():
        category = 'Malformed input' if key.startswith('invalid/') else 'UTF-8 decoding and encoding'
        features.append(dict(id=key, name=title, category=category,
                             url=RFC + ('#section-6' if key == 'signature' else '#section-4')))
    return {'$schema': '../inventory.schema.json', 'suite': 'txt', 'sources': [SOURCE],
            'features': features, 'excluded': []}


def observe(directory):
    tools = [ROOT / 'build' / exe for exe in ('ziran-compile', 'ziran-run')]
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run'], cwd=ROOT, check=True)
    def hashes():
        return {p.name: site.digest(p) for p in tools}
    before = hashes()
    source, image = directory / 'txt.ts', directory / 'txt.zx'
    cases = [(key, data) for key, _, inputs in fixtures() for data in inputs]
    source.write_text('''import { decodeUtf8, encodeUtf8, byteLength } from "ziran/text/utf8";
function check(bytes: number[]) {
  const text = decodeUtf8(bytes);
  print(JSON.stringify(text === undefined ? null : [text, encodeUtf8(text), byteLength(text)]));
}
''' + ''.join(f'check({list(data)});\n' for _, data in cases))
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    subprocess.run([tools[0], 'source', source, '-o', image], cwd=ROOT, env=env, check=True, timeout=120)
    output = subprocess.check_output([tools[1], image], cwd=ROOT, env=env, timeout=120)
    if hashes() != before:
        raise ValueError('ZX tools changed during UTF-8 measurement')
    results = []
    for (key, data), line in zip(cases, output.splitlines(), strict=True):
        try:
            expected = [data.decode('utf-8'), list(data), len(data)]
        except UnicodeDecodeError:
            expected = None
        actual = json.loads(line)
        status = 'pass' if actual == expected else 'fail'
        row = dict(id=key + '/' + (data.hex() or 'empty'), feature=key, status=status,
                   backends={'typescript/zx': status})
        if status == 'fail':
            row['detail'] = f'Expected {expected!r}, observed {actual!r}'
        results.append(row)
    return results, {**before, 'image': site.digest(image)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--suites', choices=['txt'], default='txt')
    parser.add_argument('--inventory-only', action='store_true')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(ROOT):
        parser.error('Write reports outside the checkout')
    if json.loads((HERE / 'inventory.json').read_text()) != inventory():
        raise ValueError('UTF-8 inventory differs from its grammar fixtures')
    measured = site.capture('txt')
    results, artifacts = [], {}
    if not args.inventory_only:
        with tempfile.TemporaryDirectory(prefix='ziran-txt-') as tmp:
            results, artifacts = observe(Path(tmp))
        if measured['inputs'] != site.capture('txt')['inputs']:
            raise ValueError('Inputs changed during UTF-8 measurement')
    passed = sum(r['status'] == 'pass' for r in results)
    suite = dict(name='txt', inventory_version=SOURCE['version'], sources=[SOURCE],
                 features=[], results=results, summary=dict(cases=len(results), passed=passed,
                 failed=len(results)-passed, case_pass_percent=round(100*passed/len(results), 2) if results else 0))
    site.validation.expand_inventory(suite)
    site.validation.validate_inventory(suite, inventory())
    measured.update(generated_at=datetime.now(timezone.utc).isoformat(), artifacts=artifacts,
                    execution='TypeScript on the C ZX interpreter against Python strict UTF-8.' if results else 'Inventory only.')
    args.output.write_text(json.dumps({'txt': dict(suite=suite, measurement=measured)}) + '\n')


if __name__ == '__main__':
    main()
