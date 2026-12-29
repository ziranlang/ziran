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
rows = subprocess.check_output([sys.argv[1], *(css for css, _ in cases)], text=True).splitlines()
assert len(rows) == len(cases)
errors = [(css, want, row) for (css, want), row in zip(cases, rows)
          if tuple(map(int, row.split())) != (*want, 0)]
print(len(cases), 'scene bounds and', len(rows)*320*240, 'pixels and hit tests,', len(errors), 'mismatches', errors[:3])
sys.exit(bool(errors))
