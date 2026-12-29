"""Check actual scene bounds against CSS Sizing 3 and Transforms 1 geometry."""
import subprocess
import sys

# Initial position (20,30). The 100x60 content box gains 8px padding and
# 2px border on each side. Expected coordinates use direct point arithmetic.
base = 'width:100px;height:60px;padding:8px;border:2px solid red;'
cases = []
for prefix in ['', '-webkit-']:
    t = prefix + 'transform:'
    origin = prefix + 'transform-origin:'
    border = prefix + 'box-sizing:border-box;'
    for width, height, sizing in [(120, 80, ''), (100, 60, border)]:
        x, y = 20, 30
        for css, rect in [
            ('', (x, y, width, height)),
            (t + 'translate(50%,-25%)', (x + width//2, y - height//4, width, height)),
            (t + 'scale(2);' + origin + 'center 10px', (x - width//2, y - 10, 2*width, 2*height)),
            (t + 'scale(2);' + origin + 'bottom right', (x - width, y - height, 2*width, 2*height)),
            (t + 'rotate(90deg);' + origin + 'left top', (x - height, y, height, width)),
            (t + 'scale(2) translateX(25%);' + origin + '0 0', (x + width//2, y, 2*width, 2*height)),
            (t + 'translateX(25%) scale(2);' + origin + '0 0', (x + width//4, y, 2*width, 2*height)),
            (t + 'translateX(4px);' + t + 'translate(9)', (x + 4, y, width, height)),
            (t + 'translateX(4px);' + t + 'none scale(2)', (x + 4, y, width, height)),
            (t + 'rotate(0) translateY(7px)', (x, y + 7, width, height)),
        ]:
            cases.append((base + sizing + css, rect))
# CSS 2.2 §11.1.2 offsets are from the top and left border edges.
for positioning in ['absolute', 'fixed']:
    prefix = base + 'position:' + positioning + ';clip:'
    for value, rect in [
        ('rect(5px, 90px, 55px, 10px)', (30, 35, 80, 50)),
        ('rect(auto 50px auto 5px)', (25, 30, 45, 80)),
        ('rect(-5px,auto,40px,-10px)', (20, 30, 120, 40)),
        ('rect(5px,10px,60px,40px)', (60, 35, 0, 55)),
        ('rect(5px,90px,55px,10px);clip:auto', (20, 30, 120, 80)),
        ('rect(5px,90px,55px,10px);clip:rect(5%,auto,5px,0)', (30, 35, 80, 50)),
        ('rect(5px,90px,55px,10px);transform:translateX(12px)', (42, 35, 80, 50)),
        ('rect(5px,90px,55px,10px);transform:scale(2);transform-origin:0 0', (40, 40, 160, 100)),
    ]:
        cases.append((prefix + value, rect))
for positioning in ['static','relative']:
    cases.append((base + 'position:' + positioning + ';clip:rect(0,20px,10px,0)', (20,30,120,80)))
# CSS Transforms 1 §6. The reference box affects the transform, never the
# painted rectangle itself. Resolve offsets and dimensions independently.
for sizing, w, h in [('', 120, 80), ('box-sizing:border-box;', 100, 60)]:
    for box in ['content-box', 'fill-box', 'border-box', 'stroke-box', 'view-box']:
        inset = 10 if box in ('content-box', 'fill-box') else 0
        rw, rh = w - 2*inset, h - 2*inset
        prefix = base + sizing + 'transform-box:' + box + ';'
        for css, rect in [
            ('transform:translate(50%,50%)', (20 + rw//2, 30 + rh//2, w, h)),
            ('transform:scale(2);transform-origin:5px 8px', (15-inset, 22-inset, 2*w, 2*h)),
            ('transform:scale(2);transform-origin:right bottom', (20-w+inset, 30-h+inset, 2*w, 2*h)),
            ('transform:translateX(150px) rotate(90deg) translate(50%,50%);transform-origin:0 0',
             (170 + 2*inset - h - rh//2, 30 + rw//2, h, w)),
        ]:
            cases.append((prefix + css, rect))
for value, x, y in [('content-box', 70, 60), ('content-box;transform-box:padding-box', 70, 60),
                    ('content-box;transform-box:initial', 80, 70),
                    ('content-box;transform-box:unset', 80, 70), ('var(--box)', 70, 60)]:
    cases.append((base + '--box:fill-box;transform-box:' + value + ';transform:translate(50%,50%)',
                  (x, y, 120, 80)))
# The asymmetric content center is (88, 66) in scene coordinates.
cases.append((base + 'padding:4px 0 12px 16px;transform-box:content-box;transform:scale(2)',
              (-48, -6, 240, 160)))
# CSS Shapes 1 §3.1. Coordinates below use the 120x80 border box.
for value, rect in [
    ('inset(10px)', (30, 40, 100, 60)),
    ('inset(25% 10%)', (32, 50, 96, 40)),
    ('inset(5px 10% 15px)', (32, 35, 96, 60)),
    ('inset(10% 25% 20% 5%)', (26, 38, 84, 56)),
    ('inset(-10px 10px 0 -8px)', (20, 30, 110, 80)),
    ('inset(75% 0 50%)', (20, 78, 120, 0)),
    ('circle(500px at center);clip-path:inset(10px)', (30, 40, 100, 60)),
    ('inset(10px);clip-path:circle(500px at center)', (20, 30, 120, 80)),
    ('inset(10px);clip-path:circle(5px at bogus)', (30, 40, 100, 60)),
    ('inset(10px);clip-path:none', (20, 30, 120, 80)),
    ('inset(10px);clip-path:initial', (20, 30, 120, 80)),
    ('inset(10px);clip-path:inset(3)', (30, 40, 100, 60)),
    ('inset(10px);clip-path:inset(2px 3px 4px 5px 6px)', (30, 40, 100, 60)),
    ('inset(10px);position:absolute;clip:rect(5px,80px,40px,0)', (30, 40, 70, 30)),
    ('rect(10px 80px 50px 5px)', (25, 40, 75, 40)),
    ('rect(auto 50% auto 10%)', (32, 30, 48, 80)),
    ('rect(25% auto 75% auto)', (20, 50, 120, 40)),
    ('rect(auto auto auto auto)', (20, 30, 120, 80)),
    ('xywh(10px 5px 80px 60px)', (30, 35, 80, 60)),
    ('xywh(10% 25% 50% 50%)', (32, 50, 60, 40)),
    ('xywh(-10px 10px 50px 100px)', (20, 40, 40, 70)),
    ('xywh(5px 10px 0 50px)', (25, 40, 0, 50)),
    ('inset(10px);clip-path:xywh(0 0 -5px 4px)', (30, 40, 100, 60)),
]:
    x, y, w, h = rect
    # app_transform_extent canonicalizes any zero-area group to an empty box.
    scaled = (2*x-20, 2*y-30, 2*w, 2*h) if w and h else (0, 0, 0, 0)
    for transform, want in [('', rect), (';transform:translate(20px,10px)', (x+20,y+10,w,h)),
                            (';transform:scale(2);transform-origin:0 0', scaled)]:
        cases.append((base + 'clip-path:' + value + transform, want))
# CSS Masking 1 §5.1. Reference edges computed independently from the
# fixture's 2px border, TRBL padding 4/0/12/16 and margins 6/8/14/12.
fixture = base + 'padding:4px 0 12px 16px;margin:6px 8px 14px 12px;clip-path:'
circles = {}
for box, (x,y,w,h) in [
    ('margin-box', (8,24,140,100)), ('border-box', (20,30,120,80)),
    ('padding-box', (22,32,116,76)), ('content-box', (38,36,100,60)),
    ('fill-box', (38,36,100,60)), ('stroke-box', (20,30,120,80)),
    ('view-box', (20,30,120,80)),
]:
    cases.append((fixture + box, (20,30,120,80) if box == 'margin-box' else (x,y,w,h)))
    for shape in ['inset(25%)', 'rect(25% 75% 75% 25%)', 'xywh(25% 25% 50% 50%)']:
        for value in [shape + ' ' + box, box + ' ' + shape]:
            left, top = x+w//4, y+h//4
            cases.append((fixture + value, (left,top,w//2,h//2)))
            cases.append((fixture + value + ';transform:scale(2);transform-origin:0 0',
                          (2*left-20,2*top-30,w,h)))
    for value in [box + ' circle(9px at 25% 25%)', 'circle(9px at 25% 25%) ' + box]:
        circles[fixture + value] = (x+w//4,y+h//4,9)
        cases.append((fixture + value, (20,30,120,80)))
for value, want in [
    ('content-box inset(1.25px 2.75px 3.5px 4.25px)', (42,37,93,56)),
    ('rect(2.5% 87.5% 97.5% 12.5%) padding-box', (37,34,87,72)),
    ('xywh(1.25px 2.75px 10.5px 20.5px) content-box', (39,39,11,20)),
    ('content-box inset(-0.5px)', (37,35,102,62)),
    ('content-box;clip-path:padding-box border-box', (38,36,100,60)),
    ('content-box;clip-path:none padding-box', (38,36,100,60)),
    ('content-box;clip-path:inset(0) bogus', (38,36,100,60)),
    ('content-box;clip-path:initial', (20,30,120,80)),
]:
    cases.append((fixture + value, want))
# 10% of the normalized content diagonal is 8.246px. The scene stores
# the enclosing integer circle bounds, so the resulting radius is 9px.
css = fixture + 'circle(10% at center) content-box'
circles[css] = (88,66,9)
cases.append((css, (20,30,120,80)))
cases.append((fixture + 'margin-box;margin:-3px -4px -5px -6px', (26,33,110,72)))
rounds = {}
# CSS Backgrounds 3 §4.2. The padding and content arcs share the border
# arc's center, with 2px and 10px respectively removed from its radius.
for box, rect, r in [
    ('border-box', (20,30,120,80), 22), ('padding-box', (22,32,116,76), 20),
    ('content-box', (30,40,100,60), 12), ('fill-box', (30,40,100,60), 12),
    ('stroke-box', (20,30,120,80), 22), ('view-box', (20,30,120,80), 22),
    ('margin-box', (20,30,120,80), 22),
]:
    for suffix, scale, tx, ty in [('',1,0,0), (';transform:translate(9px,7px)',1,9,7),
                                  (';transform:scale(2);transform-origin:0 0',2,-20,-30)]:
        css = base + 'border-radius:22px;clip-path:' + box + suffix
        x,y,w,h = rect
        want = (scale*x+tx,scale*y+ty,scale*w,scale*h)
        rounds[css] = want + (scale*r,)
        cases.append((css, want))
for style, rect, r in [
    ('width:60px;border-radius:50%;clip-path:border-box', (20,30,80,80), 40),
    ('width:60px;clip-path:inset(0 round 25%)', (20,30,80,80), 20),
    ('width:60px;clip-path:inset(0 round 75%)', (20,30,80,80), 40),
    ('border-radius:99px;clip-path:border-box', (20,30,120,80), 40),
    ('border-radius:6px;clip-path:content-box', (30,40,100,60), 0),
    ('border-radius:22px;clip-path:inset(0) border-box', (20,30,120,80), 0),
    ('clip-path:inset(10px round 14px)', (30,40,100,60), 14),
    ('clip-path:rect(10px 110px 70px 10px round 14px)', (30,40,100,60), 14),
    ('clip-path:xywh(10px 10px 100px 60px round 14px)', (30,40,100,60), 14),
    ('clip-path:content-box inset(5px round 99px)', (35,45,90,50), 25),
    ('clip-path:inset(5px round 10px) padding-box', (27,37,106,66), 10),
    ('clip-path:inset(0 round 12px);clip-path:inset(0 round -1px)', (20,30,120,80), 12),
    ('clip-path:inset(0 round 12px);clip-path:inset(0)', (20,30,120,80), 0),
]:
    rounds[base + style] = rect + (r,)
    cases.append((base + style, rect))
css = base + 'margin:4px;border-radius:24px;clip-path:margin-box'
rounds[css] = (16,26,128,88,28)
cases.append((css, (20,30,120,80)))
# A second rectangular clip must not move the corner centers.
css = base + 'position:absolute;clip:rect(0,100px,80px,0);clip-path:inset(0 round 20px)'
rounds[css] = (20,30,120,80,20)
cases.append((css, (20,30,100,80)))

controls = len(cases)
arcs = {}
# CSS Backgrounds 3 §4.5. Each pair is the used horizontal and vertical
# radius, clockwise from top left. The 120x80 box loses 10px per side
# for its content. Oversize radii all shrink by the same limiting ratio.
for style, rect, radii in [
    ('border-radius:30px 12px 18px 6px;clip-path:border-box', (20,30,120,80), (30,30,12,12,18,18,6,6)),
    ('border-radius:30px 12px 18px 6px;clip-path:content-box', (30,40,100,60), (20,20,2,2,8,8,0,0)),
    ('border-radius:25% 10% 15% 5%;clip-path:padding-box', (22,32,116,76), (28,18,10,6,16,10,4,2)),
    ('border-radius:120px 40px 60px 40px;clip-path:border-box', (20,30,120,80), (60,60,20,20,30,30,20,20)),
    ('padding:4px 0 12px 16px;border-radius:24px;clip-path:content-box', (38,36,100,60), (6,18,22,18,22,10,6,10)),
    ('clip-path:inset(0 round 30px 10px)', (20,30,120,80), (30,30,10,10,30,30,10,10)),
    ('clip-path:rect(0 100% 100% 0 round 30px 10px 20px)', (20,30,120,80), (30,30,10,10,20,20,10,10)),
    ('clip-path:xywh(10px 10px 100px 60px round 20% 10% 30% 0)', (30,40,100,60), (20,12,10,6,30,18,0,0)),
    ('clip-path:content-box inset(0 round 80% 120% 40% 20% / 20% 40% 60% 80%)', (30,40,100,60), (40,6,60,12,20,18,10,24)),
    ('clip-path:inset(0 round 30px 0 10px 15px / 15px 12px 20px 30px)', (20,30,120,80), (30,15,0,12,10,20,15,30)),
    ('clip-path:inset(0 round 75px 5px 0 5px)', (20,30,120,80), (75,75,5,5,0,0,5,5)),
    ('clip-path:inset(0 round 0 12.5px 8px 16.5px)', (20,30,120,80), (0,0,12.5,12.5,8,8,16.5,16.5)),
    ('clip-path:inset(10px round 12px 20% 5px 10%/10% 9px 25% 6px)', (30,40,100,60), (12,6,20,9,5,15,10,6)),
    ('clip-path:inset(0 round 120px 40px 60px 40px)', (20,30,120,80), (60,60,20,20,30,30,20,20)),
    ('clip-path:inset(0 round 25%)', (20,30,120,80), (30,20,30,20,30,20,30,20)),
    ('clip-path:inset(0 round 18px 6px);clip-path:inset(0 round 1px -1px)', (20,30,120,80), (18,18,6,6,18,18,6,6)),
]:
    for suffix, scale, tx, ty in [('',1,0,0), (';transform:translate(7px,9px)',1,7,9),
                                  (';transform:scale(2);transform-origin:0 0',2,-20,-30)]:
        css = base + style + suffix
        x,y,w,h = rect
        want = (scale*x+tx,scale*y+ty,scale*w,scale*h)
        rounds[css] = want + (-1,)
        arcs[css] = tuple(scale*r for r in radii)
        cases.append((css, want))

def run(binary, scenes):
    args = [binary]
    for css, want in scenes:
        reference = want + circles.get(css, (0,0,0)) + rounds.get(css, (0,0,0,0,0))
        extra = ':' + ' '.join(map(str, arcs[css])) if css in arcs else ''
        args.extend([css, ' '.join(map(str, reference)) + extra])
    return subprocess.check_output(args, text=True).splitlines()

if len(sys.argv) == 3:
    import os
    import resource
    import statistics
    os.environ['CSS_GEOMETRY_TIMING'] = '1'
    for label, scenes in [('controls', cases[:controls]), ('corner cases', cases[controls:])]:
        samples = [[], []]
        draws = [[], []]
        hits = [[], []]
        expected = [' '.join(map(str, want + (0,))) for _, want in scenes]
        for trial in range(5):
            for index in ([1,0] if trial % 2 else [0,1]):
                start = resource.getrusage(resource.RUSAGE_CHILDREN).ru_utime
                result = run(sys.argv[index+1], scenes)
                elapsed = resource.getrusage(resource.RUSAGE_CHILDREN).ru_utime - start
                draw, hit = map(float, result.pop().split())
                draws[index].append(draw)
                hits[index].append(hit)
                if index or label == 'controls':
                    assert result == expected
                samples[index].append(elapsed * 1000)
        print(len(scenes), label, 'median user CPU ms', *(round(statistics.median(s), 3) for s in samples))
        print('raster median CPU ms', *(round(statistics.median(s), 3) for s in draws))
        print('hit median CPU ms', *(round(statistics.median(s), 3) for s in hits))
    del os.environ['CSS_GEOMETRY_TIMING']
rows = run(sys.argv[-1], cases)
assert len(rows) == len(cases)
errors = [(css, want, row) for (css, want), row in zip(cases, rows)
          if tuple(map(int, row.split())) != (*want, 0)]
print(len(cases), 'scene bounds and', len(rows)*320*240, 'pixels and hit tests,', len(errors), 'mismatches', errors[:3])
overlaps = [(css, want) for css, want in cases[controls:] if 'transform:scale(' in css]
# Nearly flat and nearly vertical arcs put very different bounds on the
# same scanline. Keep these stress cases outside the timed populations.
for rx, ry in [(59, 3), (4, 39), (58, 39)]:
    css = base + f'clip-path:inset(0 round {rx}px / {ry}px);transform:scale(2);transform-origin:0 0'
    arcs[css] = (2 * rx, 2 * ry) * 4
    overlaps.append((css, (20,30,240,160)))
for css, want in overlaps:
    rounds[css] = want + (-2,)
results = run(sys.argv[-1], overlaps)
assert results == [' '.join(map(str, want + (0,))) for _, want in overlaps], results
print(len(overlaps), 'overlapping curved masks passed')
sys.exit(bool(errors))
