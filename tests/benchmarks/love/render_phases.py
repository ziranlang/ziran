"""Measure Lua, physics, image and rendering phases on the same game, separately from the score."""
import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
from functools import wraps
import json
import math
import os
from pathlib import Path
from statistics import median
import tempfile

import run

FIELDS = ('canvas', 'setup', 'draw', 'unbind', 'blank', 'read', 'paste', 'bytes')
PHYSICS = ('construct', 'first_step', 'remaining_steps', 'check', 'destroy')
SCROLL = ('row', 'expected', 'compare')
COLUMNS = {
    'Entity updates': ('construct', 'update', 'sum'),
    'Dialogue assembly': ('fill', 'concat'),
    'Rigid bodies': PHYSICS,
    'Contact detection': PHYSICS,
    'Image copying': ('source', 'blank', 'paste', 'bytes'),
    'Tiled geometry': FIELDS,
    'Sprite draws': FIELDS,
    'Sprite batch': FIELDS,
    'Scrolling scene': FIELDS + SCROLL,
}
FRAMES = {name: 8 if name == 'Scrolling scene' else 1 for name in COLUMNS}


def instrument(source):
    """Time the original draws and checks. Defer formatting until all cases finish."""
    edits = [
        ('local cases = {}', 'local clock, phases = love.timer.getTime, {}\nlocal cases = {}'),
        ('    local entities = {}', '    local start = clock()\n    local entities = {}'),
        ('    for tick = 1, 120 do', '    local built = clock()\n    for tick = 1, 120 do'),
        ('    local sum = 0\n    for i = 1, #entities do',
         '    local updated = clock()\n    local sum = 0\n    for i = 1, #entities do'),
        ('    return sum\nend, 256 * 120 * 8)', '''    local done = clock()
    phases[#phases + 1] = {built-start, updated-built, done-updated}
    return sum
end, 256 * 120 * 8)'''),
        ('    local words = {}', '    local start = clock()\n    local words = {}'),
        ('    return table.concat(words)', '''    local built = clock()
    local result = table.concat(words)
    local done = clock()
    phases[#phases + 1] = {built-start, done-built}
    return result'''),
        ('    local source = love.image.newImageData(64, 64,',
         '    local start = clock()\n    local source = love.image.newImageData(64, 64,'),
        ('    local target = love.image.newImageData(512, 512)', '''    local created = clock()
    local target = love.image.newImageData(512, 512)
    local blank = clock()'''),
        ('    return target:getString()', '''    local pasted = clock()
    local result = target:getString()
    local done = clock()
    phases[#phases + 1] = {created-start, blank-created, pasted-blank, done-pasted}
    return result'''),
        ('local function render(draw)', '''local function render(draw)
    local start = clock()'''),
        ('    graphics.setCanvas(canvas)', '    local created = clock()\n    graphics.setCanvas(canvas)'),
        ('    draw()\n    graphics.setCanvas()', '''    local ready = clock()
    draw()
    local drawn = clock()
    graphics.setCanvas()
    local unbound = clock()'''),
        ('    rgba8:paste(canvas:newImageData(), 0, 0, 0, 0, 256, 256)', '''    local blank = clock()
    local readback = canvas:newImageData()
    local read = clock()
    rgba8:paste(readback, 0, 0, 0, 0, 256, 256)
    local pasted = clock()'''),
        ('    return pixels', '''    local finished = clock()
    phases[#phases + 1] = {created-start, ready-created, drawn-ready, unbound-drawn,
        blank-unbound, read-blank, pasted-read, finished-pasted}
    return pixels'''),
        ('        local row = string.rep', '        local start = clock()\n        local row = string.rep'),
        ('        if pixels ~= string.rep(row, 128) .. string.rep(black, 128 * 256) then return false end',
         '''        local rowReady = clock()
        local expected = string.rep(row, 128) .. string.rep(black, 128 * 256)
        local built = clock()
        if pixels ~= expected then return false end
        local checked = clock()
        local p = phases[#phases]
        p[9], p[10], p[11] = rowReady-start, built-rowReady, checked-built'''),
        ('            local ok, result = pcall(sample, case, batch)', '''            local previous = #phases
            local ok, result = pcall(sample, case, batch)
            for tick = previous + 1, #phases do
                local p = phases[tick]
                p.name, p.iteration, p.tick = case.name, iteration, tick - previous
            end'''),
        ('    emit("FINISHED", #cases)', '''    for _, p in ipairs(phases) do
        if p.iteration > 2 then
            local values = {}
            for i = 1, #p do values[i] = string.format("%.6f", 1000 * p[i]) end
            emit("PHASE", p.name, p.iteration, p.tick, table.concat(values, "\\t"))
        end
    end
    emit("FINISHED", #cases)'''),
    ]
    world = '    local world = love.physics.newWorld(0, 0, false)'
    if source.count(world) != 2:
        raise ValueError('Expected two physics worlds')
    source = source.replace(world, '    local start = clock()\n' + world)
    for variable, ticks, result in [('step', 120, 'true'), ('tick', 60, 'count')]:
        edits.extend([
            (f'    for {variable} = 1, {ticks} do world:update(1 / 60) end', f'''    local built = clock()
    world:update(1 / 60)
    local first = clock()
    for {variable} = 2, {ticks} do world:update(1 / 60) end
    local stepped = clock()'''),
            (f'    world:destroy()\n    return {result}', f'''    local checked = clock()
    world:destroy()
    local done = clock()
    phases[#phases + 1] = {{built-start, first-built, stepped-first, checked-stepped, done-checked}}
    return {result}'''),
        ])
    for anchor, replacement in edits:
        if source.count(anchor) != 1:
            raise ValueError(f'Unexpected workload near {anchor!r}')
        source = source.replace(anchor, replacement)
    return source


