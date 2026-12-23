#!/usr/bin/env python3
"""A packaged game shows a Ziran view in its own window, with its CSS borders.

A second view opens under a mouse that rests. The wheel has to scroll it."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
GAME = '''local ui = require("ziran/love/ui")
local page = require("./view")

function love.load()
  love.window.setMode(400, 400, {})
  love.window.setPosition(0, 0)
  ui.open(os.getenv("WHEEL") and page.long() or page.view())
end

local frames = 0
function love.update()
  frames = frames + 1
  if os.getenv("WHEEL") and frames == 5 then
    love.mouse.setPosition(5, 5)
    local beside = ui.wheelmoved(0, -20)
    love.mouse.setPosition(200, 200)
    print("wheel", beside, ui.wheelmoved(0, -20))
    io.stdout:flush()
  end
end

function love.draw()
  love.graphics.clear(0, 0, 0)
  ui.draw(20, 40, 360, 330)
end
'''
VIEW = '''import type { Element } from "ziran";
export function view(): Element {
  return (
    <main style="background:#ffffff;width:100%;height:100%;padding:10px;">
      <input value="" style="display:block;background:#ffffff;border:4px solid #ff0000;border-radius:6px;" />
      <div style="border-bottom:4px solid #0000ff;height:20px;"></div>
      <div style="border:4px dashed #00ff00;height:20px;"></div>
      <div style="opacity:0.4;background:#000000;height:20px;"></div>
    </main>
  );
}
export function long(): Element {
  return (
    <main style="background:#ffffff;width:100%;height:100%;overflow-y:auto;">
      <div style="height:900px;"></div>
      <div style="background:#ff0000;height:100px;"></div>
    </main>
  );
}
'''
INSIDE = '''"$1" > "$2/output" & game=$!
for attempt in $(seq 1 100); do
  import -window root -depth 8 "$2/picture.rgb" && xwininfo -root -tree > "$2/windows"
  od -An -v -tx1 -w3 "$2/picture.rgb" | grep -q "ff 00 00" && break
  sleep 0.1
done
kill -KILL $game
'''


def pixels(data, color):
    return sum(data[at:at + 3] == color for at in range(0, len(data), 3))


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
    cache = cache / 'ziran/projects' / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as temporary:
        project = Path(temporary)
        (project / 'ziran.toml').write_text('name = "native-game-view"\n')
        (project / 'main.lua').write_text(GAME)
        (project / 'view.tsx').write_text(VIEW)
        program = project / 'build/game'
        built = subprocess.run(
            [ROOT / 'build/ziran-compile', 'build', project / 'main.lua', '--target', 'native',
             '-o', program], env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), text=True, capture_output=True)
        assert not built.returncode, built.stderr[-4000:]
        environment = {name: value for name, value in os.environ.items()
                       if name not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        environment.update(LIBGL_ALWAYS_SOFTWARE='1', SDL_AUDIODRIVER='dummy', HOME=temporary)
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24', 'sh', '-c', INSIDE, 'game',
                        program, project], env=environment, check=True, timeout=120)
        picture = (project / 'picture.rgb').read_bytes()
        for name, color in (('field', b'\xff\0\0'), ('one side', b'\0\0\xff'), ('dashed', b'\0\xff\0'),
                            ('translucent', b'\x99\x99\x99')):
            count = pixels(picture, color)
            assert count > 300, f'the {name} box has {count} pixels'
        rows = [next(at for at in range(0, len(picture), 3) if picture[at:at + 3] == color) // 1200
                for color in (b'\0\xff\0', b'\x99\x99\x99')]
        assert rows[0] < rows[1] < rows[0] + 60, f'the translucent box is at row {rows[1]}, the dashed at {rows[0]}'
        windows = [line for line in (project / 'windows').read_text().splitlines() if '400x400+0+0' in line
                   and line.lstrip().startswith('0x')]
        others = [line for line in (project / 'windows').read_text().splitlines()
                  if line.lstrip().startswith('0x') and '400x400+0+0' not in line and '10x10+' not in line]
        assert len(windows) == 1 and not others, (windows, others)

        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24', 'sh', '-c', INSIDE, 'game',
                        program, project], env=dict(environment, WHEEL='1'), check=True, timeout=120)
        output = (project / 'output').read_text().split()
        assert output == ['wheel', 'false', 'true'], output
        count = pixels((project / 'picture.rgb').read_bytes(), b'\xff\0\0')
        assert count > 300, f'the wheel did not reach the end of the view: {count} pixels'
    print('PASS native game view: one window, borders, translucent boxes and the wheel under a resting mouse')


if __name__ == '__main__':
    main()
