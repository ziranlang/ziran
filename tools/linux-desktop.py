#!/usr/bin/env python3
"""Publish Linux desktop metadata without replacing a customized launcher."""
from hashlib import sha256
from pathlib import Path
import re
import shlex
import sys
import tomllib


SDK = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SDK / 'tools'))
from desktop import DATA, icons, launcher, publish, mascot as publish_mascot

MASCOT = SDK / 'site/assets/logo-capybara.png'


def mascot():
    publish_mascot(MASCOT)
    path = DATA / 'applications/org.ziran_lang.zx.desktop'
    legacy = DATA / 'ziran/bootstrap/build/bin/zx'
    if path.is_file() and not path.is_symlink() and not legacy.exists():
        text = path.read_text()
        if f'Exec={legacy} %f' in text.splitlines():
            runner = str(SDK / 'ziran').replace('%', '%%').replace('"', r'\"')
            text = text.replace(f'Exec={legacy} %f',
                                f'Exec=env ZIRAN_DESKTOP_ID=org.ziran_lang.zx "{runner}" run %f', 1)
            text = text.replace(f'TryExec={legacy}', f'TryExec={SDK / "ziran"}', 1)
            launcher(path, text, 'org.ziran_lang.zx', 'org.ziran_lang.zx')


def install(manifest):
    info = tomllib.loads(manifest.read_text())
    name = info['app']['id']
    if not re.fullmatch('[a-z][a-z0-9-]{0,62}', name):
        raise ValueError('invalid desktop application ID')
    package = info.get('package', {})
    source = manifest.parent / package.get('icon', 'assets/icon.png')
    if not source.resolve().is_relative_to(manifest.parent.resolve()):
        raise ValueError('icon must be inside the application directory')
    if not source.exists() and 'icon' not in package:
        installed = DATA / f'icons/hicolor/512x512/apps/{name}.png'
        source = MASCOT
        if installed.is_file():
            # Preserve custom artwork but retire the old generic ZX icon.
            digest = sha256(installed.read_bytes()).hexdigest()
            if digest != 'ca3e549a08515bc6eaf3697dfe5a21b298a09a2bf9fac08de1c69328aa6b48c9':
                source = installed
    apps = DATA / 'applications'
    runner = str(SDK / 'tools/open-app')
    matches = []
    for path in apps.glob('*.desktop'):
        if path.is_symlink() or not path.is_file():
            continue
        text = path.read_text(errors='replace')
        command = re.search(r'(?m)^Exec=(.*)$', text)
        if not command:
            continue
        try:
            args = shlex.split(command[1])
        except ValueError:
            continue
        if args != [runner, name]:
            wrapper = Path.home() / '.local/bin' / name
            if path.stem != name or args[:1] != [str(wrapper)] or not wrapper.is_file():
                continue
            with wrapper.open('rb') as stream:
                if f'export ZIRAN_INSTALLED_APP={name}'.encode() not in stream.read(4096).splitlines():
                    continue
        matches.append((path, text))
    if not matches:
        title = package.get('name', name.replace('-', ' ').title()).splitlines()[0]
        path = apps / f'org.ziran_lang.{name}.desktop'
        if path.exists() or path.is_symlink():
            raise ValueError(f'unrelated desktop file exists: {path}')
        command = runner.replace('%', '%%').replace('"', r'\"')
        text = (f'[Desktop Entry]\nType=Application\nName={title}\n'
                f'Exec="{command}" {name}\nTerminal=false\nCategories=Utility;\n')
        matches.append((path, text))
    icons(source, name)
    for path, text in matches:
        launcher(path, text, name, name)


if __name__ == '__main__':
    if sys.argv[1:] == ['--mascot']:
        mascot()
    else:
        install(Path(sys.argv[1]))
