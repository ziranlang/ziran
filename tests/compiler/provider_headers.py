#!/usr/bin/env python3
"""Real packaged service: locked public headers and provider cache invalidation."""
from decimal import Decimal
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='provider-headers-', dir=cache) as temporary:
        work = Path(temporary)
        project = work / 'project'
        provider = project / 'provider'
        provider.mkdir(parents=True)
        env = {key: value for key, value in os.environ.items()
               if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        env.update(XDG_CACHE_HOME=str(work / 'cache'), TMPDIR=str(work), MAKEFLAGS='-j1',
                   HARMONY_DESKTOP_RECOVERY='0')

        def run(*args, success=True):
            result = subprocess.run([str(arg) for arg in args], cwd=project, env=env,
                                    capture_output=True, text=True, timeout=180)
            if success and result.returncode:
                raise AssertionError(result.stdout + result.stderr)
            if not success:
                assert result.returncode, 'undeclared SDK headers unexpectedly available'
            return result.stdout + result.stderr

        revision = subprocess.check_output(
            ['git', '-C', str(ROOT / 'modules/host'), 'rev-parse', 'HEAD'], text=True).strip()
        def pin_host(commit):
            # The header revisions can have different transitive dependencies.
            # Resolve both from their pinned Git trees, including unpublished ones.
            sources = {}

            def include(name, revision):
                if name in sources:
                    return
                repo = ROOT / 'modules' / name.removeprefix('ziran/')
                sources[name] = os.path.relpath(repo, project)
                package = json.loads(run('git', '-C', repo, 'show', revision + ':zx-package.json'))
                for dep, pin in package.get('dependencies', {}).items():
                    include(dep, pin)

            include('ziran/host', commit)
            (project / 'ziran.toml').write_text(
                '[app]\nid = "header-probe"\nsource = "main.ts"\napi = 1\nsequence = 1\n'
                '[services]\npublic-header = "provider"\n'
                f'[dependencies]\n"ziran/host" = "{commit}"\n[sources]\n' + ''.join(
                    f'"{name}" = {json.dumps(path)}\n' for name, path in sources.items()))
            run(ROOT / 'build/ziran-compile', 'update')

        (project / 'main.ts').write_text(
            'import {valueService} from "ziran";\n'
            'const request=valueService("public-header");\n'
            'export function probe(){return request({});}\n')
        (provider / 'service.json').write_text(json.dumps({
            'prepare': 'header_probe_prepare', 'native': {'sources': ['provider.c']}}))
        source = provider / 'provider.c'
        source.write_text(
            '#include "ziran/host/services.h"\n'
            'static ZxValue answer(ZxRuntime *runtime, void *context, ZxValue args) {\n'
            ' (void)runtime; (void)context; (void)args; return zx_number(43);\n}\n'
            'void header_probe_prepare(ZxRuntime *runtime, void *platform) {\n'
            ' (void)platform; zx_register_value_service(runtime,"public-header",answer,0,0);\n}\n')
        pin_host(revision)
        lock = (project / 'ziran.lock').read_bytes()
        stamp = hashlib.sha256(b'modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n' + lock).hexdigest()
        snapshot = work / 'cache/ziran/projects' / hashlib.sha256(str(project).encode()).hexdigest() / 'packages' / stamp
        header = snapshot / 'ziran/host/services.h'
        assert header.is_file(), header

        def package(label):
            target = work / label
            run(ROOT / 'build/ziran-compile', 'package', 'main.ts', '-o', target)
            config = json.loads((target / 'launch.json').read_text())
            library = next(item['path'] for item in config['libraries'] if item['name'] == 'public-header')
            # --call writes JSON, and the host codec spells numbers in scientific
            # notation (43 is 4.3e1). Compare the exact number, not its spelling.
            reply = run(target / 'ziran-run', '--call', 'probe', '[]', '--config',
                        target / 'launch.json', target / 'main.zx')
            assert json.loads(reply, parse_float=Decimal) == 43, reply
            return library

        first = package('first')
        assert package('unchanged') == first, 'unchanged locked headers missed provider cache'
        # The header reader reuses a 64 KiB chunk. Check two full chunks,
        # an empty neighbor, and a same-size edit beyond the first block.
        local = provider / 'local.h'
        local.write_bytes(b' ' * 131072)
        (provider / 'empty.h').touch()
        padded = package('padded')
        assert padded != first
        stamp_ns = local.stat().st_mtime_ns
        local.write_bytes(b' ' * 131071 + b'\n')
        os.utime(local, ns=(stamp_ns, stamp_ns))
        assert package('last-byte') != padded, 'missed the final byte of a local header'
        local.write_bytes(b' ' * 131072 + b'\n')
        assert package('partial-tail') != padded, 'missed a partial final chunk'
        local.unlink()
        (provider / 'empty.h').unlink()
        assert package('restored') == first
        original = header.read_bytes()
        header.write_bytes(original + b'\n/* synthetic integrity probe */\n')
        failure = run(ROOT / 'build/ziran-compile', 'package', 'main.ts', '-o', work / 'tampered', success=False)
        assert 'SHA-256 mismatch' in failure, failure
        header.write_bytes(original)
        history = subprocess.check_output(
            ['git', '-C', str(ROOT / 'modules/host'), 'log', '--format=%H', '--', 'services.h'],
            text=True).splitlines()
        previous = next(commit for commit in history if subprocess.check_output(
            ['git', '-C', str(ROOT / 'modules/host'), 'show', commit + ':services.h']) != original
            and b'zx_register_value_service' in subprocess.check_output(
                ['git', '-C', str(ROOT / 'modules/host'), 'show', commit + ':services.h']))
        pin_host(previous)
        assert package('changed-header') != first, 'new locked public headers reused a stale provider'
        source.write_text(source.read_text().replace('ziran/host/services.h', 'ziran/files/workspace.h'))
        failure = run(ROOT / 'build/ziran-compile', 'package', 'main.ts', '-o', work / 'undeclared', success=False)
        assert 'ziran/files/workspace.h' in failure and 'No such file' in failure, failure
    print('PASS locked public header lookup, packaged runtime, cache hit/invalidation; no undeclared SDK header fallback')


if __name__ == '__main__':
    main()
