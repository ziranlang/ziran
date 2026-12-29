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
rows = subprocess.check_output([sys.argv[1], *(css for css, _ in cases)], text=True).splitlines()
assert len(rows) == len(cases)
errors = [(css, want, row) for (css, want), row in zip(cases, rows)
          if tuple(map(int, row.split())) != (*want, 0)]
print(len(cases), 'scene bounds and', len(rows)*320*240, 'pixels,', len(errors), 'mismatches', errors[:3])
sys.exit(bool(errors))
