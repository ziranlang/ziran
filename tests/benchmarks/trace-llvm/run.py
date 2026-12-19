"""Exact semantic differential checks for the opt-in LLVM loop tier; no timing."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
CASES = {
    'aliases': ('aliases.py', 'python', True),
    'replay': ('replay.py', 'python', True),
    'calls': ('calls.py', 'python', True),
    'numeric': ('numeric.js', 'node', False),
    'map_aliases': ('map_aliases.js', 'node', True),
    'map_methods': ('map_methods.js', 'node', True),
    'effects': ('effects.js', 'node', True),
    'debug_gc': ('debug_gc.lua', 'lua', True),
}
PROFILE = re.compile(rb'ZX01 LLVM JIT attempts=(\d+) compiled=(\d+) bytes=(\d+) '
                     rb'compile_ns=(\d+) entries=(\d+) iterations=(\d+)\n')
KEYS = ('attempts', 'compiled', 'bytes', 'compile_ns', 'entries', 'iterations')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def run(command, env, directory, label, allow_failure=False):
    result = subprocess.run([str(item) for item in command], env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=180)
    (directory / (label + '.stdout')).write_bytes(result.stdout)
    (directory / (label + '.stderr')).write_bytes(result.stderr)
    if result.returncode and not allow_failure:
        raise RuntimeError(f'{label} failed ({result.returncode}); see {directory}')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, required=True)
    parser.add_argument('--runner', type=Path, required=True)
    parser.add_argument('--library-dir', type=Path)
    parser.add_argument('--root', type=Path, default=Path.cwd())
    parser.add_argument('--harness', type=Path)
    parser.add_argument('--reference-input', type=Path, action='append', default=[])
    parser.add_argument('--lua', default='lua5.1')
    parser.add_argument('--node', default='node')
    parser.add_argument('--cases', nargs='+', choices=CASES, default=list(CASES))
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    compiler, runner = args.compiler.resolve(), args.runner.resolve()
    inputs = [compiler, runner, Path(__file__).resolve()]
    inputs.extend(HERE / CASES[name][0] for name in args.cases)
    inputs.extend(path.resolve() for path in args.reference_input)
    languages = {CASES[name][1] for name in args.cases}
    for language, executable in (('python', sys.executable), ('node', args.node), ('lua', args.lua)):
        if language in languages:
            found = shutil.which(executable)
            if not found:
                raise RuntimeError(f'Missing required reference executable: {executable}')
            inputs.append(Path(found).resolve())
    if args.harness:
        args.harness = args.harness.resolve()
        inputs.append(args.harness)
    if args.library_dir:
        args.library_dir = args.library_dir.resolve()
        inputs.append(args.library_dir / 'libzxguest.so')
        provider = args.library_dir / 'zx-modules.so'
        if provider.is_file():
            inputs.append(provider)
    before = {str(path): digest(path) for path in inputs}
    env = os.environ.copy()
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_EXECUTION_PROFILE', 'ZIRAN_HEAP_PROFILE', 'ZIRAN_CPU_PROFILE',
                'ZIRAN_ZX01_TRAIN', 'ZIRAN_ZX01_PROFILE', 'ZIRAN_ZX01_JIT'):
        env.pop(key, None)
    env['HARMONY_DESKTOP_RECOVERY'] = '0'
    env['ZIRAN_ROOT'] = str(args.root.resolve())
    if args.library_dir:
        env['ZIRAN_ZX01_LLVM'] = str(args.library_dir / 'libzxguest.so')
    report = {'inputs': before, 'cases': {}, 'timing': False}
    failures = []
    try:
        for name in args.cases:
            filename, language, require_native = CASES[name]
            work = output / name
            work.mkdir()
            source = Path(shutil.copy2(HERE / filename, work))
            if language == 'python':
                reference_command = [sys.executable, '-I', source]
            elif language == 'node':
                reference = work / 'reference.mjs'
                text = source.read_text()
                prefix = 'import { print } from "ziran";'
                if not text.startswith(prefix):
                    raise RuntimeError('Unexpected JS import; refusing to rewrite semantics')
                reference.write_text('const print = (...args) => console.log(...args);' +
                                     text[len(prefix):])
                reference_command = [args.node, reference]
            else:
                reference_command = [args.lua, source]
            expected = run(reference_command, env, work, 'reference').stdout
            if not expected.strip():
                raise RuntimeError(f'{name}: empty reference')
            image = work / 'case.zx'
            run([compiler, 'build', source, '--target', 'zx', '-o', image],
                env, work, 'compile')
            with image.open('rb') as stream:
                magic, rev, size, reserved = struct.unpack('<4sIII', stream.read(16))
                if (magic != b'ZX01' or rev not in (1, 2) or
                        size != image.stat().st_size or reserved != 0):
                    raise RuntimeError(f'{name}: invalid ZX01 image')
            image_hash = digest(image)
            observed = []
            for tier in ('portable', 'native-1', 'native-2'):
                active = env.copy()
                active['ZIRAN_ZX01_JIT'] = '0' if tier == 'portable' else 'profile'
                active['ZIRAN_HEAP_PROFILE'] = str(work / (tier + '.heap.json'))
                result = run([runner, image], active, work, tier)
                if result.stdout != expected:
                    failures.append(f'{name}/{tier}: output differs from {language}; see {work}')
                if tier == 'portable':
                    if result.stderr:
                        failures.append(f'{name}: unexpected portable diagnostics')
                else:
                    match = PROFILE.fullmatch(result.stderr)
                    if not match:
                        failures.append(f'{name}/{tier}: invalid native profile')
                    else:
                        counters = dict(zip(KEYS, map(int, match.groups())))
                        if require_native and not all(counters[k] > 0 for k in
                                                      ('compiled', 'entries', 'iterations')):
                            failures.append(f'{name}/{tier}: native tier never entered: {counters}')
                        observed.append(counters)
                heap = json.loads((work / (tier + '.heap.json')).read_text())
                if name == 'debug_gc' and heap['collections'] < 13:
                    failures.append(f'{name}/{tier}: forced GC did not run')
                if name in ('calls', 'effects') and not heap['collections']:
                    failures.append(f'{name}/{tier}: allocation loop did not collect')
                if digest(image) != image_hash:
                    raise RuntimeError(f'{name}: image mutated')
            report['cases'][name] = dict(reference=language, stdout_sha256=hashlib.sha256(expected).hexdigest(),
                                         image_sha256=image_hash, native_required=require_native,
                                         native=observed)
            failed = any(error.startswith(name + '/') or error.startswith(name + ':')
                         for error in failures)
            report['cases'][name]['pass'] = not failed
            print(name + ': exact reference/portable/native/native-repeat ' +
                  ('FAIL' if failed else 'PASS'), flush=True)
        if args.harness:
            result = run([args.harness], env, output, 'harness')
            report['harness'] = json.loads(result.stdout)
            if not report['harness'].get('native_entries', 0):
                raise RuntimeError('Harness did not enter generated code')
            error = run([args.harness, '--error-after-retire'], env, output,
                        'harness-error-after-retire', allow_failure=True)
            if (error.returncode != 2 or error.stdout or
                    not error.stderr.startswith(b'retired pending compile; draining\n') or
                    b'ZX01 LLVM loop compiler:' not in error.stderr):
                raise RuntimeError('Retired real LLVM compiler error did not fail at drain')
            report['harness_error_after_retire'] = {
                'pass': True, 'returncode': error.returncode,
                'stderr_sha256': hashlib.sha256(error.stderr).hexdigest(),
            }
        report['errors'] = failures
        report['pass'] = not failures
    except Exception as error:
        report['pass'] = False
        report['error'] = str(error)
        raise
    finally:
        report['inputs_after'] = {str(path): digest(path) for path in inputs}
        if report['inputs_after'] != before:
            report['pass'] = False
            report['input_mutation'] = True
        (output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    if not report['pass']:
        raise RuntimeError('; '.join(failures) if failures else 'Inputs changed during verification')


if __name__ == '__main__':
    main()
