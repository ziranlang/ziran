"""Compile all Sleep production Kotlin together and validate the resulting ZX image.

Run python3 -B tests/compiler/kotlin_sleep_app.py ../../kryon/sleep --output FILE.
This measures source compilation and image structure only. Android packaging,
installation and runtime behavior require separate checks.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile

from kotlin_sleep_sources import ROOT, inputs

sys.path.insert(0, str(ROOT / 'tools'))
import android_resources
import room_schema


def schema_inputs(root):
    return {path.relative_to(root).as_posix(): sha256(path.read_bytes()).hexdigest()
            for path in sorted((root / 'schemas/xyz.waozi.sleep.SleepDb').glob('*.json'))}


def resource_inputs(root):
    return {f'{label}/{path.relative_to(folder)}': sha256(path.read_bytes()).hexdigest()
            for label, folder in [('app', root / 'src/main/res'),
                                  ('host', android_resources.HOST / 'res')]
            for path in sorted(folder.rglob('*')) if path.is_file()}


def measure(root):
    sources = inputs(root)
    main, = [name for name in sources if Path(name).name == 'MainActivity.kt']
    order = [main, *(name for name in sources if name != main)]
    schemas = schema_inputs(root)
    resources = resource_inputs(root)
    report = compile_sources(root, order, sources)
    report['room_schemas'] = schemas
    report['android_resources'] = resources
    if sources != inputs(root) or schemas != schema_inputs(root) or resources != resource_inputs(root):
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
        metadata = Path(directory) / 'RoomSchema.kt'
        metadata.write_text(room_schema.generate(root / 'schemas/xyz.waozi.sleep.SleepDb'))
        report['room_metadata_sha256'] = sha256(metadata.read_bytes()).hexdigest()
        bindings, aapt = android_resources.link(root / 'src/main/res', 'xyz.waozi.sleep', 36,
                                                Path(directory))
        report['android_resource_bindings_sha256'] = sha256(bindings.read_bytes()).hexdigest()
        report['android_resource_symbols'] = bindings.with_suffix('.txt').read_text().splitlines()
        report['aapt2_sha256'] = sha256(aapt.read_bytes()).hexdigest()
        for stage, command in [
            ('compile', [binary, 'source', *(root / name for name in order), metadata, bindings, '-o', image]),
            ('validate', [ROOT / 'spec/zx-spec/build/zx01-check', image]),
        ]:
            result = subprocess.run(command, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, timeout=180)
            output = result.stdout.replace(str(root) + '/', '').replace(str(directory) + '/', '')
            record = dict(stage=stage, exit=result.returncode, output=output[:4096])
            if stage == 'compile':
                # Count every emitted source diagnostic before clipping the log. A
                # compiler may stop early, so this is not a count of missing APIs.
                counts = Counter()
                messages = Counter()
                details = {}
                for match in re.finditer(r'^(.+?\.kt):\d+:\d+: (.+)$', output, re.MULTILINE):
                    counts[match[1]] += 1
                    messages[match[2]] += 1
                    details.setdefault(match[1], []).append(match[2])
                record['messages_by_source'] = dict(sorted(details.items()))
                record['first_diagnostic_by_source'] = {
                    name: items[0] for name, items in record['messages_by_source'].items()
                }
                record['diagnostics_by_message'] = dict(messages.most_common())
                record['diagnostics_by_source'] = dict(sorted(counts.items()))
                record['diagnostics_emitted'] = sum(counts.values())
                if result.returncode and not counts:
                    record['compiler_failure'] = 'Compilation failed without Kotlin source diagnostics'
            report['stages'].append(record)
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
        if 'compiler_failure' in row:
            print(row['compiler_failure'])
        elif 'diagnostics_emitted' in row:
            print(row['diagnostics_emitted'], 'Kotlin source diagnostics emitted')
            for name, count in Counter(row['diagnostics_by_source']).most_common(10):
                print(count, name)
        print(row['stage'], 'exit', row['exit'], row['output'].strip())
    raise SystemExit(int(any(row['exit'] for row in report['stages'])))
