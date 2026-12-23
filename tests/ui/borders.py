"""Check borders, wrapped lines and aspect ratios, with Chromium as the reference.

The test lays out each page of boxes in a Ziran window on a private display and
in headless Chromium, and compares every place and size.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = '''<script>
const root = document.getElementById("b0").getBoundingClientRect();
document.title = [...document.querySelectorAll("[id^=b]")].map((node) => {
  const box = node.getBoundingClientRect();
  return ["box", node.id, box.x - root.x, box.y - root.y, box.width, box.height].join(" ");
}).join("\\n");
</script>'''

env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))


def boxes(text):
    found = re.findall(r'box (b\d+) (\S+) (\S+) (\S+) ([\d.]+)', text)
    return {name: tuple(map(float, box)) for name, *box in found}


for name in ('borders', 'wrapping', 'row_text', 'line_width', 'inherited_font', 'font_sizes'):
    source = ROOT / f'tests/ui/{name}.tsx'
    count = int(re.search(r'count = (\d+)', source.read_text())[1])
    with tempfile.TemporaryDirectory(prefix='borders-') as directory:
        # JSX drops the white space around a line break; HTML shows it as a space.
        markup = re.search(r'<main.*</main>', source.read_text(), re.S)[0].replace('</input>', '')
        markup = re.sub(r'(?<=>)\s*\n\s*|\s*\n\s*(?=<)', '', markup)
        markup = re.sub(r'\s*\n\s*', ' ', markup).replace('{" "}', ' ')
        page = Path(directory) / 'borders.html'
        body = re.search(r'body = "(.*)"', source.read_text())
        page.write_text(f'<!doctype html><body style="{body[1] if body else ""}">'
                        + markup + SCRIPT)
        browser = subprocess.run(
            ['chromium', '--headless', '--no-sandbox', f'--user-data-dir={directory}/profile',
             '--dump-dom', page.as_uri()], env=env, capture_output=True, text=True, timeout=60)
        expected = boxes(browser.stdout)
        window = subprocess.Popen(
            ['timeout', '60', 'xvfb-run', '-a', '-s', '-screen 0 640x900x24', 'stdbuf', '-oL',
             ROOT / 'build/ziran-compile', 'run', source], cwd=ROOT, env=env, text=True,
            stdout=subprocess.PIPE, start_new_session=True)
        lines = []
        for line in window.stdout:
            lines.append(line)
            if line == 'ready\n':
                break
        subprocess.run(['pkill', '-TERM', '-s', str(window.pid)])
        window.wait(10)

    actual = boxes(''.join(lines))
    assert len(expected) == count, browser.stderr[-600:]
    wrong = [f'{box}: {actual.get(box)}, Chromium {place}'
             for box, place in expected.items()
             if box not in actual or any(abs(a - b) > 0.1 for a, b in zip(actual[box], place))]
    assert not wrong, 'boxes differ\n' + '\n'.join(wrong)
    print(f'PASS {count} boxes of {name}.tsx match Chromium')
