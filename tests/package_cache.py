#!/usr/bin/env python3
"""Isolated package retention and offline ZX rebuild using an existing driver."""
import fcntl
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

SDK = Path(__file__).resolve().parents[1]


def digest(data):
    return sha256(data).hexdigest()


with tempfile.TemporaryDirectory() as temp:
    home = Path(temp).resolve()
    app = home / 'app'
    modules = app / 'modules/test'
    modules.mkdir(parents=True)
    cache = home / 'cache/ziran'
    env = dict(os.environ, HOME=str(home), XDG_CACHE_HOME=str(cache.parent),
               ZIRAN_ROOT=str(SDK), PATH='/nonexistent')

    def run(*args, fail=False):
        result = subprocess.run(args, cwd=app, env=env, text=True, capture_output=True, timeout=15)
        assert (result.returncode != 0) == fail, (args, result.stderr, result.stdout)
        return result.stdout

    def build(source, output, fail=False):
        run(SDK / 'build/ziran-compile', 'build', source, '-o', output, fail=fail)

    source = app / 'value.ts'
    source.write_text('export function value(): number { return 42; }\n')
    image = modules / 'dep.zx'
    build(source, image)
    source.unlink()
    (app / 'main.ts').write_text('import {value} from "test/dep/value";\n'
                                 'export function main() { return value(); }\n')
    (app / 'ziran.toml').write_text('[dependencies]\n"test/dep"="latest"\n')
    entries = {'value': {'file': 'value.zx'}}
    manifest = json.dumps({'entries': entries}).encode()
    lock = json.dumps({'format': 3, 'dependencies': {'test/dep': 'latest'}, 'packages': {
        'test/dep': {'commit': '1' * 40, 'entries': entries, 'manifest_sha256': digest(manifest),
                     'files': {'value.zx': digest(image.read_bytes())}}}}).encode()
    (app / 'ziran.lock').write_bytes(lock)
    stamp = digest(b'modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n' + lock)
    marker = app / 'modules/.ziran-installed'
    marker.write_text(stamp)
    project = cache / 'projects' / digest(os.fsencode(app))
    packages = project / 'packages'
    metadata = packages / stamp / 'test/dep/manifest.json'
    metadata.parent.mkdir(parents=True)
    metadata.write_bytes(manifest)
    output = app / 'main.zx'
    build('main.ts', output)
    before = output.read_bytes()
    output.unlink()
    metadata.unlink()
    build('main.ts', output, fail=True)
    metadata.write_bytes(manifest)

    def old(name, age):
        folder = packages / name
        folder.mkdir()
        data = folder / 'data'
        data.write_bytes(b'x' * 4096)
        for path in (data, folder):
            os.utime(path, (age, age))
        return folder

    first, second, pinned, recent, unsafe = [old(str(n) * 64, n) for n in range(1, 6)]
    os.utime(recent / 'data')
    (unsafe / 'link').symlink_to(metadata)
    os.utime(unsafe, (1, 1))
    staging = old('download.abcd12', 1)
    for path in [metadata, *metadata.parents]:
        os.utime(path, (1, 1))
        if path == packages / stamp:
            break
    unit = (first / 'data').stat().st_blocks * 512
    managed = project / 'compiler/sample'
    managed.parent.mkdir(exist_ok=True)
    managed.write_bytes(b'covered')
    (managed.parent / '.hidden').write_bytes(b'unmanaged')
    tool = [sys.executable, SDK / 'tools/package-cache.py']
    inventory = json.loads(run(*tool))
    assert inventory['policy_bytes']['covered'] >= managed.stat().st_blocks * 512
    assert inventory['policy_bytes']['unmanaged'] > 0
    assert inventory['policy_bytes']['protected'] >= 7 * unit
    assert inventory['largest_package_projects'][project.name] == inventory['category_bytes']['packages']
    plan = [*tool, '--project', app, '--budget', '0', '--keep', pinned.name]
    preview = json.loads(run(*plan, '--max-snapshots', '1'))
    assert preview['selected'] == [{'stamp': first.name, 'bytes': unit}] and first.exists()
    assert not json.loads(run(*plan, '--max-bytes', str(unit - 1)))['selected']
    assert preview['policy_bytes']['eligible'] == 2 * unit
    with (cache / '.retention.lock').open() as lease:
        fcntl.flock(lease, fcntl.LOCK_SH)
        run(*plan, '--apply', fail=True)
    directory = os.open(app, os.O_DIRECTORY)
    try:
        fcntl.flock(directory, fcntl.LOCK_SH)
        run(*plan, '--apply', fail=True)
    finally:
        os.close(directory)
    marker.write_text(first.name)
    run(*plan, '--apply', fail=True)
    marker.write_text(stamp)
    metadata.parents[2].rename(packages / 'missing')
    run(*plan, '--apply', fail=True)
    (packages / 'missing').rename(packages / stamp)
    assert first.exists()
    applied = json.loads(run(*plan, '--apply', '--max-bytes', str(unit)))
    assert applied['selected'] == preview['selected'] and not first.exists() and second.exists()
    assert not json.loads(run(*plan, '--apply', '--budget', str(applied['remaining_package_bytes'])))['selected']
    assert json.loads(run(*plan, '--apply'))['selected_bytes'] == unit and not second.exists()
    assert all(path.exists() for path in (pinned, recent, unsafe, staging, metadata, managed))
    build('main.ts', output)
    assert output.read_bytes() == before
    print('Preview, busy lease, stale stamp, limits, pins, offline rebuild passed', len(before), 'ZX bytes')
