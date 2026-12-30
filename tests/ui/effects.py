"""Check filter, mix-blend-mode and isolation, with Chromium as the reference.

The same cells are drawn in a Ziran window on a private display and in headless
Chromium, and the middle of every cell is compared.
Run: python3 tests/ui/effects.py [--shots DIRECTORY]. ZIRAN_X11_GPU=device draws them
with OpenGL instead of the CPU.
"""
import argparse
from pathlib import Path
import tempfile

import text_alpha as page

GROUND = 'background: rgba(25, 118, 210, 0.8)'
FILTERS = ('brightness(50%)', 'brightness(1.6)', 'contrast(0.4)', 'contrast(180%)',
           'grayscale(1)', 'grayscale(40%)', 'sepia(1)', 'sepia(0.5)', 'saturate(3)',
           'saturate(20%)', 'hue-rotate(90deg)', 'hue-rotate(-0.5rad)', 'invert(1)',
           'invert(30%)', 'opacity(0.4)', 'brightness(2) grayscale(1) opacity(50%)',
           'none')
MODES = ('normal', 'multiply', 'screen', 'overlay', 'darken', 'lighten', 'color-dodge',
         'color-burn', 'hard-light', 'soft-light', 'difference', 'exclusion', 'hue',
         'saturation', 'color', 'luminosity', 'plus-lighter')


def part(style, inner=''):
    return f'<div style="position: absolute; {style}">{inner}</div>'


BOX = 'left: 0; top: 0; width: 40px; height: 40px'
page.CELLS = (
    *((f'{GROUND}; filter: {value}', '') for value in FILTERS),
    *((f'background: #1976d2; mix-blend-mode: {mode}', '') for mode in MODES),
    *((f'{GROUND}; mix-blend-mode: {mode}', '') for mode in ('multiply', 'screen', 'hue')),
    (f'{GROUND}; mix-blend-mode: multiply; opacity: 0.5', ''),
    (f'{GROUND}; filter: invert(1); opacity: 0.5', ''),
    ('', part(f'{BOX}; background: #8bc34a')
     + part(f'{BOX}; background: #d32f2f; mix-blend-mode: multiply')),
    ('isolation: isolate', part(f'{BOX}; background: #1976d2; mix-blend-mode: multiply')),
    ('isolation: isolate', part(f'{BOX}; background: #8bc34a')
     + part(f'{BOX}; background: #d32f2f; mix-blend-mode: difference')),
    ('', part('left: 6px; top: 10px; width: 8px; height: 8px; background: #000;'
              ' filter: drop-shadow(2px 9px #d32f2f)')),
    ('', part('left: 6px; top: 6px; width: 12px; height: 12px; background: #000;'
              ' filter: drop-shadow(0 6px 3px rgba(211, 47, 47, 0.8))')),
    ('color: #1976d2', part('left: 6px; top: 6px; width: 12px; height: 8px; background: #000;'
                            ' filter: drop-shadow(0 10px)')),
    ('', part('left: 12px; top: 0; width: 28px; height: 40px; background: #000;'
              ' filter: blur(4px)')),
    ('', part('left: 14px; top: 0; width: 28px; height: 40px; background: #d32f2f;'
              ' filter: blur(3px) invert(1)')),
    ('', part('left: 0; top: 0; width: 20px; height: 20px; background: #000;'
              ' transform: translate(4px, 8px) scale(1.5); filter: blur(2px)')),
    ('', '<input id="chosen" value=""></input>'),
)
page.LINES = ()
# These cells are compared where their picture changes slowly, so within more.
SOFT = 'blur(', 'drop-shadow('

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep both pictures in this directory')
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='effects-') as directory:
        pictures = page.chromium(directory), page.ziran(directory)
        if options.shots:
            for picture in pictures:
                (Path(options.shots) / picture.name).write_bytes(picture.read_bytes())
        expected, actual = map(page.colors, pictures)
    wrong = [f'{style} {content}: {b}, Chromium {a}'
             for (style, content), a, b in zip(page.CELLS, expected, actual)
             if any(abs(p - q) > (8 if any(name in style + content for name in SOFT) else 3)
                    for p, q in zip(a, b))]
    assert not wrong, 'colors differ\n' + '\n'.join(wrong)
    print(f'PASS {len(expected)} effects match Chromium')
