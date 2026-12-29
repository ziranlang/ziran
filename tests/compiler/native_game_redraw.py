#!/usr/bin/env python3
"""Software displays redraw only what changed. Every frame must match a full redraw.

The same random scenes run twice. FULL=1 flushes first, which draws the whole frame."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
FRAMES = 240
GAME = '''local full, frames, shown = os.getenv("FULL") == "1", 0, 0
local boxes, clips, step = {}, {}, 0
local random = love.math.newRandomGenerator(7)

function love.load()
  love.window.setMode(320, 240, {})
  for i = 1, 14 do
    boxes[i] = { x = random:random(-40, 300), y = random:random(-40, 220), w = random:random(5, 120),
      h = random:random(5, 90), c = { random:random(), random:random(), random:random(), random:random() } }
  end
end

local function change()
  local kind = step % 6
  if kind == 0 then return end
  local box = boxes[random:random(#boxes)]
  if kind < 4 then box.x, box.y = random:random(-40, 300), random:random(-40, 220) end
  if kind == 2 or kind == 4 then
    local at = random:random(4)
    clips[at] = random:random(5) > 1 and
      { random:random(-20, 250), random:random(-20, 200), random:random(0, 200), random:random(0, 160) } or nil
  end
  if kind == 5 then box.c[1] = random:random() end
end

function love.draw()
  local g = love.graphics
  if full then g.flushBatch() end
  step = step + 1
  change()
  -- Saving all state draws the frame early, so the next one starts over.
  local saved = step % 10 == 0
  for i, box in ipairs(boxes) do
    local clip = clips[(i - 1) % 7 + 1]
    if clip then g.setScissor(clip[1], clip[2], clip[3], clip[4]) end
    if clip and i % 3 == 0 then g.intersectScissor(20, 10, 200, 150) end
    if saved and i % 5 == 0 then g.push("all") end
    g.setColor(box.c)
    if i % 2 == 0 then g.rectangle("fill", box.x, box.y, box.w, box.h)
    else g.circle("fill", box.x, box.y, box.w / 2) end
    g.print("box " .. i, box.x, box.y)
    if saved and i % 5 == 0 then g.pop() end
    if clip then g.setScissor() end
  end
  -- Leave a clip set across the end of some frames.
  if step % 9 == 0 then g.setScissor(5, 5, 100, 100) elseif step % 9 == 1 then g.setScissor() end
  if frames < FRAMES then
    frames = frames + 1
    g.captureScreenshot(function(image)
      print(love.data.encode("string", "hex", love.data.hash("md5", image:getString())))
      shown = shown + 1
      if shown == FRAMES then io.stdout:flush(); love.event.quit() end
    end)
  end
end
'''.replace('FRAMES', str(FRAMES))


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
    cache = cache / 'ziran/projects' / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as temporary:
        project = Path(temporary)
        (project / 'ziran.toml').write_text('name = "native-game-redraw"\n')
        (project / 'main.lua').write_text(GAME)
        program = project / 'build/game'
        built = subprocess.run(
            [ROOT / 'build/ziran-compile', 'build', project / 'main.lua', '--target', 'native',
             '-o', program], env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), text=True, capture_output=True)
        assert not built.returncode, built.stderr[-4000:]
        environment = {name: value for name, value in os.environ.items()
                       if name not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        environment.update(LIBGL_ALWAYS_SOFTWARE='1', SDL_AUDIODRIVER='dummy', HOME=temporary)
        partial, full = (subprocess.run(
            [ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24', program], text=True, check=True,
            env=dict(environment, FULL=value), stdout=subprocess.PIPE, timeout=120).stdout.split()
            for value in '01')
    assert len(partial) == len(full) == FRAMES, (len(partial), len(full))
    assert len(set(full)) > FRAMES / 2, 'the scenes barely change'
    wrong = [at for at in range(FRAMES) if partial[at] != full[at]]
    assert not wrong, f'{len(wrong)} partial frames differ from a full redraw, first at {wrong[:5]}'
    print(f'PASS native game redraw: {FRAMES} clipped frames match a full redraw')


if __name__ == '__main__':
    main()