def parse(text):
    frames = {name: [] for name in FRAMES}
    for line in text.splitlines():
        if not line.startswith('PHASE\t'):
            continue
        _, name, iteration, tick, *raw = line.split('\t')
        times = list(map(float, raw))
        if name not in COLUMNS:
            raise ValueError(f'Unknown workload {name}')
        fields = COLUMNS[name]
        if len(times) != len(fields) or not all(math.isfinite(t) and t >= 0 for t in times):
            raise ValueError(f'Invalid phase durations for {name}')
        sample, offset = divmod(len(frames[name]), FRAMES[name])
        if (int(iteration), int(tick)) != (sample + 3, offset + 1):
            raise ValueError(f'Unexpected frame for {name}')
        frames[name].append(times)
    for name, count in FRAMES.items():
        if len(frames[name]) != run.SAMPLES * count:
            raise ValueError(f'Incomplete phases for {name}')
    return frames


@contextmanager
def instrumented_game():
    # android/build.sh resolves its owner from the entry path. Generate the
    # diagnostic entry in the SDK's existing build directory so the normal
    # Android build and its lock belong to that same project.
    build = run.ROOT / 'build'
    build.mkdir(exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=build, prefix='render-phases-', suffix='.lua') as game:
        game.write(instrument(run.SOURCE.read_text(encoding='utf-8')).encode('utf-8'))
        game.flush()
        yield Path(game.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--platform', choices=['android', 'linux', 'wine', 'web'], default='android')
    parser.add_argument('--serial')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.wine = args.platform == 'wine'
    if args.platform == 'android':
        if not args.serial:
            parser.error('Android requires --serial')
        from android import prepare
    else:
        if args.serial:
            parser.error('--serial requires Android')
        if os.getenv('HARMONY_DESKTOP_RECOVERY') != '0' or not os.getenv('DISPLAY'):
            parser.error('Run under tools/private-display')
        if args.wine:
            args.platform = 'windows'
            from windows import prepare
        elif args.platform == 'web':
            from browser import prepare
        else:
            prepare = run.linux
    if args.output.exists():
        parser.error('Choose a fresh output path')
    measured = datetime.now(timezone.utc).isoformat(timespec='seconds')
    samples = {'love': [], 'zx': []}

    @wraps(prepare)
    @contextmanager
    def profile(folder, source, archive, options):
        with prepare(folder, source, archive, options) as (details, files, launch):
            files.update({'render_phases.py': Path(__file__), 'original.lua': run.SOURCE})

            def collect(runtime, pair):
                text, isolated = launch(runtime, pair)
                samples[runtime].append(parse(text))
                return text, isolated

            yield details, files, collect

    with tempfile.TemporaryDirectory() as tmp, instrumented_game() as source:
        report = run.measure(Path(tmp), profile, args, source=source)
    for row in report.pop('workloads'):
        if any('error' in batch for side in samples for batch in row[side]):
            raise ValueError(f"Failed workload: {row['name']}")
    report.update(measured=measured, unit='ms', columns=COLUMNS, phases=samples)
    with args.output.open('x') as output:
        json.dump(report, output, allow_nan=False)
        output.write('\n')
    print('Medians in ms per invocation or frame')
    for name, fields in COLUMNS.items():
        print(name, *fields)
        for side, pairs in samples.items():
            times = [frame for pair in pairs for frame in pair[name]]
            print(side, *(round(median(col), 4) for col in zip(*times)))


if __name__ == '__main__':
    main()
