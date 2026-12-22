"""Check that borders take their space in layout, with Chromium as the reference.

The test lays out one page of bordered boxes in a Ziran window on a private display and
in headless Chromium, and compares every place and size.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'tests/ui/borders.tsx'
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


with tempfile.TemporaryDirectory(prefix='borders-') as directory:
    markup = re.search(r'<main.*</main>', SOURCE.read_text(), re.S)[0].replace('</input>', '')
    page = Path(directory) / 'borders.html'
    page.write_text('<!doctype html><body>' + markup + SCRIPT)
    browser = subprocess.run(
        ['chromium', '--headless', '--no-sandbox', f'--user-data-dir={directory}/profile',
         '--dump-dom', page.as_uri()], env=env, capture_output=True, text=True, timeout=60)
    expected = boxes(browser.stdout)
    window = subprocess.Popen(
        ['timeout', '60', 'xvfb-run', '-a', '-s', '-screen 0 640x900x24', 'stdbuf', '-oL',
         ROOT / 'build/ziran-compile', 'run', SOURCE], cwd=ROOT, env=env, text=True,
        stdout=subprocess.PIPE, start_new_session=True)
    lines = []
    for line in window.stdout:
        lines.append(line)
        if line == 'ready\n':
            break
    subprocess.run(['pkill', '-TERM', '-s', str(window.pid)])
    window.wait(10)

actual = boxes(''.join(lines))
assert len(expected) == 25, browser.stderr[-600:]
wrong = [f'{name}: {actual.get(name)}, Chromium {box}' for name, box in expected.items()
         if actual.get(name) != box]
assert not wrong, 'boxes differ\n' + '\n'.join(wrong)
print(f'PASS {len(expected)} bordered boxes match Chromium')
