"""Independent geometry and pixel expectations for the native fixtures."""

from math import cos, radians, sin

from PIL import Image, ImageChops

SCOPE = (
    'Linux native ZX runners at 360 and 1080 px. Private Xvfb window pixels test '
    'CSS layout, transforms, clipping, SVG, typography, timed keyframes and a Three.js '
    'constructor scene on Ziran’s software OpenGL ES renderer. Native DOM Canvas 2D checks '
    'bitmap scan lines, not window compositing. Bounds describe painted pixels with '
    'exclusive right and bottom edges. Text uses DejaVu Sans Mono ink and spacing, '
    'not glyph-perfect matching. No browser, physical phone or full-page comparison.'
)


def bounds(image, color):
    # Compare the entire frame so a second copy at the original position, a
    # missing interior pixel or a leaked pixel outside the clip cannot pass.
    delta = ImageChops.difference(image, Image.new('RGB', image.size, color))
    mask = delta.convert('L', (1, 1, 1, 0)).point([255] + [0] * 255)
    return mask.getbbox(), mask.histogram()[255]


def edge_distance(box, degrees, x, y):
    """Distance from the center of pixel (x, y) to the nearest edge of BOX
    turned about its center, positive inside."""
    left, top, right, bottom = box
    angle = radians(degrees)
    dx = x + 0.5 - (left + right) / 2
    dy = y + 0.5 - (top + bottom) / 2
    along = dx * cos(angle) + dy * sin(angle)
    across = dy * cos(angle) - dx * sin(angle)
    return min((right - left) / 2 - abs(along), (bottom - top) / 2 - abs(across))


def runs(values):
    """Half-open spans of matching pixels or occupied rows/columns."""
    spans = []
    start = None
    for i, active in enumerate([*values, False]):
        if active and start is None:
            start = i
        elif not active and start is not None:
            spans.append((start, i))
            start = None
    return spans


