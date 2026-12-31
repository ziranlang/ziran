#!/usr/bin/env python3
"""Check the native website writer, including handoff to the script bundler."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV


def files(folder):
    return {p.relative_to(folder).as_posix(): p.read_bytes()
            for p in folder.rglob('*') if p.is_file()}


def check(work):
    src, out, ref = work / 'source', work / 'native', work / 'reference'
    (src / 'data').mkdir(parents=True)
    home = src / 'home.html'
    style = src / 'data/café.css'
    style.write_text('body { color: teal }')
    (src / 'page.html').write_text('<p>Second page</p>')
    page = '<link rel="stylesheet" href="data/café.css"><a href="page.html">First</a>'
    home.write_text(page)
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    env.update(XDG_CACHE_HOME=str(work / 'cache'))
    trace = work / 'trace'

    def build(source=home, folder=out, stem='start', *, offline=True, error=None, **flags):
        args = [COMPILER, 'build', source, '--target', 'web', '-o', folder / stem]
        if offline:
            args = [shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                    '-o', trace, *args]
            flags.update(PATH='', HOME=str(work))
        else:
            flags.update(ZIRAN_WEB_ENGINE='build')
        result = subprocess.run(args, env=dict(env, **flags), capture_output=True)
        if offline:
            lines = trace.read_text().splitlines()
            assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        if error:
            assert result.returncode and error in result.stderr, result.stderr
        else:
            assert not result.returncode, result.stderr
        return files(folder)

    initial = build()
    assert initial == build(folder=ref, offline=False)
    assert set(initial) == {'home.html', 'start.html', 'data/café.css', 'page.html'}, initial.keys()
    assert initial['home.html'] == initial['start.html']
    image = work / 'site.zx'
    subprocess.run([COMPILER, 'build', home, '-o', image], env=env, check=True)
    assert build(image, work / 'image') == initial
    assert build(error=b'WebAssembly AOT', ZIRAN_WEB_AOT='1') == initial
    assert build(stem='page', error=b'collides') == initial
    # An existing identical file may be shared. Leave it alone on removal.
    shared = work / 'shared'
    shared.mkdir()
    (shared / 'page.html').write_bytes(initial['page.html'])
    assert build(folder=shared) == initial
    (out / 'page.html').write_text('local edit')
    home.write_text(page.replace('First', 'Changed'))
    before = files(out)
    assert build(error=b'unrelated file') == before
    home.write_text('<p>Changed</p>')
    assert build()['page.html'] == b'local edit'
    assert build(folder=shared)['page.html'] == initial['page.html']
    assert not (out / 'data/café.css').exists()
    # Both builders must recognize each other's ownership records.
    home.write_text('<p>Script</p><script>console.log(42)</script>')
    assert '_zx/runtime.js' in build(offline=False)
    home.write_text('<p>Static again</p>')
    assert set(build()) == {'home.html', 'start.html', 'page.html'}
    home.write_text(page)
    for leaf in (False, True):
        folder = work / ('leaf' if leaf else 'parent')
        folder.mkdir()
        if leaf:
            (folder / 'data').mkdir()
            (folder / 'data/café.css').symlink_to(style)
        else:
            (folder / 'data').symlink_to(src / 'data')
        build(folder=folder, error=b'Conflicting website path')
        assert not (folder / 'start.html').exists()
    packs = work / 'packs'
    site = work / 'scripted'
    settings = {'ZIRAN_WEB_STOCK': str(packs)}
    for script in ['console.log("classic", 21)', 'console.log("classic", Math.sqrt(441))']:
        (src / 'module.js').write_text('console.log("module", 42);')
        scripted = page + f'<script>{script}</script><script type="module" src="module.js"></script>'
        home.write_text(scripted)
        original = build(folder=ref, offline=False, ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
        assert build(folder=site, **settings) == original
        assert len([k for k in original if k.startswith('_zx/')]) == 3
        subprocess.run(['node', BROWSER, site / 'start.html', 'classic 21'], check=True)
        home.write_text(scripted.replace('First', 'Edited'))
        style.write_text('body { color: navy }')
        edited = build(folder=site, **settings)
        assert edited == build(folder=ref, offline=False)
        assert edited['_zx/runtime.js'] == original['_zx/runtime.js']
        subprocess.run(['node', BROWSER, site / 'start.html', 'module 42'], check=True)
        subprocess.run([COMPILER, 'build', home, '-o', image], env=env, check=True)
        assert build(image, work / 'from-image', **settings) == edited
        (src / 'module.js').write_text('console.log("module", 73);')
        assert build(folder=site, error=b'missing web SDK pack', **settings) == edited
    assert len(list(packs.glob('website-*.pack'))) == 2
    for pack in packs.glob('website-*.pack'):
        pack.write_bytes(pack.read_bytes()[:-1])
    assert build(image, work / 'from-image', error=b'checksum mismatch', **settings) == edited
    # One reusable shell handles different code, script IDs and bindings.
    runtime = {'ZIRAN_WEB_DOCUMENT': 'runtime'}
    reusable = work / 'reusable'
    expected = build(folder=ref, offline=False, ZIRAN_WEB_PREPARE_PROVIDER=str(packs), **runtime)
    assert build(folder=reusable, **settings, **runtime) == expected
    subprocess.run(['node', BROWSER, reusable / 'start.html', 'module 73'], check=True)
    home.write_text('<script>var value=20;</script><script>console.log("answer", value + 22);</script>')
    changed = build(folder=reusable, **settings, **runtime)
    assert changed == build(folder=ref, offline=False, **runtime)
    assert changed['_zx/runtime.js'] != expected['_zx/runtime.js']
    subprocess.run(['node', BROWSER, reusable / 'start.html', 'answer 42'], check=True)
    assert build(image, work / 'runtime-image', **settings, **runtime) == build(image, work / 'image-ref', offline=False, **runtime)
    print('PASS offline website runtime through module, binding, script and image edits')
    print('PASS offline classic and module scripts, numeric reader, asset edits, stale and damaged packs')
    print('PASS offline static site, image, renamed entry, shared files, conflicts and script transitions')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='zx-static-site-') as temporary:
        check(Path(temporary))
