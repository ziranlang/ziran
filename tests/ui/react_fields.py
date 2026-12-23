"""React Native fields fill their column and draw only what their style asks for.

A picture of the program shows where each field starts and ends, that it has no fill or
frame of its own, and that a half transparent border mixes with what is below it.
"""
import itertools
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
WHITE, EDGE, BLUE = 'ffffff', 'ff7f7f', '0000ff'


def box(left, right, edge=EDGE, fill=WHITE):
    """A row of 400 pixels through a field."""
    row = [(left, WHITE), (2, edge), (right - left - 4, fill), (2, edge), (400 - right, WHITE)]
    return [(count, color) for count, color in row if count]


# The border over the blue field is half red and half blue.
ROWS = [box(20, 380), box(20, 120), box(150, 250), box(20, 220, '80007f', BLUE), box(20, 380),
        box(20, 380), [(400, WHITE)]]
env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
# Two equal pictures that are not black: the window is there and complete.
SCRIPT = '''"$1" run "$2" & app=$!; last=
for i in $(seq 100); do
  sleep 0.3; import -window root -depth 8 "rgb:$3"; now=$(sha256sum < "$3")
  if [ "$now" = "$last" ] && [ -n "$(tr -d '\\000' < "$3" | head -c 1)" ]; then break; fi
  last=$now
done; kill $app'''


def near(a, b):
    return all(abs(x - y) <= 1 for x, y in zip(bytes.fromhex(a), bytes.fromhex(b)))


with tempfile.TemporaryDirectory(prefix='react-fields-') as directory:
    image, picture = Path(directory) / 'fields.zx', Path(directory) / 'picture'
    subprocess.run([ROOT / 'build/ziran-compile', 'build', 'tests/ui/react_fields.tsx', '-o', image],
                   cwd=ROOT, env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24', 'sh', '-c', SCRIPT,
                    'sh', ROOT / 'build/ziran-compile', image, picture], cwd=ROOT, env=env, timeout=120)
    data = picture.read_bytes()
for index, expected in enumerate(ROWS):
    # 30 below the top of a field no text or caret is in the way.
    start = (20 + 50 * index + 30) * 400 * 3
    pixels = [data[start + 3 * x:start + 3 * x + 3].hex() for x in range(400)]
    found = [(len(list(same)), color) for color, same in itertools.groupby(pixels)]
    assert len(found) == len(expected) and all(
        a == b and near(c, d) for (a, c), (b, d) in zip(found, expected)), (index, found, expected)
print('PASS fields of React Native: width, no face of their own, half transparent borders')
