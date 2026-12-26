"""Shared Linux launcher and hicolor publication for apps and ZX Runner."""
from io import BytesIO
import os
from pathlib import Path
import re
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


def launcher(path, text, icon, identity):
    first, *sections = re.split(r'(?m)(?=^\[(?!Desktop Entry\]))', text)
    for key, value in [('Icon', icon), ('StartupWMClass', identity)]:
        first = re.sub(f'(?m)^{key}=.*\\n?', '', first).rstrip() + f'\n{key}={value}\n'
    publish(path, (first + ''.join(sections)).encode())
