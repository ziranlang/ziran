#!/usr/bin/env python3
"""Capture a full Shovey comparison under one lock, with durable evidence."""

import argparse
from datetime import datetime, timezone
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import resource
import shlex
import shutil
import subprocess
import sys

import run
import verify


def save(path, value):
    temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(value, indent=2, allow_nan=False) + '\n')
    temporary.replace(path)


def installed_sources(app, packages):
    """Verify the installed native sources actually consumed by the player."""
    stamp = (app / 'modules/.ziran-installed').read_text().strip()
    verify.require(re.fullmatch('[0-9a-f]{64}', stamp), 'Invalid Shovey installation stamp')
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache'))
    project = hashlib.sha256(str(app.resolve()).encode()).hexdigest()
    installed = cache / 'ziran/projects' / project / 'packages' / stamp
    verify.require(installed.is_dir(), 'Missing canonical Shovey lock cache')
    files = {}
    for source in installed.rglob('*'):
        if not source.is_file():
            continue
        relative = source.relative_to(installed)
        package = '/'.join(relative.parts[:2])
        name = '/'.join(relative.parts[2:])
        expected = packages.get(package, {}).get('files', {}).get(name)
        digest = run.sha256(source)
        verify.require(digest == expected, f'Installed source differs from Shovey lock: {relative}')
        files[str(source)] = digest
    verify.require(files, 'Empty Shovey lock cache')
    return files


def snapshot():
    """Record actual source bytes separately from mutable HEAD provenance."""
    root, app = run.ROOT, run.APP
    files, repositories = {}, {}
    packages = json.loads((app / 'ziran.lock').read_text())['packages']
    # The Lua frontend loads this SDK module even when the application does
    # not declare it in ziran.lock (src/compiler/frontends/lua/modules.c, load_library).
    modules = sorted({root / 'modules' / name.split('/', 1)[1]
                      for name in (*packages, 'ziran/lua') if name.startswith('ziran/')})
    lua = root / 'modules/lua/lua.c'
    files[str(lua)] = run.sha256(lua)
    # The ignored local link map selects the packages copied into the capture.
    links = app / 'ziran.local.toml'
    if links.is_file():
        files[str(links)] = run.sha256(links)
    # The SDK index contains gitlinks for these build inputs. Reading only
    # the parent index misses edits inside the frontend and runtime checkouts.
    components = [root / 'zx-runtime', root / 'zx-runner']
    for directory in ('src', 'src/compiler/frontends', 'src/compiler/shared'):
        components.extend(sorted(entry.parent for entry in (root / directory).glob('*/.git')))
    for repo in [root, app, *components, *modules]:
        if not (repo / '.git').exists():
            continue
        names = subprocess.check_output(['git', '-C', str(repo), 'ls-files', '-z', '--cached', '--others', '--exclude-standard']).decode().split(chr(0))
        for name in names:
            if not name:
                continue
            parts = Path(name).parts
            if '__pycache__' in parts:
                continue
            if repo in components and parts[0] in ('.github', '.gitea', 'build', 'tests'):
                continue
            if repo == root:
                if parts[0] not in ('src', 'include', 'tools', 'scripts', 'tests', 'Makefile', 'ziran', 'package.json', 'package-lock.json'):
                    continue
                if parts[0] == 'tests' and not (name.startswith('tests/benchmarks/applications/') or name.startswith('tests/benchmarks/lib/')):
                    continue
            if Path(name).suffix == '.md' or any(part in ('docs', 'tests', 'examples', 'site') for part in parts) and repo not in (root, app):
                continue
            if repo == app and parts[0] in ('docs', 'fastlane', 'backup', 'work'):
                continue
            path = repo / name
            if path.is_file():
                files[str(path)] = run.sha256(path)
        repositories[str(repo)] = run.revision(repo, '.')
    # Installed lock inputs may be ignored by Git. Preserve their actual bytes.
    for path in (app / 'modules').rglob('*'):
        if path.is_file():
            files[str(path)] = run.sha256(path)
    if packages:
        files.update(installed_sources(app, packages))
    # Native module headers can refer to sibling cores outside the package graph.
    pending = [Path(name) for name in files if Path(name).suffix in ('.c', '.h')]
    while pending:
        source = pending.pop()
        for name in re.findall(r'^\s*#\s*include\s*"([^"]+)"', source.read_text(errors='replace'), re.M):
            header = (source.parent / name).resolve()
            if header.is_file() and str(header) not in files:
                files[str(header)] = run.sha256(header)
                if header.suffix in ('.c', '.h'):
                    pending.append(header)
    tools = {}
    for name in ('cc', 'gcc', 'clang', 'clang-19', 'llvm-config', 'make', 'ar', 'nm', 'love', 'luajit', 'pkg-config', 'Xvfb', 'python3', 'stdbuf'):
        path = shutil.which(name)
        if path:
            tools[name] = {'path': str(Path(path).resolve()), 'sha256': run.sha256(path)}
    environment = {
        name: os.environ.get(name) for name in (
            'CC', 'CFLAGS', 'CPPFLAGS', 'LDFLAGS', 'MAKEFLAGS', 'ZIRAN_CLANG',
            'LUAJIT_CFLAGS', 'XDG_CACHE_HOME', 'TMPDIR', 'CPATH',
            'C_INCLUDE_PATH', 'LIBRARY_PATH', 'COMPILER_PATH', 'GCC_EXEC_PREFIX'
        )
    }
    for name in ('CC', 'ZIRAN_CLANG'):
        if environment[name]:
            executable = shlex.split(environment[name])[0]
            path = shutil.which(executable)
            verify.require(path is not None, 'Missing configured compiler: ' + executable)
            tools[name] = {'path': str(Path(path).resolve()), 'sha256': run.sha256(path)}
    for name in ('ziran-compile', 'ziran-run'):
        path = root / 'build' / name
        if path.is_file():
            tools[name] = {'path': str(path), 'sha256': run.sha256(path)}
    libraries = {}
    for name in ('cc', 'clang', 'love'):
        if name not in tools:
            continue
        for line in subprocess.check_output(['ldd', tools[name]['path']], text=True).splitlines():
            for token in line.split():
                if token.startswith('/') and Path(token).is_file():
                    libraries[token] = run.sha256(token)
    return {'files': files, 'repositories': repositories, 'tools': tools,
            'libraries': libraries, 'environment': environment, 'luajit': run.luajit_headers()}


