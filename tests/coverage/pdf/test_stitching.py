"""Compare PDF stitching examples with Poppler at native page resolution."""
from pathlib import Path
import subprocess
import tempfile

from operators import solid, stitching
from run import HERE, MODULE, document


def examples():
    colors = ' '.join(map(solid, ['1 0 0', '0 1 0', '0 0 1']))
    steps = stitching(colors, '.25 .75', '0 1 1 0 0 1')
    ramp = '<< /FunctionType 2 /Domain [0 1] /N 1 /C0 [1 0 0] /C1 [0 0 1] >>'
    mirrored = stitching(f'{ramp} {ramp}', '.5', '0 1 1 0')
    for name, fn, samples in [
            ('quarter and half', steps.replace('.25 .75', '.25 .5'), '0 .249 .25 .251 .499 .5 .501 1'),
            ('quarter and three quarters', steps, '0 .249 .25 .251 .749 .75 .751 1'),
            ('reversed child', mirrored, '0 .1 .2 .3 .4 .5 .6 .7 .8 .9 1')]:
        values = samples.split()
        content = '/S cs ' + ' '.join(f'{x} scn {16*i} 0 16 24 re f' for i, x in enumerate(values))
        yield name, document(content, media=f'0 0 {16*len(values)} 24',
                             resources=f'/ColorSpace << /S [/Separation /Spot /DeviceRGB {fn}] >>')

    # The transitions lie between pixels and away from the reader's
    # regular 1/64 sampling grid. Any interpolation across them is visible.
    sharp = stitching(colors, '.2 .7', '0 1 1 0 0 1')
    for name, fn, domain in [('axial steps', sharp, '0 1'), ('reverse axis', sharp, '1 0'),
                             ('nested reverse', stitching(sharp, '', '1 0'), '0 1')]:
        yield name, document('/S sh', media='0 0 240 32',
                             resources=f'/Shading << /S << /ShadingType 2 /ColorSpace /DeviceRGB '
                                       f'/Coords [0 0 240 0] /Domain [{domain}] /Function {fn} >> >>')


def compare(probe, name, data):
    ppm = subprocess.check_output(['pdftoppm', '-singlefile', '-r', '72', '-'], input=data, timeout=10)
    magic, size, depth, expected = ppm.split(b'\n', 3)
    w, h = map(int, size.split())
    result = subprocess.check_output([probe, '0', str(max(w, h))], input=data, timeout=10)
    header, body = result.split(b'\n', 1)
    count, width, height, cols, rows, length = map(int, header.split())
    pixels = body[length:].split(b'\n', 1)[1]
    if ((magic, depth, count, width, height, cols, rows) != (b'P6', b'255', 2, w, h, w, h)
            or len(pixels) != len(expected) or len(expected) != 3*w*h):
        raise ValueError((header, size))
    different = 0
    transitions = {'axial steps': (48, 168), 'reverse axis': (72, 192), 'nested reverse': (72, 192)}
    for i in range(0, len(expected), 3):
        if name in transitions:
            # Check the analytic result even in the two columns where
            # Splash antialiases the transition between solid colors.
            x = i//3 % w
            lo, hi = transitions[name]
            rgb = ['ff0000', '00ff00', '0000ff']
            if name != 'axial steps':
                rgb.reverse()
            index = (x >= lo) + (x >= hi)
            if pixels[i:i+3].hex() != rgb[index]:
                raise ValueError((name, x, pixels[i:i+3].hex(), rgb[index]))
            if x in (lo, hi) and pixels[i:i+3] != expected[i:i+3]:
                # Only a blend of the two adjacent colors is admissible.
                channels = expected[i:i+3]
                unused = (set(range(3)) - {bytes.fromhex(c).index(255) for c in rgb[index-1:index+1]}).pop()
                if channels[unused] or not 254 <= sum(channels) <= 256:
                    raise ValueError((name, x, channels.hex()))
                different += 1
                continue
        # At exactly .75 the right-hand subfunction owns the input.
        # Some Poppler builds select green instead of blue for that swatch.
        if name == 'quarter and three quarters' and 80 <= i//3 % w < 96:
            if pixels[i:i+3] != bytes.fromhex('0000ff'):
                raise ValueError('Wrong interval at .75')
            if expected[i:i+3] == bytes.fromhex('00ff00'):
                different += 1
                continue
        if pixels[i:i+3] != expected[i:i+3]:
            raise ValueError((i//3 % w, i//3//w, pixels[i:i+3].hex(), expected[i:i+3].hex()))
    return f'{w*h-different} exact pixels, {different} boundary differences'


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', probe, *flags.split(), '-lm'], check=True)
        for name, data in examples():
            print(name, compare(probe, name, data))