class Cases:
    def __init__(self, width, results):
        self.width = width
        self.results = results

    def record(self, name, passed, detail):
        status = 'unresolved' if passed is None else 'pass' if passed else 'fail'
        self.results.append(dict(id=f'{name}-{self.width}px', status=status, detail=detail,
                                 backends={'native': status}))

    def rectangle(self, image, name, color, left, top, right, bottom):
        actual, count = bounds(image, color)
        expected = (left, top, right, bottom)
        area = (right - left) * (bottom - top)
        self.record(name, actual == expected and count == area,
                    f'{color} bounds {actual}, {count} pixels. Expected {expected}, {area} pixels.')

    def pixels(self, image, name, points):
        observed = []
        passed = True
        for x, y, color in points:
            rgb = image.getpixel((x, y))
            actual = '#%02x%02x%02x' % rgb
            observed.append(f'({x},{y}) {actual}' + (f' expected {color}' if actual != color else ''))
            passed &= actual == color
        self.record(name, passed, 'Pixels ' + ', '.join(observed))

    def mapped(self, image, name, color, box, degrees):
        """A box under a non-pixel-aligned transform. Pixels at least 1px inside
        its mapped edges are the fill and pixels 1px outside are white. Pixels
        whose centers lie on an edge are partly covered, so they blend both."""
        left, top, right, bottom = box
        reach = ((right - left) * abs(cos(radians(degrees))) +
                 (bottom - top) * abs(sin(radians(degrees)))) / 2 + 3
        tall = ((right - left) * abs(sin(radians(degrees))) +
                (bottom - top) * abs(cos(radians(degrees)))) / 2 + 3
        cx, cy = (left + right) / 2, (top + bottom) / 2
        fill = tuple(int(color[i:i + 2], 16) for i in (1, 3, 5))
        white = (255, 255, 255)
        inside = outside = edges = blends = 0
        wrong = []
        for y in range(int(cy - tall), int(cy + tall) + 1):
            for x in range(int(cx - reach), int(cx + reach) + 1):
                distance = edge_distance(box, degrees, x, y)
                rgb = image.getpixel((x, y))
                if distance >= 1:
                    inside += 1
                    if rgb != fill:
                        wrong.append((x, y, '#%02x%02x%02x' % rgb))
                elif distance <= -1:
                    outside += 1
                    if rgb != white:
                        wrong.append((x, y, '#%02x%02x%02x' % rgb))
                elif abs(distance) <= 0.2:
                    edges += 1
                    blends += rgb not in (fill, white) and all(
                        min(a, b) - 2 <= c <= max(a, b) + 2 for a, b, c in zip(fill, white, rgb))
        self.record(name + '-interior', not wrong,
                    f'{inside} interior and {outside} surrounding pixels, {len(wrong)} differ'
                    + (f', first {wrong[:3]}' if wrong else '')
                    + f'. Expected {color} 1px inside the mapped box {box} turned '
                    f'{degrees}° about its center and white 1px outside.')
        self.record(name + '-edge', edges > 0 and blends >= 0.9 * edges,
                    f'{blends} of {edges} pixels centered within 0.2px of an edge blend '
                    f'{color} with white. Expected antialiased edges, at least 90%.')

    def layout(self, image):
        w = self.width
        self.rectangle(image, 'flex-cross-axis-center', '#c13540', 12, 20, 52, 40)
        self.rectangle(image, 'flex-grow-between-gaps', '#127451', 60, 12, w - 76, 48)
        self.rectangle(image, 'flex-trailing-item', '#3166db', w - 68, 24, w - 12, 36)
        x, y = (188, 378) if w - 200 < 168 else (276, 350)
        self.rectangle(image, 'flex-wrap-row-gap', '#329c82', x, y, x + 80, y + 20)
        # 12px per edge, one 48px fixed column and two 6px gaps.
        fraction = (w - 84) // 3
        self.rectangle(image, 'grid-fixed-track', '#a04c21', 12, 68, 60, 88)
        self.rectangle(image, 'grid-one-fr', '#224488', 66, 68, 66 + fraction, 88)
        self.rectangle(image, 'grid-two-fr', '#bf1399', 72 + fraction, 68, w - 12, 88)
        self.rectangle(image, 'grid-column-span', '#00a888', 66, 94, w - 12, 118)
        color, extent = ('#3b7a22', w // 2) if w < 700 else ('#8145ab', w * 3 // 4)
        self.rectangle(image, 'media-query-percentage', color, 12, 140, 12 + extent, 156)
        self.rectangle(image, 'transform-translate', '#cc5511', 28, 202, 68, 222)
        self.rectangle(image, 'transform-rotate-center', '#54aa31', 130, 180, 150, 220)
        self.rectangle(image, 'transform-scale-origin', '#5555ee', 220, 190, 300, 220)
        # A 60 x 30 box at (140,500) turns 30° about its center (170,515).
        self.mapped(image, 'transform-rotate-30deg', '#e8a33d', (140, 500, 200, 530), 30)
        # scale(1.3) about the center (255,515) of a 50 x 30 box at (230,500)
        # puts its edges on half pixels: 65 x 39 from (222.5,495.5).
        self.mapped(image, 'transform-scale-fractional', '#6fc3df',
                    (222.5, 495.5, 287.5, 534.5), 0)
        self.rectangle(image, 'overflow-hidden', '#992266', 12, 260, 72, 320)
        white = '#ffffff'
        self.pixels(image, 'rounded-overflow-clip', [
            (102, 262, white), (157, 317, white), (130, 262, '#11aa99'), (104, 290, '#11aa99')])
        self.pixels(image, 'clip-path-circle', [
            (218, 290, '#cc7744'), (240, 290, '#cc7744'), (244, 290, white), (199, 271, white)])
        self.pixels(image, 'stacking-z-index', [
            (290, 270, '#b03030'), (310, 290, '#b03030'), (330, 310, '#3040b0')])
        # The 80 x 40 viewBox maps onto a 160 x 80 viewport at (12,350).
        self.rectangle(image, 'svg-viewbox-path', '#1177cc', 20, 360, 52, 420)
        self.pixels(image, 'svg-circle', [
            (92, 390, '#8822cc'), (114, 390, '#8822cc'), (118, 390, white), (73, 371, white)])
        self.pixels(image, 'svg-triangle', [
            (136, 378, '#227744'), (158, 390, '#227744'), (158, 378, white), (136, 416, white)])
        self.typography(image)
        # Direct text, a styled inline child, a block, and another styled run
        # must retain their order. Normal whitespace adds no anonymous blank
        # lines, and clipping each run must preserve its own color and offset.
        colors = ('#5e2385', '#a11848', '#194ba1', '#177542')
        boxes = [bounds(image, color)[0] for color in colors]
        good = all(boxes)
        if good:
            a, b, c, e = boxes
            good = (158 <= a[1] < 172 and 186 < a[3] <= 200
                    and 158 <= b[1] < b[3] <= 172
                    and 172 <= c[1] < c[3] <= 186
                    and 186 <= e[1] < e[3] <= 200
                    and a[0] == c[0] and b[0] > a[0] and e[0] > c[0])
        self.record('mixed-text-block-order', good,
                    f'Ink bounds A/D, B, C, E: {boxes}; expected inline A/B, '
                    'block C one 14px line later, and inline D/E after C.')

    def typography(self, image):
        # Threshold only the dark interior to ignore antialiasing at glyph edges.
        ink = image.convert('L').point([255 if v < 96 else 0 for v in range(256)])
        center = ink.crop((0, 450, self.width, 478))
        box = center.getbbox()
        columns = runs(center.getprojection()[0])
        centered = (box and abs(box[0] + box[2] - self.width) <= 3
                    and 44 <= box[2] - box[0] <= 48 and 13 <= box[3] - box[1] <= 17)
        self.record('text-align-center', bool(centered) and len(columns) == 4,
                    f'HHHH ink {box} in 28px line, {len(columns)} glyphs. '
                    f'Expected four glyphs centered at x={self.width // 2}, 44–48 by 13–17 px.')
        spaced = ink.crop((0, 490, self.width, 518))
        spans = runs(spaced.getprojection()[0])
        steps = [b[0] - a[0] for a, b in zip(spans, spans[1:])]
        self.record('text-letter-spacing', steps == [16, 16, 16],
                    f'Glyph advances {steps} px. Expected a 12px mono advance plus 4px spacing.')
        wrap = ink.crop((0, 530, 100, 600))
        lines = runs(wrap.getprojection()[1])
        words = [runs(wrap.crop((0, y1, wrap.width, y2)).getprojection()[0]) for y1, y2 in lines]
        passed = (len(lines) == 2 and lines[1][0] - lines[0][0] == 28 and words[0] == words[1]
                  and len(words[0]) == 4 and 12 <= words[0][0][0] < 16 and words[0][-1][1] <= 76)
        self.record('text-wrap-line-height', passed,
                    f'Ink rows {lines} from y=530, glyph counts {[len(word) for word in words]}. '
                    'Expected two aligned four-glyph words, 28px apart, inside x=[12,76).')
        # Six cells fit. Preserve two spaces between styled runs, clip the last
        # two letters and advance only once at the explicit CRLF.
        pre = ink.crop((124, 548, 244, 614))
        lines = runs(pre.getprojection()[1])
        letters = [runs(pre.crop((0, y1, pre.width, y2)).getprojection()[0]) for y1, y2 in lines]
        passed = (len(lines) == 2 and lines[1][0] - lines[0][0] == 28
                  and [len(row) for row in letters] == [4, 1] and letters[1][0] == letters[0][0]
                  and abs(letters[0][2][0] - letters[0][0][0] - 48) <= 1
                  and letters[0][-1][1] <= 72)
        self.record('text-pre-inline-clip', passed,
                    f'Ink rows {lines}, glyphs {letters}. Expected cells 0, 1, 4, 5 then cell 0.')
        # rotate(90deg) turns the 48 x 28 line at (290,616) about (314,630), so
        # the glyphs stack downwards and the ink keeps the line's measurements.
        turned = ink.crop((290, 596, 340, 664))
        box = turned.getbbox()
        glyphs = runs(turned.getprojection()[1])
        upright = (box and 13 <= box[2] - box[0] <= 17 and 44 <= box[3] - box[1] <= 48
                   and abs(290 + (box[0] + box[2]) / 2 - 314) <= 5
                   and abs(596 + (box[1] + box[3]) / 2 - 630) <= 3)
        self.record('transform-rotate-text', bool(upright) and len(glyphs) == 4,
                    f'Ink {box} in the crop from (290,596), {len(glyphs)} glyph rows. '
                    'Expected four glyphs stacked downwards, 13–17 by 44–48 px around (314,630).')

    def animation(self, frame, samples):
        self.rectangle(frame, 'animation-forwards-fill', '#006699', 12, 620, 132, 640)
        paused = {bounds(strip, '#dd2277') for _, strip in samples}
        self.record('animation-negative-delay-paused', paused == {((180, 0, 252, 20), 1440)},
                    f'Observed {len(paused)} distinct shapes across {len(samples)} frames at y=620, '
                    f'first bounds and area {bounds(samples[0][1], "#dd2277")}. '
                    'Expected constant [180,252) width at 50% progress, 1440 pink pixels.')
        sequence = []
        for elapsed, strip in samples:
            box, count = bounds(strip, '#006699')
            width = box[2] - 12 if box and box[:2] == (12, 0) and box[3] == 20 else 0
            sequence.append((elapsed, width if count == width * 20 else 0))
        values = [v for _, v in sequence]
        # The clock starts at first paint. Allow scheduling jitter but require
        # intermediate pixels and progression close to the 120 px/s slope.
        middle = [(t, v) for t, v in sequence if 35 <= v <= 109]
        rate = 0
        if len(middle) >= 2:
            rate = (middle[-1][1] - middle[0][1]) / (middle[-1][0] - middle[0][0])
        good = (values[0] == 24 and values[-1] == 120 and values == sorted(values)
                and len(middle) >= 4 and 100 <= rate <= 140)
        self.record('animation-linear-progress', good,
                    f'{len(values)} frames from {values[0]} to {values[-1]}px, '
                    f'{len(middle)} middle samples, {rate:.1f}px/s. Expected monotonic 24 to 120px '
                    'with at least four middle samples at 120 ±20px/s.')

    def canvas(self, lines):
        row, column, alpha = [bytes(map(int, line.split(','))) for line in lines]
        w = self.width
        if (len(row), len(column), len(alpha)) != (4 * w, 320, 128):
            raise RuntimeError('Invalid Canvas scan line lengths')
        blue = bytes((0, 0, 255, 255))
        red = bytes((255, 0, 0, 255))
        orange = bytes((255, 136, 0, 255))
        center = w // 2
        for axis, actual, start, end in [('x', row[:-64 * 4], center - 30, center + 30),
                                         ('y', column, 20, 60)]:
            expected = blue * start + red * (end - start) + blue * (len(actual) // 4 - end)
            spans = runs(actual[i:i + 4] == red for i in range(0, len(actual), 4))
            self.record('canvas-transform-clip-' + axis, actual == expected,
                        f'Red {axis} spans {spans}, expected [{start},{end}) on opaque blue. '
                        f'{sum(a != b for a, b in zip(actual, expected))} channel differences.')
        path = row[-64 * 4:]
        expected = orange * 16 + blue * 24 + orange * 16 + blue * 8
        self.record('canvas-evenodd-path', path == expected,
                    f'Right 64 pixels at y=40 contain {path.count(orange)} orange pixels. '
                    f'Expected orange/blue runs of 16/24/16/8, {sum(a != b for a, b in zip(path, expected))} channel differences.')
        mix = bytes((0, 128, 127, 255))
        expected = blue * 8 + mix * 4 + bytes(32) + mix * 4 + blue * 8
        self.record('canvas-restore-alpha-clear', alpha == expected,
                    f'RGBA at x=9 and 16 on y=16 are {tuple(alpha[36:40])} and {tuple(alpha[64:68])}. '
                    f'Expected {tuple(mix)} and transparent black, '
                    f'{sum(a != b for a, b in zip(alpha, expected))} channel differences across 32 pixels.')

    def scene(self, image):
        # Perspective focal length = (240 / 2) / tan(90deg / 2) = 120.
        # The front face is 3 units from the camera, the plane 4 units.
        cx = self.width // 2
        self.rectangle(image, 'three-projected-box', '#ff0000', cx, 80, cx + 80, 160)
        self.pixels(image, 'three-plane-and-depth', [
            (cx - 92, 120, '#0000ff'), (cx - 88, 120, '#00ff00'),
            (cx + 40, 120, '#ff0000'), (cx + 85, 120, '#00ff00'),
            (cx, 62, '#00ff00'), (cx, 58, '#0000ff')])

    def no_scene(self, detail):
        unavailable = 'EGL' in detail or 'OpenGL ES' in detail
        for case in ('three-projected-box', 'three-plane-and-depth'):
            self.record(case, None if unavailable else False, detail)
