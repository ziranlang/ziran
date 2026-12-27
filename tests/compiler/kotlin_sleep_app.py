"""Compile all Sleep production Kotlin together and validate the resulting ZX image.

Run python3 -B tests/compiler/kotlin_sleep_app.py ../../kryon/sleep --output FILE.
This measures source compilation and image structure only. Android packaging,
installation and runtime behavior require separate checks.
"""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep_sources import ROOT, inputs


def measure(root):
    sources = inputs(root)
    main, = [name for name in sources if Path(name).name == 'MainActivity.kt']
    order = [main, *(name for name in sources if name != main)]
    report = compile_sources(root, order, sources)
    if sources != inputs(root):
        raise RuntimeError('Inputs changed during compilation')
    return report


def compile_sources(root, order, sources):
    binary = ROOT / 'build/ziran-compile'
    digest = sha256(binary.read_bytes()).hexdigest()
    report = dict(compiler_sha256=digest, sources={name: sources[name] for name in order},
                  scope='combined production Kotlin sources', stages=[])
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(binary.parent))
    with tempfile.TemporaryDirectory(prefix='sleep-app-') as directory:
        image = Path(directory) / 'Sleep.zx'
        for stage, command in [
            ('compile', [binary, 'source', *(root / name for name in order), '-o', image]),
            ('validate', [ROOT / 'spec/zx-spec/build/zx01-check', image]),
        ]:
            result = subprocess.run(command, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, timeout=180)
            output = result.stdout.replace(str(root) + '/', '').replace(str(image), image.name)
            report['stages'].append(dict(stage=stage, exit=result.returncode, output=output[:4096]))
            if result.returncode:
                break
            if stage == 'compile':
                if not image.is_file() or not image.stat().st_size:
                    raise RuntimeError('Compiler succeeded without producing a ZX image')
                report['image_sha256'] = sha256(image.read_bytes()).hexdigest()
    if digest != sha256(binary.read_bytes()).hexdigest():
        raise RuntimeError('Inputs changed during compilation')
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    report = measure(args.checkout.resolve())
    args.output.write_text(json.dumps(report, indent=2) + '\n')
    print(len(report['sources']), 'production sources')
    for row in report['stages']:
        print(row['stage'], 'exit', row['exit'], row['output'].strip())
    raise SystemExit(int(any(row['exit'] for row in report['stages'])))
