"""Time verified PDF image and shading reads."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import zlib

from operators import stream
from run import HERE, MODULE, document

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compare', help='PDF commit with matching reader headers for alternating page reads')
modes = parser.add_mutually_exclusive_group()
modes.add_argument('--lab', type=Path, help='PDF.js issue2761.pdf for a direct Lab image benchmark')
modes.add_argument('--calibrated', type=Path, help='768x512 RGB photograph for calibrated color checks')
modes.add_argument('--bilevel', action='store_true', help='Flate-compressed one-bit TIFF-predicted scan')
modes.add_argument('--optional-usage', action='store_true', help='512 tiles with automatic layer states')
modes.add_argument('--optional-dense', action='store_true', help='512-tile layer work-limit regression')
modes.add_argument('--optional', action='store_true', help='Layer membership checks on a tiled plan')
modes.add_argument('--groups', action='store_true', help='Layered chart and isolated knockout control')
modes.add_argument('--soft-mask', action='store_true', help='Chart under alpha and luminosity masks')
modes.add_argument('--transfer', action='store_true', help='RGB image with per-channel transfer curves')
modes.add_argument('--components', action='store_true', help='Three 4096-sample discrete color scales')
modes.add_argument('--stitching', action='store_true', help='256 discrete bands in a stitched axial shading')
modes.add_argument('--gradient', action='store_true', help='Two columns of clipped sampled gradient bars')
modes.add_argument('--separation', action='store_true', help='Mixed page with an exponential spot tint map')
modes.add_argument('--mixed', action='store_true', help='Run only the mixed indexed page benchmark')
args = parser.parse_args()

pixels = bytes(range(256)) * 16384
scan = (b'<< /Type /XObject /Subtype /Image /Width 2048 /Height 2048 '
        b'/ColorSpace /DeviceGray /BitsPerComponent 8 /Length 4194304 >>\nstream\n'
        + pixels + b'\nendstream')
data = document('2048 0 0 2048 0 0 cm /Scan Do', media='0 0 2048 2048',
                resources='/XObject << /Scan 8 0 R >>', extra=[scan])
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'scan'
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
    subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'benchmark.c', MODULE / 'reader.c',
                    '-o', exe, *flags.split(), '-lm'], check=True)
    if args.compare:
        baseline = Path(tmp) / 'baseline'
        revision = subprocess.check_output(['git', '-C', MODULE, 'rev-parse', '--verify', '--end-of-options',
                                            args.compare + '^{commit}'], text=True).strip()
        subprocess.run(['git', '-C', MODULE, 'diff', '--exit-code', '--quiet', revision, '--', '*.h', '*.inc', ':(exclude)dictionary.h'],
                       check=True)
        source = subprocess.check_output(['git', '-C', MODULE, 'show', revision + ':reader.c'])
        # Include the matching stream decoder first. Its include guard
        # prevents a later include from using the working-tree decoder.
        source = subprocess.check_output(['git', '-C', MODULE, 'show', revision + ':dictionary.h']) + b'\n' + source
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'benchmark.c', '-x', 'c', '-',
                        '-o', baseline, *flags.split(), '-lm'], input=source, check=True)

    def compare(mode, pdf, *files):
        if not args.compare:
            subprocess.run([exe, mode, *files], input=pdf, check=True)
            return
        for batch in range(6):
            order = (baseline, exe) if batch % 2 == 0 else (exe, baseline)
            for binary in order:
                print(batch + 1, 'before' if binary == baseline else 'after', end=' ', flush=True)
                subprocess.run([binary, mode, *files, 'once'], input=pdf, check=True)

    if args.bilevel:
        # Each line shifts a two-tone hatch by one pixel. Differences
        # restart at each row, with no delta against the previous line.
        def row(y):
            levels = [((x + y) // 16) & 1 for x in range(2048)]
            deltas = ''.join(str(a ^ b) for a, b in zip(levels, [0] + levels))
            return int(deltas, 2).to_bytes(256, 'big')

        raw = b''.join(row(i) for i in range(32))*64
        image = stream('/Type /XObject /Subtype /Image /Width 2048 /Height 2048 '
                       '/BitsPerComponent 1 /ColorSpace /DeviceGray /Filter /FlateDecode '
                       '/DecodeParms << /Predictor 2 /BitsPerComponent 1 /Columns 2048 >>',
                       zlib.compress(raw).decode('latin1'))
        page = document('2048 0 0 2048 0 0 cm /Scan Do', media='0 0 2048 2048',
                        resources='/XObject << /Scan 8 0 R >>', extra=[image])
        compare('bilevel', page)
        raise SystemExit(0)

    if args.optional or args.optional_dense or args.optional_usage:
        # Each floor has a 16-layer composite. Leave one layer disabled on
        # alternating floors, and reuse each composite across the row.
        groups = [f'<< /Type /OCG /Name (Layer {i}) >>'.encode() for i in range(512)]
        refs = [f'{i+8} 0 R' for i in range(512)]
        off = ' '.join(refs[31::32])
        catalog = '/OCProperties << /OCGs [' + ' '.join(refs) + f'] /D << /OFF [{off}] >> >>'
        if args.optional_usage:
            groups = [(f'<< /Type /OCG /Name (Layer {i}) /Intent [/Design /View] '
                       f'/Usage << /View << /ViewState /{"OFF" if i%32 == 31 else "ON"} >> '
                       '/Zoom << /min 1 /max 2 >> >> >>').encode() for i in range(512)]
            targets = '[' + ' '.join(refs) + ']'
            catalog = (f'/OCProperties << /OCGs {targets} /D << /BaseState /OFF '
                       f'/AS [<< /Event /View /Category [/View /Zoom] /OCGs {targets} >>] >> >>')
        memberships = [('/F%d << /Type /OCMD /P /AllOn /OCGs [' % i +
                        ' '.join(refs[i*16:i*16+16]) + '] >>') for i in range(32)]
        step = 64 if args.optional else 32
        marks = [f'/OC /F{y} BDC {x} {16*y} {step-2} 14 re f EMC'
                 for y in range(32) for x in range(0, 512, step)]
        page = document(' '.join(marks), media='0 0 512 512', catalog=catalog, extra=groups,
                        resources='/Properties << ' + ' '.join(memberships) + ' >>')
        compare('optional' if args.optional else 'optional-dense', page)
        raise SystemExit(0)

    if args.groups:
        # Page-coordinate layers with a common viewport. Each layer carries
        # an observed bar and an overlapping forecast under Multiply.
        for mode, flag in [('layers', 'false'), ('knockout', 'true')]:
            forms = []
            for i in range(64):
                x, h = i*8, 80+i*53%420
                forms.append(stream('/Type /XObject /Subtype /Form /BBox [0 0 512 512] '
                                    f'/Group << /S /Transparency /I {flag} /K {flag} >> '
                                    '/Resources << /ExtGState << /F << /ca .6 /BM /Multiply >> >> >>',
                                    f'/F gs 1 0 0 rg {x} 0 5 {h} re f 0 0 1 rg {x+2} 0 5 256 re f'))
            names = ' '.join(f'/L{i} {8+i} 0 R' for i in range(64))
            marks = ' '.join(f'/L{i} Do' for i in range(64))
            page = document('0 1 0 rg 0 0 512 512 re f ' + marks, media='0 0 512 512',
                            resources=f'/XObject << {names} >>', extra=forms)
            compare(mode, page)
        raise SystemExit(0)

    if args.soft_mask:
        from test_transfer import SQUARE

        bars = ' '.join(f'{4*i} 0 3 {128+i*37%385} re f' for i in range(128))
        for kind in ('Alpha', 'Luminosity'):
            bands = []
            states = []
            for i, level in enumerate(('0', '.2', '.6', '1')):
                states.append(f'/A{i} << /ca {level} >>')
                paint = f'/A{i} gs' if kind == 'Alpha' else f'{level} g'
                bands.append(f'{paint} 0 {128*i} 512 128 re f')
            group = stream('/Type /XObject /Subtype /Form /BBox [0 0 512 512] '
                           '/Group << /S /Transparency /CS /DeviceRGB /I true >> '
                           '/Resources << /ExtGState << ' + ' '.join(states) + ' >> >>', ' '.join(bands))
            resources = f'/ExtGState << /G << /SMask << /S /{kind} /G 8 0 R /TR {SQUARE} >> >> >>'
            page = document('/G gs ' + bars, media='0 0 512 512', resources=resources, extra=[group])
            compare(kind, page)
        raise SystemExit(0)

    if args.transfer:
        from test_transfer import IDENTITY, INVERT, SQUARE

        raw = bytes(c & 255 for y in range(512) for x in range(512) for c in (x, y, x+y))
        image = stream('/Type /XObject /Subtype /Image /Width 512 /Height 512 '
                       '/BitsPerComponent 8 /ColorSpace /DeviceRGB', raw.decode('latin1'))
        resources = (f'/ExtGState << /G << /TR2 [{SQUARE} {INVERT} {IDENTITY} {IDENTITY}] >> >> '
                     '/XObject << /Scan 8 0 R >>')
        page = document('/G gs 512 0 0 512 0 0 cm /Scan Do', media='0 0 512 512',
                        resources=resources, extra=[image])
        compare('transfer', page)
        raise SystemExit(0)

    if args.components:
        # 12-bit lookup tables quantized to 16 elevation ranges.
        colors = [(17*i, 34*min(i, 15-i), 255-17*i) for i in range(16)]
        tables = [stream('/FunctionType 0 /Domain [0 1] /Range [0 1] /Size [4096] '
                         '/BitsPerSample 8 /Filter /FlateDecode',
                         zlib.compress(b''.join(bytes([c[j]])*256 for c in colors)).decode('latin1'))
                  for j in range(3)]
        resources = ('/Shading << /Scale << /ShadingType 2 /ColorSpace /DeviceRGB '
                     '/Coords [0 0 512 0] /Function [8 0 R 9 0 R 10 0 R] >> >>')
        page = document('/Scale sh', media='0 0 512 512', resources=resources, extra=tables)
        compare('components', page)
        raise SystemExit(0)

    if args.stitching:
        colors = ('1 0 0', '0 1 0', '0 0 1', '1 1 0')
        solids = [f'<< /FunctionType 2 /Domain [0 1] /N 1 /C0 [{c}] /C1 [{c}] >>'.encode() for c in colors]
        bounds = ' '.join(map(str, range(1, 256)))
        parts = ' '.join(f'{9+i%4} 0 R' for i in range(256))
        fn = (f'<< /FunctionType 3 /Domain [0 256] /Functions [{parts}] /Bounds [{bounds}] '
              '/Encode [' + '0 1 '*256 + '] >>').encode()
        resources = ('/Shading << /Bands << /ShadingType 2 /ColorSpace /DeviceRGB '
                     '/Coords [0 0 512 0] /Domain [0 256] /Function 8 0 R >> >>')
        page = document('/Bands sh', media='0 0 512 512', resources=resources, extra=[fn, *solids])
        compare('stitching', page)
        raise SystemExit(0)

    if args.gradient:
        # A shared 257-entry color scale with a triangular green peak.
        table = bytes(v for i in range(257) for v in (min(i, 255), min(255, 2*min(i, 256-i)), max(0, 255-i)))
        fn = stream('/FunctionType 0 /Domain [0 1] /Range [0 1 0 1 0 1] /Size [257] '
                    '/BitsPerSample 8 /Filter /FlateDecode', zlib.compress(table).decode('latin1'))
        resources = ('/Shading << /Bar << /ShadingType 2 /ColorSpace /DeviceRGB '
                     '/Coords [.5 0 256.5 0] /Function 8 0 R /Extend [true true] >> >>')
        bars = [f'q 1 0 0 1 {col*256} {508-4*row} cm 0 0 {64+(row*17+col*53)%192} 3 re W n /Bar sh Q'
                for row in range(128) for col in range(2)]
        bars.append('BT /F1 12 Tf 3 Tr 16 16 Td (Elevation) Tj ET')
        page = document(' '.join(bars), media='0 0 512 512', resources=resources, extra=[fn])
        compare('gradient', page)
        raise SystemExit(0)

    if args.lab:
        from test_lab import source

        indices, lut, palette = source(args.lab.read_bytes())
        reference = Path(tmp) / 'lab.rgb'
        reference.write_bytes(b''.join(palette[i] for i in indices))
        triples = b''.join(lut[3*i:3*i+3] for i in indices)
        plane = stream('/Type /XObject /Subtype /Image /Width 298 /Height 302 /BitsPerComponent 8 '
                       '/ColorSpace [/Lab << /WhitePoint [.9642 1 .8249] /Range [-128 127 -128 127] >>] '
                       '/Filter /FlateDecode', zlib.compress(triples).decode('latin1'))
        page = document('298 0 0 302 0 0 cm /Plot Do', media='0 0 298 302',
                        resources='/XObject << /Plot 8 0 R >>', extra=[plane])
        compare('lab', page, reference)
        raise SystemExit(0)

    if args.calibrated:
        from PIL import Image
        from cal_reference import encode
        from hashlib import sha256

        with Image.open(args.calibrated) as photo:
            if photo.size != (768, 512) or photo.mode != 'RGB':
                raise ValueError('Expected a 768 by 512 RGB photograph')
            rgb = photo.tobytes()
            gray = photo.convert('L').tobytes()[:768*256]
        # With sRGB primaries and their D65 white the XYZ round trip cancels.
        # The oracle only needs independent scalar gamma and sRGB encoding.
        table = bytes(encode((i/255)**2.2) for i in range(256))
        mono = bytes(encode((i/255)**1.8) for i in range(256))
        expected = rgb.translate(table) + b''.join(bytes([v])*3 for v in gray.translate(mono))
        reference = Path(tmp) / 'expected.rgb'
        reference.write_bytes(expected)
        print('Expected RGB SHA256', sha256(expected).hexdigest(), flush=True)
        spec = '/Type /XObject /Subtype /Image /Width 768 /BitsPerComponent 8 /Filter /FlateDecode '
        color = stream(spec + '/Height 512 /ColorSpace [/CalRGB << /WhitePoint [.950455927052 1 1.089057750760] '
                       '/Gamma [2.2 2.2 2.2] /Matrix [.412390799266 .212639005872 .019330818716 '
                       '.357584339384 .715168678768 .119194779795 .180480788402 .072192315361 .950532152250] >>]',
                       zlib.compress(rgb).decode('latin1'))
        neutral = stream(spec + '/Height 256 /ColorSpace [/CalGray << /WhitePoint [.96422 1 .82521] /Gamma 1.8 >>]',
                         zlib.compress(gray).decode('latin1'))
        page = document('q 768 0 0 512 0 256 cm /Photo Do Q q 768 0 0 256 0 0 cm /Proof Do Q',
                        media='0 0 768 768', resources='/XObject << /Photo 8 0 R /Proof 9 0 R >>',
                        extra=[color, neutral])
        compare('calibrated', page, reference)
        raise SystemExit(0)

    if args.mixed or args.separation:
        # A compressed false-color map with contour bands, a packed legend,
        # a grayscale panel, a transparency strip and an OCR text layer.
        def plane(w, h, bits, space, raw, options=''):
            spec = (f'/Type /XObject /Subtype /Image /Width {w} /Height {h} '
                    f'/BitsPerComponent {bits} /ColorSpace {space} /Filter /FlateDecode {options}')
            return stream(spec, zlib.compress(raw).decode('latin1'))

        palette = bytes(v for i in range(256) for v in (i, 255-i, i//2))
        terrain = bytes((x//8 + y//3) % 256 for y in range(768) for x in range(1024))
        legend = bytes(i * 17 for i in range(16) for _ in range(16)) * 256
        gray = bytes(range(256)) * 512
        layers = [plane(1024, 768, 8, '[/Indexed /DeviceRGB 255 13 0 R]', terrain),
                  plane(512, 256, 4, '[/Indexed /DeviceGray 15 <00112233445566778899aabbccddeeff>]',
                        legend, '/Decode [15 0]'),
                  plane(512, 256, 8, '/DeviceGray', gray),
                  plane(1, 1, 8, '/DeviceRGB', b'\xff\x00\x00', '/SMask 12 0 R'),
                  plane(256, 64, 8, '/DeviceGray', bytes(range(256)) * 64),
                  stream('', palette.decode('latin1'))]
        if args.separation:
            layers[0] = plane(1024, 768, 8, '[/Separation /Rose /DeviceRGB 13 0 R]', terrain)
            layers[-1] = (b'<< /FunctionType 2 /Domain [0 1] /N 2 '
                          b'/C0 [1 1 1] /C1 [1 0 0] >>')
        page = document('q 1024 0 0 768 0 256 cm /Map Do Q '
                        'q 512 0 0 256 0 0 cm /Legend Do Q q 512 0 0 256 512 0 cm /Gray Do Q '
                        '1 g 32 928 256 64 re f q 256 0 0 64 32 928 cm /Scale Do Q '
                        'BT /F1 12 Tf 3 Tr 16 16 Td (Elevation) Tj ET', media='0 0 1024 1024',
                        resources='/XObject << /Map 8 0 R /Legend 9 0 R /Gray 10 0 R /Scale 11 0 R >>',
                        extra=layers)
        compare('separation' if args.separation else 'mixed', page)
        raise SystemExit(0)

    subprocess.run([exe], input=data, check=True)

    spec = '/Type /XObject /Subtype /Image /Width 1024 /Height 1024 /BitsPerComponent 8 '
    red = stream(spec + '/ColorSpace /DeviceRGB /SMask 9 0 R', '\xff\x00\x00' * 1048576)
    ramp = bytes(range(256)) * 5
    samples = b''.join(ramp[y % 256:y % 256 + 1024] for y in range(1024))
    mask = stream(spec + '/ColorSpace /DeviceGray', samples.decode('latin1'))
    masked = document('1024 0 0 1024 0 0 cm /Scan Do', media='0 0 1024 1024',
                      resources='/XObject << /Scan 8 0 R >>', extra=[red, mask])
    subprocess.run([exe, 'masked'], input=masked, check=True)

    # Alternating red and green pixels. The green key is transparent.
    rows = ('\xff\x00\x00\x00\xff\x00' * 512 + '\x00\xff\x00\xff\x00\x00' * 512) * 512
    keyed = stream(spec + '/ColorSpace /DeviceRGB /Mask [0 0 255 255 0 0]', rows)
    checker = document('1024 0 0 1024 0 0 cm /Scan Do', media='0 0 1024 1024',
                       resources='/XObject << /Scan 8 0 R >>', extra=[keyed])
    compare('key', checker)

    # Same visible checkerboard, now with a separate one-bit opacity plane.
    color = stream(spec + '/ColorSpace /DeviceRGB /Mask 9 0 R', rows)
    plane = stream('/Type /XObject /Subtype /Image /Width 1024 /Height 1024 /ImageMask true',
                   ('\x55' * 128 + '\xaa' * 128) * 512)
    explicit = document('1024 0 0 1024 0 0 cm /Scan Do', media='0 0 1024 1024',
                        resources='/XObject << /Scan 8 0 R >>', extra=[color, plane])
    compare('explicit', explicit)

    # At native resolution compare every pixel with an independent composite.
    # In particular, the clip with a hole has the same bounds as the page.
    probe = Path(tmp) / 'probe'
    subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                    '-o', probe, *flags.split(), '-lm'], check=True)
    samples = bytes((x + 3*y) % 256 for y in range(80) for x in range(120))
    image = (b'<< /Type /XObject /Subtype /Image /Width 120 /Height 80 '
             b'/ColorSpace /DeviceGray /BitsPerComponent 8 /Length 9600 >>\nstream\n'
             + samples + b'\nendstream')
    resources = ('/XObject << /Scan 8 0 R >> /ExtGState << /Blend << /BM /Multiply >> '
                 '/Transparent << /ca 0 >> >>')
    for state, expected in [
        ('', lambda x, y, g: (g, g, g)),
        ('/Blend gs', lambda x, y, g: (g, 0, 0)),
        ('/Transparent gs', lambda x, y, g: (255, 0, 0)),
        ('0 0 120 80 re 30 20 60 40 re W* n',
         lambda x, y, g: (255, 0, 0) if 30 <= x < 90 and 20 <= y < 60 else (g, g, g)),
    ]:
        source = document(f'1 0 0 rg 0 0 120 80 re f {state} 120 0 0 80 0 0 cm /Scan Do',
                          resources=resources, extra=[image])
        rgb = subprocess.check_output([probe, '0', '120'], input=source).split(b'\n', 2)[2]
        reference = b''.join(bytes(expected(i % 120, i // 120, g)) for i, g in enumerate(samples))
        if rgb != reference:
            raise ValueError(f'Unexpected composite for {state!r}')
    print('Native scan, multiply, transparency and clip checks passed')
