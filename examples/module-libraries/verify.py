#!/usr/bin/env python3
"""Verify available SDK operation examples through the same Linux ZX runner."""
import argparse
from contextlib import nullcontext
import fcntl
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import time
# Local generator inserts the Python example helpers after loading itself.
import generate as examples
sys.path.insert(0, str(examples.HERE.parent / 'python-libs'))
from run_support import execute


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', action='append')
    parser.add_argument('--spec', help='Limit verification to an operation group, e.g. core')
    parser.add_argument('--language', action='append', choices=examples.LANGS)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    output = args.output or Path(tempfile.mkdtemp(prefix='zx-sdk-examples-'))
    output.mkdir(parents=True, exist_ok=True)
    if output.resolve().is_relative_to(examples.ROOT):
        parser.error('Evidence belongs outside the checkout')
    specs = examples.specs(args.spec)
    hosted = examples.hosted_entries()
    fixtures = {}
    for path in examples.HERE.glob('specs_*.py'):
        spec = importlib.util.spec_from_file_location(path.stem, path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        fixtures.update(getattr(module, 'FIXTURES', {}))
    entries = [entry for entry in examples.inventory() if entry['module'] in specs and (not args.module or entry['module'] in args.module)]
    results = []
    # Helpers share this bounded verification lane, avoiding concurrent heavy links.
    with (Path(tempfile.gettempdir()) / 'ziran-sdk-example-tests.lock').open('w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        prepared = {}
        if any(entry['module'] == 'embedded-app/embedded' for entry in entries):
            guest = examples.HERE / 'embedded-guest.tsx'
            image = output.resolve() / 'embedded-guest.zx'
            command = [str(examples.ROOT / 'ziran'), 'build', str(guest), '--target', 'zx', '-o', str(image)]
            code = execute(command, output / 'embedded-guest.build.log', examples.ROOT, dict(os.environ))
            if code:
                raise SystemExit('Embedded fixture build failed; see ' + str(output / 'embedded-guest.build.log'))
            prepared = dict(source=str(guest.relative_to(examples.ROOT)), image_sha256=digest(image),
                            compiler_sha256=digest(examples.ROOT / 'build/ziran-compile'))
        for entry in entries:
            module = entry['module']
            folder = examples.HERE / 'entries' / re.sub(r'[^a-zA-Z0-9_]', '_', module)
            for lang in args.language or examples.LANGS:
                async_inputs = (examples.HERE / 'async-values.c',) if any(source.startswith('then_equal(') for source, _ in specs[module]) else ()
                source = folder / examples.FILES[lang]
                runner_entry = folder / ('host-' + lang + '.ts') if module in hosted else source
                log = output / (module.replace('/', '_') + '.' + lang + '.log')
                env = dict(os.environ)
                for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
                    env.pop(key, None)
                env['HARMONY_DESKTOP_RECOVERY'] = '0'
                # The private X server has its own local input method, not the
                # owner's IBus connection from their visible desktop.
                env['XMODIFIERS'] = '@im=none'
                cell_root = output / 'runs' / module.replace('/', '_') / lang
                cell_root.mkdir(parents=True, exist_ok=True)
                env['ZX_EXAMPLE_ROOT'] = str(cell_root)
                env['XDG_DATA_HOME'] = str(cell_root / 'data')
                env['XDG_CONFIG_HOME'] = str(cell_root / 'config')
                env['XDG_STATE_HOME'] = str(cell_root / 'state')
                env['ZX_EXAMPLE_TOKEN'] = 'ZX environment example'
                env['ZX_EXAMPLE_EMPTY'] = ''
                env['ZX_EXAMPLE_TONE'] = str(examples.HERE / 'fixtures/runtime-tone.wav')
                if module == 'embedded-app/embedded':
                    env['ZX_EXAMPLE_EMBEDDED'] = str(image)
                if module == 'place/place':
                    env['TZ'] = 'Europe/London'
                if module == 'migrate/migrate':
                    previous = Path(env['XDG_DATA_HOME']) / 'sdk-prior-example'
                    previous.mkdir(parents=True, exist_ok=True)
                    (previous / 'utf8.txt').write_text('ZX previous: café\n')
                    (previous / 'latin1.txt').write_bytes(b'caf\xe9')
                if module.startswith('namespace/') or module == 'desktop/desktop':
                    namespace_root = cell_root / 'namespace-root'
                    namespace_root.mkdir(parents=True, exist_ok=True)
                    env['ZX_NAMESPACE_ROOT'] = str(namespace_root)
                if module == 'image-folders/image-folders':
                    album = (cell_root / 'image-folder').resolve()
                    (album / 'Album').mkdir(parents=True, exist_ok=True)
                    for name in ('qr.png', 'Album/qr.png', '.hidden.png'):
                        shutil.copyfile(examples.HERE / 'fixtures/qr.png', album / name)
                    (album / 'ignored.txt').write_text('not an image\n')
                    env['ZX_EXAMPLE_IMAGE_FOLDER'] = str(album)
                command = [str(examples.ROOT / 'tools/private-display'), str(examples.ROOT / 'ziran'), 'run', str(runner_entry)]
                started = time.monotonic()
                peer = nullcontext()
                if module == 'websocket/websocket':
                    peer_spec = importlib.util.spec_from_file_location('websocket_peer', examples.HERE / 'websocket-peer.py')
                    peer_module = importlib.util.module_from_spec(peer_spec)
                    peer_spec.loader.exec_module(peer_module)
                    peer = peer_module.websocket_peer(env)
                with peer:
                    code = execute(command, log, examples.ROOT, env)
                with log.open('rb') as stream:
                    stream.seek(max(0, log.stat().st_size - 3000))
                    tail = stream.read().decode(errors='replace')
                status = 'passed' if code == 0 and f'PASS {module} -> modules/{entry["source"]}' in tail else 'failed'
                results.append(dict(module=module, language=lang, status=status, exit_code=code,
                                    source=str(source.relative_to(examples.ROOT)), source_sha256=digest(source),
                                    runner_entry=str(runner_entry.relative_to(examples.ROOT)),
                                    module_sha256=digest(examples.ROOT / 'modules' / entry['source']),
                                    inputs={str(path.relative_to(examples.ROOT)): digest(path) for path in (source, runner_entry, folder / 'binding.c', folder / 'java.bindings', examples.HERE.parent / 'python-libs/values.c', *async_inputs, *((examples.HERE / 'ui-host.tsx',) if module in hosted else ()), *(examples.ROOT / name for name in fixtures.get(module, [])))},
                                    compiler_sha256=digest(examples.ROOT / 'build/ziran-compile'),
                                    runner_sha256=digest(examples.ROOT / 'build/ziran-run'),
                                    prepared_fixture=prepared if module == 'embedded-app/embedded' else {},
                                    seconds=round(time.monotonic() - started, 3), log=str(log),
                                    diagnostic=tail if status != 'passed' else ''))
                print(module, lang, status, flush=True)
                (output / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
    print('Evidence:', output)
    return int(not results or any(row['status'] != 'passed' for row in results))


if __name__ == '__main__':
    raise SystemExit(main())
