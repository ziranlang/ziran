#!/usr/bin/env python3
"""Build and run web programs with finished engines instead of Emscripten.

A server on this computer stands in for the package registry. The engines are
the real ones; building them takes minutes the first time. Pass a directory that
engines.ts --write filled, together with its engines.json, to use those."""

import functools
import http.server
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from web_budget import web_workers

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
from check_web_engines import outdated  # noqa: E402

WEB = Path('tools/web')
# Each program with the text its page shows or prints.
PROGRAMS = {
    'examples/hello-world/main.tsx': 'Hello World',
    'examples/counter/main.tsx': 'count: 0',
    'examples/react/main.tsx': 'What should we brew?',
    'examples/account-forms/main.tsx': '',
    'examples/html-controls/main.tsx': '',
    'plain.lua': 'lua 3',
    'coroutine.lua': 'yielded 7',
    'tests/coverage/python/programs/class_callable_assignment.py': '',
}
SOURCES = {
    'plain.lua': 'local t = {1, 2, 3} print("lua " .. #t)\n',
    'coroutine.lua': 'print("yielded " .. coroutine.wrap(function() coroutine.yield(7) end)())\n',
}


class Registry(http.server.SimpleHTTPRequestHandler):
    """Serves published files. `fault` changes the answers."""
    fault = None
    requests = []

    def log_message(self, *_):
        pass

    def do_GET(self):
        Registry.requests.append(self.path)
        path = Path(self.translate_path(self.path))
        if not path.is_file():
            self.send_error(404)
            return
        data = path.read_bytes()
        if Registry.fault == 'other':
            data = path.with_name('console.mjs.gz').read_bytes()
        self.send_response(200)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        # Closing early leaves the client with half of the announced file.
        self.wfile.write(data[:len(data) // 2] if Registry.fault == 'interrupted' else data)


def checkout(directory):
    """This checkout through links, with its own copy of tools/web."""
    root = directory / 'checkout'
    (root / 'tools').mkdir(parents=True)
    for folder, own in ((ROOT, 'tools'), (ROOT / 'tools', 'web')):
        for entry in folder.iterdir():
            if entry.name != own:
                (root / entry.relative_to(ROOT)).symlink_to(entry)
    shutil.copytree(ROOT / WEB, root / WEB)
    return root


def main():
    scratch = tempfile.TemporaryDirectory()
    directory = Path(scratch.name)
    root = checkout(directory)
    record = root / WEB / 'engines.json'
    if len(sys.argv) > 1:
        published = Path(sys.argv[1])
        shutil.copy(sys.argv[2], record)
    else:
        published = directory / 'published'
        # Between releases the recorded engines are older than their sources.
        if record.exists() and any(outdated(json.loads(record.read_text(encoding='utf-8')))):
            record.unlink()
        _, build_env = web_workers(1, os.environ)
        subprocess.run(['node', '--experimental-transform-types', '--no-warnings',
                        root / WEB / 'engines.ts',
                        '--build' if record.exists() else '--write', published], env=build_env, check=True)
    server = http.server.ThreadingHTTPServer(
        ('127.0.0.1', 0), functools.partial(Registry, directory=str(published)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    for name, text in SOURCES.items():
        (directory / name).write_text(text, encoding='utf-8')
    environment = {**os.environ, 'ZIRAN_ROOT': str(root), 'EMCC': '/missing/emcc',
                   'ZIRAN_REGISTRY': f'http://127.0.0.1:{server.server_port}'}
    environment.pop('ZIRAN_WEB_ENGINE', None)
    compiler = os.environ.get('ZIRAN_COMPILER', ROOT / 'build/ziran-compile')

    def build(program, output, cache, **changes):
        source = directory / program if program in SOURCES else ROOT / program
        return subprocess.run(
            [str(compiler), 'build', str(source), '--target', 'web', '-o',
             str(directory / output / 'index')], text=True, timeout=300,
            env={**environment, 'XDG_CACHE_HOME': str(directory / cache), **changes},
            stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    def stops(program, cache, *reasons, **changes):
        result = build(program, 'stopped', cache, **changes)
        assert result.returncode, f'{program} was built although it must stop: {reasons}'
        for reason in reasons:
            assert reason in result.stderr, f'expected {reason!r} in: {result.stderr}'

    def works(program, output, cache, **changes):
        result = build(program, output, cache, **changes)
        assert result.returncode == 0, f'{program}: {result.stderr}'

    def release(fault, *reasons):
        """The check that stands before a release."""
        Registry.fault = fault
        result = subprocess.run([sys.executable, ROOT / 'scripts/check_web_engines.py'], text=True,
                                env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        assert bool(result.returncode) == bool(reasons), result.stdout
        assert all(reason in result.stdout for reason in reasons), result.stdout
        Registry.fault = None

    release(None)
    release('other', 'console.wasm.gz is not the recorded file')
    release('interrupted', 'not all published', 'view.mjs.gz')
    cutter = root / WEB / 'parts.ts'
    before = cutter.read_bytes()
    cutter.write_bytes(before + b'\n')
    release(None, 'older than their sources', 'tools/web/parts.ts has changed')
    cutter.write_bytes(before)

    # Every fault stops with its reason and leaves nothing that a later build uses.
    ways = ('ZIRAN_WEB_ENGINE=build', 'Emscripten')
    Registry.fault = 'other'
    stops('plain.lua', 'cache', 'is not the one this SDK expects', *ways)
    Registry.fault = 'interrupted'
    stops('plain.lua', 'cache', 'Cannot download the ZX web engine console', *ways)
    Registry.fault = None
    closed = {'ZIRAN_REGISTRY': 'http://127.0.0.1:9'}
    stops('plain.lua', 'cache', 'Cannot download the ZX web engine console', *ways, **closed)
    left = list((directory / 'cache/ziran/web-engines').glob('*'))
    assert not [file for file in left if file.name.startswith('download-')], left

    # Two first builds at the same time, then every program.
    with ThreadPoolExecutor(3) as pool:
        for job in [pool.submit(works, 'plain.lua', f'together{i}', 'cache') for i in range(2)]:
            job.result()
        jobs = [pool.submit(works, program, f'out{i}', 'cache')
                for i, program in enumerate(PROGRAMS)]
        # A preview gets the engine for any program.
        jobs += [pool.submit(works, program, f'preview{i}', 'cache', ZIRAN_WEB_PREVIEW='1')
                 for i, program in enumerate(PROGRAMS)]
        for job in jobs:
            job.result()
    for i, (program, text) in enumerate(PROGRAMS.items()):
        for page in (f'out{i}', f'preview{i}'):
            subprocess.run(['node', ROOT / 'tests/zx-image/web_engines.mjs',
                            directory / page, text], check=True, timeout=90,
                           env={**os.environ, 'CHROMIUM': os.environ.get('CHROMIUM')
                                or shutil.which('chromium')})

    # Later builds need no network. A damaged copy is replaced, or named.
    asked = len(Registry.requests)
    works('plain.lua', 'offline', 'cache', **closed)
    assert len(Registry.requests) == asked, 'a cached engine was downloaded again'
    hashes = json.loads(record.read_text(encoding='utf-8'))['engines']['console']
    cached = directory / 'cache/ziran/web-engines' / hashes['native-module.wasm']
    cached.write_bytes(cached.read_bytes()[:-1])
    stops('plain.lua', 'cache', 'Cannot download the ZX web engine console', **closed)
    works('plain.lua', 'repaired', 'cache')

    # An engine that does not match the sources is not used.
    file = root / WEB / 'natives.ts'
    file.write_text(file.read_text(encoding='utf-8') + '// changed\n', encoding='utf-8')
    stops('plain.lua', 'cache', 'were made before tools/web/natives.ts changed',
          'Emscripten compiler not found')
    record.unlink()
    stops('plain.lua', 'cache', 'no finished web engines', 'Emscripten compiler not found')
    server.shutdown()
    scratch.cleanup()
    print(f'PASS finished web engines: {len(PROGRAMS)} programs and their previews without '
          'Emscripten; wrong, interrupted, missing, damaged and outdated engines stop')


if __name__ == '__main__':
    main()
