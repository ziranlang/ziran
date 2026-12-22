#!/usr/bin/env python3
"""Build/run real images: edition metadata and pre-load connector omission."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import shutil
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import zxpm

SDK = Path(__file__).resolve().parents[3]


def run(*args, env, cwd):
    return subprocess.check_output([str(SDK / 'ziran'), *args], env=env,
                                   cwd=cwd, text=True)


with tempfile.TemporaryDirectory(prefix='ziran-distribution-') as directory:
    root = Path(directory)
    connector = root / 'connector'
    connector.mkdir()
    (connector / 'enabled.ts').write_text('export function value(): string { return "WALT_CONNECTOR_SENTINEL"; }')
    (connector / 'disabled.ts').write_text('export function value(): string { return "excluded"; }')
    (connector / 'zx-package.json').write_text(json.dumps({
        'format': 1, 'name': 'test/connector', 'entries': {'funding': {
            'source': 'enabled.ts', 'capability': 'waltPay',
            'excludedSource': 'disabled.ts'}, 'disabled': {'source': 'disabled.ts'}}}))
    (root / 'ziran.toml').write_text('[app]\nsource="main.ts"\n[dependencies]\n"test/connector"="latest"\n"ziran/host"="latest"\n')
    # Link ziran/host and every SDK module it depends on, recording each
    # one's declared dependencies as its manifest states them.
    linked, pending = {}, ['ziran/host']
    while pending:
        name = pending.pop()
        if name in linked:
            continue
        manifest = json.loads((SDK / 'modules' / name.split('/', 1)[1] / 'zx-package.json').read_text())
        linked[name] = manifest.get('dependencies', {})
        pending.extend(linked[name])
    (root / 'ziran.local.toml').write_text('[links]\n"test/connector"=' + json.dumps(str(connector)) + '\n' + ''.join(
        f'"{name}"=' + json.dumps(str(SDK / 'modules' / name.split('/', 1)[1])) + '\n' for name in sorted(linked)))
    (root / 'ziran.lock').write_text(json.dumps({'format': 3, 'dependencies': {'test/connector':'latest','ziran/host':'latest'}, 'packages': {
        'test/connector': {'local': True, 'dependencies': {}},
        **{name: {'local': True, 'dependencies': deps} for name, deps in sorted(linked.items())}}, 'imports': {}}))
    (root / 'modules').mkdir()
    stamp = hashlib.sha256(b'modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n' + (root / 'ziran.lock').read_bytes()).hexdigest()
    (root / 'modules/.ziran-installed').write_text(stamp)
    (root / 'main.ts').write_text('import {print} from "ziran"; import {value} from "test/connector/funding";\nimport {service} from "ziran/host/host";\nexport function main() { print(value()); print(service("distribution")("state")); }\n')
    for edition, requested in [('unknown', '1'), ('fdroid', '1'), ('gplay', '1'), ('direct', '0'), ('direct', '1')]:
        env = dict(os.environ, ZIRAN_DISTRIBUTION=edition, ZIRAN_WALT_PAY=requested)
        enabled = edition == 'direct' and requested == '1'
        image = root / 'main.zx'
        run('build', 'main.ts', '--target', 'zx01', '-o', str(image), env=env, cwd=root)
        data = run('inspect', str(image), '--graph', env=env, cwd=root)
        assert ('WALT_CONNECTOR_SENTINEL' in data) == enabled
        assert ('enabled.ts' in data) == enabled
        # Runtime environment cannot turn an excluded image into an eligible one.
        output = run('run', str(image), env=dict(env, ZIRAN_DISTRIBUTION='direct', ZIRAN_WALT_PAY='1'), cwd=root)
        lines = output.strip().splitlines()
        assert lines[0] == ('WALT_CONNECTOR_SENTINEL' if enabled else 'excluded'), output
        assert json.loads(lines[1]) == dict(version=1, edition=edition, waltPay=enabled), output
        print(edition, requested, 'image omission + immutable native service passed')
    # Native compilation must link the Host service registry once, even when
    # both the native descriptor and service collection require that registry.
    native = root / 'main-native'
    run('build', 'main.ts', '--target', 'native', '-o', str(native), env=env, cwd=root)
    lines = subprocess.check_output([str(native)], cwd=root, env=env, text=True).strip().splitlines()
    assert lines[0] == 'WALT_CONNECTOR_SENTINEL', lines
    assert json.loads(lines[1]) == dict(version=1, edition='direct', waltPay=True), lines
    print('Native Host registry links once and preserves distribution state')
    # Missing edition and invalid build flags fail closed.
    env = dict(os.environ, ZIRAN_WALT_PAY='0')
    env.pop('ZIRAN_DISTRIBUTION', None)
    run('build', 'main.ts', '-o', str(root / 'unknown.zx'), env=env, cwd=root)
    # An unknown edition says nothing, so the image carries no descriptor;
    # the service still reports unknown (checked in the loop above).
    assert b'vnd.ziran.distribution' not in (root / 'unknown.zx').read_bytes()
    for flags in ({'ZIRAN_DISTRIBUTION':'other'}, {'ZIRAN_DISTRIBUTION':'direct','ZIRAN_WALT_PAY':'yes'}):
        result = subprocess.run([str(SDK / 'ziran'), 'build', 'main.ts', '-o', str(root / 'bad.zx')], cwd=root, env=dict(env, **flags), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        assert result.returncode != 0

    # Exercise installed source and binary records too, with no local link
    # supplying metadata behind the lock's back.
    lock = json.loads((root / 'ziran.lock').read_text())
    fixture_commit = '1' * 40
    source_record = dict(source='connector', commit=fixture_commit,
                         entries=json.loads((connector / 'zx-package.json').read_text())['entries'],
                         manifest_sha256=hashlib.sha256((connector / 'zx-package.json').read_bytes()).hexdigest(),
                         files={name:hashlib.sha256((connector / name).read_bytes()).hexdigest() for name in ('enabled.ts','disabled.ts')})
    binary = root / 'modules/test/connector'
    binary.mkdir(parents=True)
    env = dict(os.environ, ZIRAN_DISTRIBUTION='direct', ZIRAN_WALT_PAY='1')
    # Compile library entries without app-level package validation.
    for name in ('enabled','disabled'):
        run('build', str(connector / (name + '.ts')), '--target', 'zx01', '-o', str(binary / (name + '.zx')), env=env, cwd=root)
    # Only the fixture is installed; the SDK packages stay linked as above.
    (root / 'ziran.local.toml').write_text('[links]\n' + ''.join(
        f'"{name}"=' + json.dumps(str(SDK / 'modules' / name.split('/', 1)[1])) + '\n' for name in sorted(linked)))
    entries = {'funding':dict(file='enabled.zx',capability='waltPay',excludedFile='disabled.zx')}
    (binary / 'manifest.json').write_text(json.dumps(dict(entries=entries)))
    binary_record = dict(commit=fixture_commit, entries=entries, manifest_sha256=hashlib.sha256((binary / 'manifest.json').read_bytes()).hexdigest(),
                         files={name:hashlib.sha256((binary / name).read_bytes()).hexdigest() for name in ('enabled.zx','disabled.zx')})
    for kind, record in [('source', source_record), ('binary', binary_record)]:
        lock['packages']['test/connector'] = record
        (root / 'ziran.lock').write_text(json.dumps(lock))
        stamp = hashlib.sha256(b'modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n' + (root / 'ziran.lock').read_bytes()).hexdigest()
        (root / 'modules/.ziran-installed').write_text(stamp)
        cache = Path(os.environ.get('XDG_CACHE_HOME', str(Path.home() / '.cache'))) / 'ziran/projects' / hashlib.sha256(os.fsencode(root.resolve())).hexdigest() / 'packages' / stamp
        shutil.copytree(connector if kind == 'source' else binary, cache / 'test/connector')
        for edition in ('fdroid','direct'):
            env = dict(os.environ, ZIRAN_DISTRIBUTION=edition,ZIRAN_WALT_PAY='1')
            run('build','main.ts','-o',str(image),env=env,cwd=root)
            graph = run('inspect',str(image),'--graph',env=env,cwd=root)
            assert ('WALT_CONNECTOR_SENTINEL' in graph) == (edition == 'direct')
            print(kind,edition,'locked entry omission passed')
    own = dict(name='test/app', entries={'funding':dict(source='connector/enabled.ts',capability='waltPay',excludedSource='connector/disabled.ts')})
    (root / 'zx-package.json').write_text(json.dumps(own))
    (root / 'main.ts').write_text((root / 'main.ts').read_text().replace('test/connector/funding','test/app/funding'))
    for edition in ('fdroid','direct'):
        env = dict(os.environ,ZIRAN_DISTRIBUTION=edition,ZIRAN_WALT_PAY='1')
        run('build','main.ts','-o',str(image),env=env,cwd=root)
        graph = run('inspect',str(image),'--graph',env=env,cwd=root)
        assert ('WALT_CONNECTOR_SENTINEL' in graph) == (edition == 'direct')
        print('self package',edition,'entry omission passed')
    if os.environ.get('ZIRAN_DISTRIBUTION_TEST_WEB'):
        run('build','main.ts','--target','web','-o','/tmp/breeze-distribution-web/index',
            env=dict(os.environ,ZIRAN_DISTRIBUTION='fdroid',ZIRAN_WALT_PAY='1'),cwd=root)
        print('WebZX distribution host built at /tmp/breeze-distribution-web')
    # Stage real public entry images; no network or publication is performed.
    subprocess.run(['git', 'init', '-q', str(connector)], check=True)
    subprocess.run(['git', '-C', str(connector), 'add', '.'], check=True)
    subprocess.run(['git', '-C', str(connector), '-c', 'user.name=Fixture',
                    '-c', 'user.email=fixture@example.invalid', 'commit', '-qm', 'fixture'], check=True)
    publication = root / 'publication'
    subprocess.run([sys.executable, str(SDK / 'tools/packages/zxpm.py'), 'build',
                    '--root', str(connector), '--ziran', str(SDK / 'ziran'),
                    '--out', str(publication)], cwd=root, env=env, check=True)
    staged = json.loads((publication / 'manifest.json').read_text())
    entry = staged['entries']['funding']
    assert entry['capability'] == 'waltPay'
    assert entry['excludedSource'] == 'disabled.ts'
    assert entry['excludedFile'] == staged['entries']['disabled']['file']
    locked = zxpm.lock_record(staged, {})['entries']['funding']
    assert locked['capability'] == 'waltPay' and locked['excludedFile'] == entry['excludedFile']
    print('Real staged publication and binary lock retain exclusion policy')
print('Distribution contract passed')