def unchanged(before, after, allow_build=False):
    for key in ('files', 'libraries', 'luajit', 'environment'):
        if key == 'files' and before[key] != after[key]:
            changed = sorted(name for name in before[key].keys() | after[key].keys()
                             if before[key].get(name) != after[key].get(name))
            raise ValueError(f'Capture inputs changed: {len(changed)} files, ' + ', '.join(changed[:12]))
        verify.require(before[key] == after[key], 'Capture inputs changed: ' + key)
    allowed = {'ziran-compile', 'ziran-run'} if allow_build else set()
    verify.require({k: v for k, v in before['tools'].items() if k not in allowed} ==
                   {k: v for k, v in after['tools'].items() if k not in allowed}, 'Toolchain changed')


def stable_inputs(folder):
    """Reject drift during source discovery before starting the shared build."""
    initial = snapshot()
    save(folder / 'preflight.json', initial)
    before = snapshot()
    save(folder / 'before.json', before)
    unchanged(initial, before)
    return before


def command(arguments, log, *, manifest=None):
    """Stream bounded lines and retain full output without hiding failures."""
    environment = os.environ.copy()
    if manifest is not None:
        environment['SHOVEY_CAPTURE_MANIFEST'] = str(manifest)
    with log.open('w') as output:
        process = subprocess.Popen([str(a) for a in arguments], cwd=run.ROOT, env=environment,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        for line in process.stdout:
            output.write(line)
            output.flush()
            print(line, end='', flush=True)
        code = process.wait()
    if code:
        raise RuntimeError(f'Command failed ({code}); see {log}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='New evidence directory outside the checkout')
    parser.add_argument('--lock', type=Path, required=True, help='Shared build and CPU timing lock')
    parser.add_argument('--memory-mib', type=int, required=True, help='Estimated whole-task allowance, not a measured peak')
    parser.add_argument('--scratch-mib', type=int, required=True)
    parser.add_argument('--headroom-mib', type=int, default=2048)
    options = parser.parse_args()
    if min(options.memory_mib, options.scratch_mib, options.headroom_mib) <= 0:
        parser.error('Resource allowances must be positive')
    folder = options.output.resolve()
    if folder.is_relative_to(run.ROOT):
        parser.error('Keep generated builds, saves and raw evidence outside the checkout')
    folder.mkdir(parents=True, exist_ok=True)
    receipt = folder / 'capture.json'
    # O_EXCL makes a second invocation fail before waiting or executing any work.
    try:
        descriptor = os.open(receipt, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    except FileExistsError:
        parser.error('Existing capture receipt: inspect its managed command and evidence; do not duplicate the run')
    os.close(descriptor)
    state = {'schema': 1, 'status': 'waiting', 'started': datetime.now(timezone.utc).isoformat(), 'source_head': run.git(run.ROOT, 'rev-parse', 'HEAD'), 'lock': str(options.lock.resolve()), 'output': str(folder)}
    save(receipt, state)
    for name in run.SCRUB_ENV:
        os.environ.pop(name, None)
    os.environ.update(HARMONY_DESKTOP_RECOVERY='0', MAKEFLAGS='-j1')
    os.environ.setdefault('TMPDIR', str(folder.parent))
    try:
        with options.lock.open('a') as lock:
            print('Waiting for shared benchmark lock', flush=True)
            fcntl.flock(lock, fcntl.LOCK_EX)
            available = int(next(line.split()[1] for line in Path('/proc/meminfo').read_text().splitlines() if line.startswith('MemAvailable:'))) * 1024
            disk = shutil.disk_usage(folder).free
            state['admission'] = {'available_memory_bytes': available, 'available_scratch_bytes': disk, 'task_memory_allowance_bytes': options.memory_mib * 1048576, 'host_headroom_bytes': options.headroom_mib * 1048576, 'scratch_allowance_bytes': options.scratch_mib * 1048576, 'basis': 'Caller-supplied conservative estimate; not a measured build peak'}
            save(receipt, state)
            verify.require(available >= (options.memory_mib + options.headroom_mib) * 1048576 and disk >= options.scratch_mib * 1048576, 'Insufficient resources for the full capture')
            run.love_version()
            run.luajit_headers()
            state['status'] = 'preflight'
            save(receipt, state)
            before = stable_inputs(folder)
            state['status'] = 'scoring'
            save(receipt, state)
            report_path = folder / 'shovey-benchmarks-linux.json'
            command([sys.executable, '-u', run.ROOT / 'tests/benchmarks/applications/run', '--app', 'shovey', '--platform', 'linux', '--zx01-aot', '--campaign', '--cpu-profile', '--runs', '7', '--keep', '--output', report_path], folder / 'score.log',
                    manifest=folder / 'before.json')
            after_score = snapshot()
            save(folder / 'after-score.json', after_score)
            unchanged(before, after_score, allow_build=True)
            kept = [line.removeprefix('kept scratch tree at ').strip() for line in (folder / 'score.log').read_text().splitlines() if line.startswith('kept scratch tree at ')]
            verify.require(len(kept) == 1, 'Expected exactly one retained build receipt')
            scratch = Path(kept[0]).resolve()
            state.update(status='phases', scratch=str(scratch))
            save(receipt, state)
            phase_path = folder / 'shovey-phases-linux.json'
            command([sys.executable, '-B', run.HERE / 'phases.py', report_path, scratch, '--output', phase_path], folder / 'phases.log')
            after = snapshot()
            save(folder / 'after.json', after)
            unchanged(after_score, after)
            result = verify.verify_reports(report_path.read_bytes(), phase_path.read_bytes())
            result['verified_artifacts'] = verify.verify_artifacts(json.loads(report_path.read_bytes()), scratch)
            result['bodies'] = verify.execution_bodies(json.loads(report_path.read_bytes()), scratch)
            result['passed'] = True
            save(folder / 'verification.json', result)
            state.update(status='complete', report_sha256=result['report_sha256'], phases_sha256=result['phases_sha256'], largest_reaped_child_peak_rss_bytes=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss * 1024)
    except BaseException as error:
        state.update(status='failed', error=str(error))
        raise
    finally:
        state['updated'] = datetime.now(timezone.utc).isoformat()
        save(receipt, state)


if __name__ == '__main__':
    main()
