"""Check every original production Kotlin file, without extracting declarations.

Run python3 tests/compiler/kotlin_sleep_sources.py ../../kryon/sleep --output FILE
from the SDK root after building ziran-compile. An individual check does not resolve a Gradle project. Keep
its result separate from whole-app, library, runtime and packaging coverage.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def inputs(root):
    sources = sorted((root / 'src/main').rglob('*.kt'))
    required = {'MainActivity.kt', 'Heart.kt', 'Model.kt', 'Services.kt'}
    if not required <= {p.name for p in sources}:
        raise ValueError('Missing Sleep production sources')
    return {path.relative_to(root).as_posix(): sha256(path.read_bytes()).hexdigest() for path in sources}


def measure(root):
    binary = ROOT / 'build/ziran-compile'
    digest = sha256(binary.read_bytes()).hexdigest()
    sources = inputs(root)
    rows = []
    for relative, fingerprint in sources.items():
        path = root / relative
        # The checkout launcher can rebuild the compiler mid-scan and mix build
        # warnings into the first file's diagnostics. Use the measured binary.
        result = subprocess.run([binary, 'check', path], cwd=ROOT,
                                env=dict(os.environ, ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(binary.parent)),
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=45)
        if result.returncode < 0:
            raise RuntimeError(f'{relative}: compiler signal {-result.returncode}')
        output = result.stdout.replace(str(path), relative).strip()
        if result.returncode and not output.startswith(relative + ':'):
            raise RuntimeError(f'{relative}: no source diagnostic at start of output: {output[:240]}')
        rows.append(dict(source=relative, sha256=fingerprint, exit=result.returncode,
                         diagnostic=output[:1600] if result.returncode else ''))
    if sources != inputs(root) or sha256(binary.read_bytes()).hexdigest() != digest:
        raise RuntimeError('Inputs changed during checks')
    return dict(compiler_sha256=digest, scope='individual production source checks', results=rows)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    report = measure(args.checkout.resolve())
    args.output.write_text(json.dumps(report, indent=2) + '\n')
    failures = Counter(re.sub(r'^.*?\.kt:\d+:\d+: ', '', row['diagnostic'].splitlines()[0])
                       for row in report['results'] if row['exit'])
    print(len(report['results']), 'individual source checks,', sum(failures.values()), 'failed')
    for message, count in failures.most_common(10):
        print(count, message[:160])
    raise SystemExit(1 if failures else 0)
