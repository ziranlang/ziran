#!/usr/bin/env python3
"""Publish Linux desktop metadata without replacing a customized launcher."""
from hashlib import sha256
from pathlib import Path
import re
import shlex
import subprocess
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


def check_id(name):
    if not re.fullmatch('[a-z][a-z0-9-]{0,62}', name):
        raise ValueError('invalid desktop application ID')


def install(manifest):
    info = tomllib.loads(manifest.read_text())
    name = info['app']['id']
    check_id(name)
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


def legacy_sdl(name):
    """Opt in an audited, pre-ZX SDL launcher. Never replace its executable."""
    check_id(name)
    entry = DATA / f'applications/{name}.desktop'
    binary = Path.home() / '.local/bin' / name
    if entry.is_symlink() or not entry.is_file() or not binary.is_file():
        raise ValueError(f'missing legacy installation: {name}')
    text = entry.read_text()
    section = text.split('\n[', 1)[0]
    if not section.startswith('[Desktop Entry]\n') or 'X-Kryon-Installed=true' not in section.splitlines():
        raise ValueError(f'unmanaged launcher: {entry}')
    command, = re.findall(r'(?m)^Exec=(.+)$', section)
    icon, = re.findall(r'(?m)^Icon=(.+)$', section)
    artwork = Path(icon)
    if not artwork.is_absolute():
        if not re.fullmatch(r'[a-zA-Z0-9_.-]+', icon):
            raise ValueError('invalid icon name')
        artwork = DATA / f'icons/hicolor/512x512/apps/{icon}.png'
    if not artwork.is_file():
        raise ValueError(f'missing artwork: {artwork}')
    directory = Path.home() / '.local/libexec/ziran-sdl-icon'
    args = shlex.split(command)
    if len(args) == 3 and Path(args[0]).parent == directory and re.fullmatch('[0-9a-f]{64}', Path(args[0]).name):
        args = args[2:]
    if args != [str(binary)]:
        raise ValueError(f'preserving customized command: {command}')
    source = SDK / 'build/ziran-sdl-icon'
    digest = sha256(source.read_bytes()).hexdigest()
    helper = directory / digest
    if not helper.exists():
        subprocess.run(['install', '-Dm755', source, helper], check=True)
    if helper.is_symlink() or sha256(helper.read_bytes()).hexdigest() != digest:
        raise ValueError(f'invalid icon helper: {helper}')
    paths = [str(path) for path in (helper, artwork, binary)]
    if any(re.search(r'["`$%\\\r\n]', path) for path in paths):
        raise ValueError('unsupported desktop path')
    new = ' '.join(f'"{path}"' for path in paths)
    text = re.sub(r'(?m)^Exec=.+$', lambda _: 'Exec=' + new, text, count=1)
    launcher(entry, text, icon, name)


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--legacy-sdl':
        legacy_sdl(sys.argv[2])
    elif sys.argv[1:] == ['--mascot']:
        mascot()
    else:
        install(Path(sys.argv[1]))
