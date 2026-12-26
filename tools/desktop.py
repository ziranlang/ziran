"""Shared Linux launcher and hicolor publication for apps and ZX Runner."""
from io import BytesIO
import os
from pathlib import Path
import re
import shlex
import tempfile

from PIL import Image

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


def icons(source, name, category='apps', sizes=(16, 32, 48, 64, 128, 256, 512)):
    with Image.open(source) as image:
        if image.format != 'PNG' or max(image.size) > 4096:
            raise ValueError(f'expected a PNG icon up to 4096 pixels: {source}')
        image = image.convert('RGBA')
        for size in sizes:
            scale = size / max(image.size)
            dims = tuple(max(1, round(side * scale)) for side in image.size)
            icon = image.resize(dims, Image.Resampling.LANCZOS)
            canvas = Image.new('RGBA', (size, size))
            canvas.paste(icon, ((size - icon.width) // 2, (size - icon.height) // 2))
            data = BytesIO()
            canvas.save(data, 'PNG')
            publish(DATA / f'icons/hicolor/{size}x{size}/{category}/{name}.png', data.getvalue())
    os.utime(DATA / 'icons/hicolor')


def mascot(source):
    # Also replace sizes installed by the former ZX file association.
    for name, category in [('org.ziran_lang.zx', 'apps'),
                           ('application-x-ziran-bundle', 'mimetypes'),
                           ('org.ziran_lang.capybara', 'apps')]:
        icons(source, name, category, (16, 22, 24, 32, 48, 64, 128, 256, 512))


def exec_path(binary):
    escaped = str(binary).replace('%', '%%').replace('"', r'\"')
    return f'"{escaped}"'


def sections(text):
    parts = re.split(r'(?m)(?=^\[(?!Desktop Entry\]))', text, maxsplit=1)
    return parts[0], parts[1] if len(parts) == 2 else ''


def desktop_command(text):
    """Return the one main command. Desktop actions have independent identities."""
    section, _ = sections(text)
    commands = re.findall(r'(?m)^Exec=(.*)$', section)
    if '[Desktop Entry]' not in section.splitlines() or len(commands) != 1:
        return None, []
    try:
        return commands[0], shlex.split(commands[0])
    except ValueError:
        return None, []


def upgrade_runner(text, binary, identity, *, sdk=False):
    """Redirect only the retired bootstrap or a known SDK runner command."""
    command, args = desktop_command(text)
    legacy = DATA / 'ziran/bootstrap/build/bin/zx'
    target = exec_path(binary)
    if sdk:
        target = f'env ZIRAN_DESKTOP_ID={identity} {target} run'
    if command == f'{legacy} %f' and not (sdk and legacy.exists()):
        previous = str(legacy)
    elif not sdk and command == target + ' %f':
        return text
    elif (not sdk and len(args) == 5 and args[:2] == ['env', f'ZIRAN_DESKTOP_ID={identity}']
          and Path(args[2]).name == 'ziran' and args[3:] == ['run', '%f']):
        previous = args[2]
    else:
        return None
    section, actions = sections(text)
    section = re.sub(r'(?m)^Exec=.*$', lambda _: f'Exec={target} %f', section)
    section = re.sub(r'(?m)^TryExec=' + re.escape(previous) + '$',
                     lambda _: f'TryExec={binary}', section)
    return section + actions


def launcher(path, text, icon, identity):
    first, actions = sections(text)
    for key, value in [('Icon', icon), ('StartupWMClass', identity)]:
        first = re.sub(f'(?m)^{key}=.*\\n?', '', first).rstrip() + f'\n{key}={value}\n'
    publish(path, (first + actions).encode())
