#!/usr/bin/env python3
"""Publish Linux desktop metadata without replacing a customized launcher."""
from io import BytesIO
import os
from pathlib import Path
import re
import shlex
import sys
import tempfile
import tomllib

from PIL import Image

SDK = Path(__file__).resolve().parents[1]
DATA = Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share')


def publish(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stage:
        try:
            stage.write(content)
            stage.flush()
            os.chmod(stage.name, 0o644)
            os.replace(stage.name, path)
        finally:
            Path(stage.name).unlink(missing_ok=True)


def icons(source, name):
    with Image.open(source) as image:
        if image.format != 'PNG' or max(image.size) > 4096:
            raise ValueError(f'expected a PNG icon up to 4096 pixels: {source}')
        image = image.convert('RGBA')
        for size in (16, 32, 48, 64, 128, 256, 512):
            scale = size / max(image.size)
            dims = tuple(max(1, round(side * scale)) for side in image.size)
            icon = image.resize(dims, Image.Resampling.LANCZOS)
            canvas = Image.new('RGBA', (size, size))
            canvas.paste(icon, ((size - icon.width) // 2, (size - icon.height) // 2))
            data = BytesIO()
            canvas.save(data, 'PNG')
            publish(DATA / f'icons/hicolor/{size}x{size}/apps/{name}.png', data.getvalue())
    os.utime(DATA / 'icons/hicolor')


def launcher(path, text, icon, identity):
    first, *sections = re.split(r'(?m)(?=^\[(?!Desktop Entry\]))', text)
    for key, value in [('Icon', icon), ('StartupWMClass', identity)]:
        first = re.sub(f'(?m)^{key}=.*\\n?', '', first).rstrip() + f'\n{key}={value}\n'
    publish(path, (first + ''.join(sections)).encode())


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
        source = installed if installed.is_file() else SDK / 'site/assets/logo-growing-z.png'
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
    install(Path(sys.argv[1]))
