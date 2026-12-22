"""Check the colors of pages and controls that set none, on a private Linux display.

As in a browser, text is black on white, and only a declared dark color-scheme turns
that around. A dark desktop theme changes the desktop's own controls, never the page.
Run: python3 tests/ui/text_color.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from accent_ink import luminance
from snackbar import BUILD, ROOT, Window

SIZE = 300, 260
CONTROLS = 'button', 'input', 'filled', 'select'
# Each page's background and text, and the faces of its controls.
PAGES = {
    'plain': ('FFFFFF', '000000', ('DDDDDD', 'F0F0F0', 'FFFFFF', 'F0F0F0')),
    'light': ('EEF2F7', '000000', ('DDDDDD', 'F0F0F0', 'FFFFFF', 'F0F0F0')),
    'dark': ('202020', 'FFFFFF', ('333333', '222222', None, '222222')),
    'sheet': ('202020', 'FFFFFF', ('333333', '222222', None, '222222')),
    'both': ('FFFFFF', '000000', ('DDDDDD', 'F0F0F0', 'FFFFFF', 'F0F0F0')),
    'own': ('101418', 'FFFFFF', ('333333', '222222', None, '222222')),
}


def start(image, display, directory, dark):
    settings = Path(directory) / 'gtk-3.0/settings.ini'
    settings.parent.mkdir()
    settings.write_text('[Settings]\ngtk-theme-name=Adwaita\n'
                        f'gtk-application-prefer-dark-theme={dark}\n')
    os.environ.update(XDG_CONFIG_HOME=str(directory), GSETTINGS_BACKEND='memory')
    os.environ.pop('GTK_THEME', None)
    return Window(image, display, directory, SIZE, 'Text color')


def colors(window, name):
    """Return an element's most frequent color and the one that differs most from it."""
    x, y, width, height = window.state()[name]
    area = f'{int(width) - 12}x{int(height) - 12}+{int(x) + 6}+{int(y) + 6}'
    pixels = subprocess.run(['import', '-window', window.id, '-crop', area, '-depth', '8',
                             'txt:-'], env=window.env, capture_output=True, text=True,
                            check=True).stdout
    found = re.findall(r'#([0-9A-F]{6})', pixels)
    face = max(set(found), key=found.count)
    return face, max(set(found), key=lambda c: abs(luminance(c) - luminance(face)))


def contrast(a, b):
    low, high = sorted(map(luminance, (a, b)))
    return (high + 0.05) / (low + 0.05)


def check(image, display, page, dark, shots):
    with tempfile.TemporaryDirectory(prefix='text-color-') as directory:
        window = start(image, display, directory, dark)
        try:
            # Layout is ready before the first picture.
            window.until(lambda: len(set(colors(window, 'text'))) > 1)
            window.shot(shots, f'{page}-{"dark" if dark else "light"}-desktop.png')
            found = {name: colors(window, name) for name in ('text', *CONTROLS)}
        finally:
            window.close()
    where = page, dark, found
    if page == 'native':
        assert found['text'] == ('EEF2F7', '000000'), where
        for name in CONTROLS:
            face, text = found[name]
            assert contrast(face, text) >= 4.5, (name, where)
            assert (luminance(face) < 0.2) == bool(dark), (name, where)
    else:
        background, ink, faces = PAGES[page]
        assert found['text'] == (background, ink), where
        for name, face in zip(CONTROLS, faces):
            # White on a white field is the page's own choice.
            assert not face or found[name] == (face, ink), (name, where)
    print(page, 'dark desktop' if dark else 'light desktop', 'ok')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    options = parser.parse_args()
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='text-color-') as temporary:
            source = (ROOT / 'tests/ui/text_color.tsx').read_text()
            for name in (*PAGES, 'native'):
                entry, image = (Path(temporary) / f'{name}{end}' for end in ('.tsx', '.zx'))
                entry.write_text(source.replace('page: string = "plain"', f'page: string = "{name}"'))
                subprocess.run([BUILD / 'ziran-compile', 'build', entry, '-o', image], cwd=ROOT,
                               env={**os.environ, 'ZIRAN_ROOT': str(ROOT)}, check=True)
                for dark in 0, 1:
                    check(image, display, name, dark, options.shots)
    finally:
        server.terminate()
        server.wait(10)
