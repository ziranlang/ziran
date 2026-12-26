"""Measure normal source-to-ZX CLI builds. Run serially on a stable checkout."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
COMPILER = ROOT / 'build/ziran-compile'
LANGUAGES = {'c': 'C99', 'java': 'Java', 'js': 'JavaScript', 'lua': 'Lua',
             'py': 'Python', 'ts': 'TypeScript', 'jsx': 'JSX', 'tsx': 'TSX', 'html': 'HTML'}
MARKUP = {'jsx', 'tsx', 'html'}
MODES = ('clean', 'warm', 'edit')
SETTINGS = dict(ZIRAN_ROOT=str(ROOT), MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1',
                OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')


def source(ext, edited):
    if ext in MARKUP:
        label = 'Edited' if edited else 'Normal'
        body = ''.join(f'  <div>{label} row {i}</div>\n' for i in range(1, 33))
        if ext == 'html':
            return f'<!doctype html>\n<html><body>\n{body}</body></html>\n'
        return f'export default (\n<window>\n{body}</window>\n);\n'
    seed = 8 if edited else 7
    functions, calls = [], []
    for i in range(1, 33):
        name = f'step{i}'
        expr = f'x + {i}'
        if ext in ('c', 'java'):
            definition = f'static int {name}(int x) {{ return {expr}; }}'
        elif ext == 'lua':
            definition = f'local function {name}(x) return {expr} end'
        elif ext == 'py':
            definition = f'def {name}(x):\n    return {expr}\n'
        else:
            annotation = ': number' if ext == 'ts' else ''
            definition = f'function {name}(x{annotation}){annotation} {{ return {expr}; }}'
        functions.append(definition)
        calls.append(f'total = {name}(total)' + ('' if ext in ('lua', 'py') else ';'))
    head = '\n'.join(functions)
    steps = '\n'.join(calls)
    if ext == 'c':
        return (f'#include <stdio.h>\n{head}\nint main(void) {{\nint total = {seed};\n'
                f'{steps}\nprintf("%d\\n", total);\nreturn 0;\n}}\n')
    if ext == 'java':
        return (f'class Main {{\n{head}\npublic static void main(String[] args) {{\n'
                f'int total = {seed};\n{steps}\nSystem.out.println(total);\n}}\n}}\n')
    if ext in ('lua', 'py'):
        prefix = 'local ' if ext == 'lua' else ''
        return f'{head}\n{prefix}total = {seed}\n{steps}\nprint(total)\n'
    return f'{head}\nlet total = {seed};\n{steps}\nconsole.log(total);\n'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def text_table(image):
    # ZX01 starts with a 16-byte header and a vector of padded tagged strings.
    with Path(image).open('rb') as stream:
        if stream.read(4) != b'ZX01':
            raise ValueError(image)
        stream.seek(16)
        count = int.from_bytes(stream.read(4), 'little')
        for _ in range(count):
            tag = int.from_bytes(stream.read(4), 'little')
            size = (tag >> 1) * (1 + (tag & 1))
            yield stream.read(size).decode('utf-16le' if tag & 1 else 'ascii')
            stream.read(-size % 4)


def identity():
    compiler = ROOT / 'src/compiler'
    paths = subprocess.check_output(['git', 'ls-files', '-z', '--cached', '--others',
                                     '--exclude-standard'], cwd=compiler).decode().split('\0')
    files = {f'src/compiler/{name}': digest(compiler / name) for name in paths
             if name.endswith(('.c', '.h', '.inc')) and (compiler / name).is_file()}
    return files | {name: digest(ROOT / name) for name in
            ('build/ziran-compile', 'ziran', 'Makefile', 'tools/compiler-cache.py',
             'src/compiler/semantics/binding/modules.c')}


def run(command, env):
    proc = subprocess.run(command, cwd=ROOT, env=env, capture_output=True, timeout=300)
    if proc.returncode:
        raise RuntimeError(command, proc.stderr.decode()[-2000:])
    return dict(command=command, status=proc.returncode, stdout_sha256=hashlib.sha256(proc.stdout).hexdigest(),
                stderr=proc.stderr.decode()), proc.stdout


def build(entry, output, cache, env, profile):
    if output.exists():
        raise FileExistsError(output)
    command = ['./ziran', 'build', str(entry), '--target', 'zx', '-o', str(output)]
    settings = dict(env, XDG_CACHE_HOME=str(cache), ZIRAN_COMPILER_PROFILE=str(int(profile)))
    with tempfile.TemporaryFile() as log:
        start = time.perf_counter_ns()
        child = subprocess.Popen(['timeout', '180', *command], cwd=ROOT, env=settings,
                                 stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=log)
        _, status, usage = os.wait4(child.pid, 0)
        wall = time.perf_counter_ns() - start
        child.returncode = os.waitstatus_to_exitcode(status)
        log.seek(0)
        lines = log.read().decode().splitlines()
    if child.returncode:
        raise RuntimeError(command, lines[-15:])
    row = dict(command=command, cache=str(cache), wall_ms=wall / 1e6,
               user_ms=usage.ru_utime * 1000, system_ms=usage.ru_stime * 1000,
               max_rss_kib=usage.ru_maxrss, sha256=digest(output), zx_bytes=output.stat().st_size)
    if profile:
        report, = [line for line in lines if line.startswith('{"compiler_profile":')]
        lines.remove(report)
        data = json.loads(report)
        if data['incomplete'] or data['abandoned_scopes']:
            raise RuntimeError('incomplete compiler profile')
        elapsed = data['elapsed_ns']
        records = data['records']
        if (elapsed <= 0 or data['unscoped_ns'] < 0 or
                sum(r['self_ns'] for r in records) + data['unscoped_ns'] != elapsed or
                any(not 0 <= r['self_ns'] <= r['inclusive_ns'] <= elapsed for r in records)):
            raise RuntimeError('inconsistent compiler profile timings')
        row['report'] = data
        row['counts'] = {r['phase']: r['count'] for r in data['records'] if r['count']}
        row['modules'] = sorted({r['module'] for r in data['records'] if r['module']})
    row['cache_bytes'] = sum(p.stat().st_size for p in cache.rglob('*') if p.is_file())
    row['stderr'] = lines
    return row


def summarize(rows):
    result = {}
    for mode in MODES:
        samples = [r for r in rows if r['mode'] == mode]
        elapsed = sorted(r['wall_ms'] for r in samples)
        result[mode] = dict(n=len(samples), median_ms=statistics.median(elapsed),
                            p95_ms=elapsed[math.ceil(.95 * len(samples)) - 1],
                            cpu_ms=statistics.median(r['user_ms'] + r['system_ms'] for r in samples),
                            rss_kib=statistics.median(r['max_rss_kib'] for r in samples))
    return result


def capture(scratch, repetitions):
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_') and k != 'BUILD_DIR'}
    env.update(SETTINGS, XDG_CACHE_HOME=str(scratch / 'validation'), TMPDIR=str(scratch))
    before = identity()
    cases = {}
    result = dict(host=platform.platform(), settings=SETTINGS, cwd=str(ROOT), inputs=before,
                  harness_sha256=digest(Path(__file__)), cases=cases, timeout_seconds=180,
                  revisions={p: subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT / p,
                                                       text=True).strip() for p in ('.', 'src/compiler')})
    for ext, language in LANGUAGES.items():
        folder = scratch / ext
        folder.mkdir()
        entry = folder / f'main.{ext}'
        versions = {}
        for key in ('original', 'edit'):
            text = source(ext, key == 'edit')
            versions[key] = dict(text=text, bytes=len(text.encode()), sha256=hashlib.sha256(text.encode()).hexdigest())
        cases[ext] = dict(language=language, entry=str(entry), versions=versions, rows=[])
    modules = {}
    for trial in range(-1, repetitions):
        order = list(cases)
        offset = trial % len(order)
        for ext in order[offset:] + order[:offset]:
            case = cases[ext]
            entry = Path(case['entry'])
            cache = entry.parent / f'cache-{trial}'
            cache.mkdir()
            for mode in (('profile',) if trial < 0 else MODES):
                version = case['versions']['edit' if mode == 'edit' else 'original']
                if mode != 'warm':
                    entry.write_text(version['text'])
                if digest(entry) != version['sha256']:
                    raise RuntimeError(entry)
                output = entry.parent / f'{trial}-{mode}.zx'
                row = build(entry, output, cache, env, trial < 0)
                if digest(COMPILER) != before['build/ziran-compile']:
                    raise RuntimeError('compiler changed')
                row.update(mode=mode, trial=trial, source_sha256=version['sha256'])
                if trial < 0:
                    case['profile'] = row
                    for name in row['modules']:
                        path = Path(name)
                        if path.is_relative_to(ROOT) and path.is_file():
                            modules[name] = dict(bytes=path.stat().st_size, sha256=digest(path))
                else:
                    case['rows'].append(row)
                if version.setdefault('image_sha256', row['sha256']) != row['sha256']:
                    raise RuntimeError('inconsistent image', ext, mode, trial)
                if mode == 'edit' and row['sha256'] == case['versions']['original']['image_sha256']:
                    raise RuntimeError('stale image', ext)
                if trial >= 0:
                    version.setdefault('image', str(output))
            print(trial, ext, flush=True)
    for ext, case in cases.items():
        case['summary'] = summarize(case['rows'])
        case['target_10x_ms'] = case['summary']['clean']['median_ms'] / 10
        for row in [case['profile'], *case['rows']]:
            path = row['command'][-1]
            if digest(Path(path)) != row['sha256']:
                raise RuntimeError(path)
            row['inspect'], _ = run([str(COMPILER), 'inspect', path], env)
        for key, version in case['versions'].items():
            image = version['image']
            if ext in MARKUP:
                expected, absent = ('Edited', 'Normal') if key == 'edit' else ('Normal', 'Edited')
                labels = set(text_table(image))
                if any(f'{expected} row {i}' not in labels or f'{absent} row {i}' in labels
                       for i in range(1, 33)):
                    raise RuntimeError('incorrect markup', image)
                version['verified_labels'] = 32
                continue
            expected = b'536\n' if key == 'edit' else b'535\n'
            native = image + '.native'
            version['run'], stdout = run(['./ziran', 'run', image], env)
            if stdout != expected:
                raise RuntimeError(image, stdout)
            version['compile_native'], _ = run(['./ziran', 'build', image, '--target', 'native', '-o', native], env)
            version['native'], stdout = run([native], env)
            if stdout != expected:
                raise RuntimeError(native, stdout)
            version['verified_stdout'] = stdout.decode()
        print('verified', ext, flush=True)
    result['profiled_files'] = modules
    if any(digest(Path(p)) != info['sha256'] for p, info in modules.items()):
        raise RuntimeError('profiled source changed')
    if identity() != before or digest(Path(__file__)) != result['harness_sha256']:
        raise RuntimeError('toolchain changed')
    result['valid'] = True
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--repetitions', type=int, default=7)
    args = parser.parse_args()
    if args.repetitions < 7 or args.destination.exists():
        parser.error('use at least seven trials and a fresh destination')
    with tempfile.TemporaryDirectory(prefix='zx-languages-') as directory:
        data = capture(Path(directory), args.repetitions)
    with args.destination.open('x') as stream:
        stream.write(json.dumps(data, indent=2).replace(directory, '$SCRATCH'))
        stream.write('\n')
