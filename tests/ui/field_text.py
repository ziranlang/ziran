"""Check where fields put their text and how wide it makes them, with Chromium as the
reference, and that the text stays where it is when its field gets the focus."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

from box_shadows import RUNNER, in_chromium, pixels, private_display
from snackbar import BUILD, ROOT

SOURCE = ROOT / 'tests/ui/field_text.tsx'
SIZE = 600, 1080
FIELDS = [(90 * i, 90) for i in range(5)] + [(450 + 60 * i, 60) for i in range(10)]


def fields(raw):
    """For each field its width and the first and last row and column with ink."""
    def pixel(x, y):
        return raw[3 * (y * SIZE[0] + x):3 * (y * SIZE[0] + x) + 3]
    found = []
    for top, height in FIELDS:
        width = next((x for x in range(SIZE[0]) if pixel(x, top + 1) != pixel(1, top + 1)), SIZE[0])
        ink = [(x, y) for y in range(height) for x in range(width) if max(pixel(x, top + y)[:2]) < 165]
        xs, ys = [x for x, _ in ink] or [0], [y for _, y in ink] or [0]
        found.append((width, min(ys), max(ys), min(xs), max(xs)))
    return found


def differ(got, wanted):
    return [(i, a, b) for i, (a, b) in enumerate(zip(got, wanted))
            if max(abs(p - q) for p, q in zip(a, b)) > 2]


def main():
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    source = SOURCE.read_text()
    css = ''.join(re.findall(r'"(.*?)"', source.split('const css =')[1].split(';\n\n')[0]))
    markup = re.search(r'<main>.*</main>', source, re.S)[0]
    markup = re.sub(r'cols=\{(\d+)\}', r'cols="\1"', markup)
    markup = re.sub(r'(<textarea[^>]*?)\s+defaultValue="([^"]*)"\s*(?:/>|></textarea>)', r'\1>\2</textarea>', markup)
    markup = markup.replace('defaultValue=', 'value=').replace('className=', 'class=')
    markup = re.sub(r'(<textarea[^>]*?)\s*/>', r'\1></textarea>', markup)
    with tempfile.TemporaryDirectory(prefix='field-text-') as directory:
        image, picture = Path(directory) / 'page.zx', Path(directory) / 'page.png'
        subprocess.run([BUILD / 'ziran-compile', 'build', SOURCE, '-o', image], cwd=ROOT, env=env,
                       capture_output=True, check=True)
        page = Path(directory) / 'page.html'
        page.write_text(f'<!doctype html><style>{css}</style><body style="margin: 0">{markup}')
        with private_display() as env['DISPLAY']:
            in_chromium(page, picture, directory, env, 1, SIZE)
            wanted = fields(pixels(picture, 1, SIZE))
            window = subprocess.Popen(['timeout', '60', 'stdbuf', '-oL', RUNNER, image], env=env,
                                      text=True, stdout=subprocess.PIPE)

            def compare(what, wanted):
                for _ in range(50):
                    subprocess.run(['import', '-window', 'root', picture], env=env, check=True)
                    got = fields(pixels(picture, 1, SIZE))
                    wrong = differ(got, wanted)
                    if not wrong:
                        return got
                raise AssertionError(f'{what}: field, window, reference: {wrong}')
            try:
                assert any(line == 'ready\n' for line in window.stdout), 'the page did not start'
                before = compare('Chromium', wanted)
                for number in (2, 3, 4):
                    top, height = FIELDS[number]
                    subprocess.run(['xdotool', 'mousemove', '190', str(top + height // 2), 'click', '1'],
                                   env=env, check=True)
                    subprocess.run(['xdotool', 'key', 'Home'], env=env, check=True)
                    # The caret stands in front of the first letter and is as high as its font,
                    # which goes 5 pixels above the small letters.
                    subprocess.run(['import', '-window', 'root', picture], env=env, check=True)
                    got = fields(pixels(picture, 1, SIZE))[number]
                    assert abs(got[1] - before[number][1]) <= 5 and abs(got[4] - before[number][4]) <= 2, (
                        number, got, before[number])
            finally:
                window.terminate()
                window.wait(10)
    print('PASS the text of fields stands and measures as in Chromium, with the focus too')


if __name__ == '__main__':
    main()
