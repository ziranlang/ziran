"""Select pinned Test262 sources for cross-engine JavaScript checks."""

import argparse
from collections import Counter
import hashlib
import json
import re
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'conformance'))
from corpus import javascript
from test262 import SKIPPED, helpers, metadata, read


def classify(name, source):
    if name.endswith('_FIXTURE.js'):
        return 'Helper modules'
    if '/*---' not in source or re.search(r'[\ud800-\udfff]', source):
        return 'Missing metadata or non-UTF-8 source'
    data = metadata(source)
    flags = data['flags']
    if flags & SKIPPED or data['features'] & SKIPPED:
        return 'Requires a specialized host'
    module = 'module' in flags
    strict = not flags.intersection({'noStrict', 'raw'})
    if data['negative'] == {'phase': 'parse', 'type': 'SyntaxError'}:
        return dict(parse='module' if module else 'strict' if strict else 'script')
    if 'raw' in flags or source.startswith('#!'):
        return 'Raw Script goal'
    negative = data['negative']
    if negative and (module or negative['phase'] != 'runtime' or 'async' in flags):
        return 'Module resolution or evaluation errors'
    if re.search(r'\$262\.(?:agent|AbstractModuleSource)\b', source):
        return 'Requires a specialized host'
    # Preserve the original, independently checked strict SameValue profile.
    if len(source.encode()) <= 16384 and javascript(name, source) is None:
        return {}
    mode = {'includes': data['includes'], 'strict': strict, 'async': 'async' in flags}
    if negative:
        mode['throws'] = negative['type']
    if module or re.search(r'\bimport\s*\(', source):
        if re.search(r'''["'][^"'\n]*\.(?:json|wasm|txt)["']''', source):
            return 'Non-JavaScript imports'
        mode['module'] = module
    return mode


def sample(seed, limit):
    files, harness_files = read(original=True)
    excluded, cases = Counter(), []
    for name, source in files.items():
        mode = classify(name, source)
        if isinstance(mode, str):
            excluded[mode] += 1
        else:
            if 'module' in mode:
                mode['dependencies'] = helpers(name, source, files)
            cases.append(dict(id=name, source=source, **mode))
    cases.sort(key=lambda item: hashlib.sha256(f"{seed}:{item['id']}".encode()).digest())
    names = {'sta.js', 'assert.js'} | {n for item in cases for n in item.get('includes', [])}
    harness = {'harness/' + n: harness_files[n] for n in sorted(names)}
    return dict(excluded=excluded, eligible=len(cases), cases=cases[:limit], harness=harness), files.keys()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sample', type=Path, required=True)
    parser.add_argument('--seed', type=int, default=262)
    parser.add_argument('--limit', type=int, default=256)
    args = parser.parse_args()
    if args.limit < 1 or not 0 <= args.seed <= 0xffffffff:
        parser.error('Use a positive limit and an unsigned 32-bit seed')
    profile, _ = sample(args.seed, args.limit)
    if args.sample.resolve().is_relative_to(HERE.parents[2]):
        parser.error('Write sampled source outside the checkout')
    args.sample.write_text(json.dumps(profile))
