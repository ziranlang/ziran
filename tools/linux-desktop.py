#!/usr/bin/env python3
"""Publish Linux desktop metadata without replacing a customized launcher."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
import os
import re
import subprocess
import sys
import tomllib


SDK = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SDK / 'tools'))
from desktop import (DATA, desktop_command, exec_path, icons, launcher,
                     mascot as publish_mascot, sections, upgrade_runner)

MASCOT = SDK / 'zx-runner/logo-capybara.png'


def mascot():
    publish_mascot(MASCOT)
    path = DATA / 'applications/org.ziran_lang.zx.desktop'
    if path.is_file() and not path.is_symlink():
        text = upgrade_runner(path.read_text(), SDK / 'ziran', path.stem, sdk=True)
        if text is not None:
            launcher(path, text, path.stem, path.stem)


def check_id(name):
    if not re.fullmatch('[a-z][a-z0-9-]{0,62}', name):
        raise ValueError('invalid desktop application ID')


def theme_artwork(icon):
    if not isinstance(icon, str) or not re.fullmatch(r'[a-zA-Z0-9][a-zA-Z0-9_.-]*', icon):
        raise ValueError('invalid desktop icon name')
    if icon in ('org.ziran_lang.zx', 'org.ziran_lang.capybara'):
        raise ValueError('runner artwork is reserved for the ZX runner')
    import gi
    gi.require_version('Gtk', '3.0')
    from gi.repository import Gtk
    selected = os.environ.get('ZIRAN_ICON_THEME')
    if selected:
        theme = Gtk.IconTheme.new()
        theme.set_custom_theme(selected)
    else:
        theme = Gtk.IconTheme.get_default()
    if theme is None:
        raise ValueError('resolving a desktop icon requires a GTK desktop session')
    # Leave the launcher theme-aware. X11 and older SDL windows need pixels.
    image = theme.load_icon(icon, 512, Gtk.IconLookupFlags.FORCE_SIZE)
    return BytesIO(image.save_to_bufferv('png', [], [])[1])


def artwork(manifest):
    info = tomllib.loads(manifest.read_text())
    name = info['app']['id']
    check_id(name)
    package = info.get('package', {})
    desktop = info.get('desktop', {})
    if 'icon' in desktop:
        icon = desktop['icon']
        return name, package, icon, theme_artwork(icon)
    source = manifest.parent / package.get('icon', 'assets/icon.png')
    if not source.resolve().is_relative_to(manifest.parent.resolve()):
        raise ValueError('icon must be inside the application directory')
    if not source.is_file():
        raise ValueError(f'{name}: supply [desktop].icon, [package].icon or assets/icon.png')
    from PIL import Image
    with Image.open(source) as image:
        if image.format != 'PNG' or max(image.size) > 4096:
            raise ValueError(f'invalid PNG icon: {source}')
        image.verify()
    return name, package, name, source


def install(manifest, check=False, native=False):
    name, package, icon, source = artwork(manifest)
    if check:
        return
    apps = DATA / 'applications'
    runner = str(SDK / 'tools/open-app')
    wrapper = Path.home() / '.local/bin' / name
    packaged = manifest.parent.resolve() / 'build/linux/ziran-ui'
    matches = []
    for path in apps.glob('*.desktop'):
        if path.is_symlink() or not path.is_file():
            continue
        text = path.read_text(errors='replace')
        _, args = desktop_command(text)
        local = path.stem == name and args[:1] == [str(wrapper)] and wrapper.is_file()
        if native:
            if not local and not (args[:1] == [str(packaged)] and packaged.is_file()):
                continue
        elif args != [runner, name]:
            if not local:
                continue
            with wrapper.open('rb') as stream:
                if f'export ZIRAN_INSTALLED_APP={name}'.encode() not in stream.read(4096).splitlines():
                    continue
        matches.append((path, text))
    if not matches and native:
        raise ValueError(f'no matching native launcher for {name}')
    if not matches:
        title = package.get('name', name.replace('-', ' ').title()).splitlines()[0]
        path = apps / f'org.ziran_lang.{name}.desktop'
        if path.exists() or path.is_symlink():
            raise ValueError(f'unrelated desktop file exists: {path}')
        text = (f'[Desktop Entry]\nType=Application\nName={title}\n'
                f'Exec={exec_path(runner)} {name}\nTerminal=false\nCategories=Utility;\n')
        matches.append((path, text))
    icons(source, name)
    for path, text in matches:
        launcher(path, text, icon, name)


def native_theme(name, icon):
    """Update an existing local app without a manifest, including SDL wrappers."""
    check_id(name)
    entry = DATA / f'applications/{name}.desktop'
    binary = Path.home() / '.local/bin' / name
    if entry.is_symlink() or not entry.is_file() or not binary.is_file():
        raise ValueError(f'missing local installation: {name}')
    text = entry.read_text()
    section, actions = sections(text)
    _, args = desktop_command(text)
    helper = Path.home() / '.local/libexec/ziran-sdl-icon'
    if (len(args) == 3 and Path(args[0]).parent == helper and
            re.fullmatch('[0-9a-f]{64}', Path(args[0]).name) and args[2] == str(binary)):
        artwork = DATA / f'icons/hicolor/512x512/apps/{name}.png'
        command = ' '.join(exec_path(p) for p in (args[0], artwork, binary))
        section = re.sub(r'(?m)^Exec=.+$', lambda _: 'Exec=' + command, section)
    elif args[:1] != [str(binary)]:
        raise ValueError(f'preserving unrelated launcher: {entry}')
    icons(theme_artwork(icon), name)
    launcher(entry, section + actions, icon, name)


def legacy_sdl(name):
    """Opt in an audited, pre-ZX SDL launcher. Never replace its executable."""
    check_id(name)
    entry = DATA / f'applications/{name}.desktop'
    binary = Path.home() / '.local/bin' / name
    if entry.is_symlink() or not entry.is_file() or not binary.is_file():
        raise ValueError(f'missing legacy installation: {name}')
    text = entry.read_text()
    section, _ = sections(text)
    if not section.startswith('[Desktop Entry]\n') or 'X-Kryon-Installed=true' not in section.splitlines():
        raise ValueError(f'unmanaged launcher: {entry}')
    command, args = desktop_command(text)
    icon, = re.findall(r'(?m)^Icon=(.+)$', section)
    artwork = Path(icon)
    if not artwork.is_absolute():
        if not re.fullmatch(r'[a-zA-Z0-9_.-]+', icon):
            raise ValueError('invalid icon name')
        artwork = DATA / f'icons/hicolor/512x512/apps/{icon}.png'
    if not artwork.is_file():
        raise ValueError(f'missing artwork: {artwork}')
    directory = Path.home() / '.local/libexec/ziran-sdl-icon'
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
    elif len(sys.argv) == 4 and sys.argv[1] == '--native-theme':
        native_theme(*sys.argv[2:])
    elif len(sys.argv) == 3 and sys.argv[1] == '--native':
        install(Path(sys.argv[2]), native=True)
    elif len(sys.argv) == 3 and sys.argv[1] == '--check':
        install(Path(sys.argv[2]), check=True)
    elif sys.argv[1:] == ['--mascot']:
        mascot()
    else:
        install(Path(sys.argv[1]))
