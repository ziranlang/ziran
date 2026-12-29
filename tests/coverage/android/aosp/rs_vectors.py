"""Exercise the complete public data surface of Android's RenderScript vectors and matrices."""
import json
from pathlib import Path
import sys

import value_classes as values

PACKAGE = 'android/renderscript/'
# Limit longs to the exact integer range of the existing Java numeric backend.
CASES = {
    'Byte': ('B', ['(byte)-128', '(byte)127', '(byte)-1', '(byte)7']),
    'Short': ('S', ['(short)-32768', '(short)32767', '(short)-129', '(short)256']),
    'Int': ('I', ['-2147483648', '2147483647', '-65537', '65536']),
    'Long': ('J', ['-4294967301L', '4294967303L', '-123456789L', '987654321L']),
    'Float': ('F', ['-1.25f', '2.5f', '16777217', '-0.75f']),
    'Double': ('D', ['-1.25', '2.5', '16777217', '-0.75']),
}


def generate(archive, platform):
    files, probes = {}, {}
    for width in range(2, 5):
        name = 'RenderVectors' + str(width)
        fields = 'xyzw'[:width]
        ids, lines, imports = [], [], []
        for kind, (desc, numbers) in CASES.items():
            vector = kind + str(width)
            owner = PACKAGE + vector
            files[owner] = archive.read('src/' + owner + '.java').decode()
            imports.append('import android.renderscript.' + vector + ';')
            group = [owner + '#<init>()V', owner + '#<init>(' + desc * width + ')V']
            group.extend(owner + '#' + f + ':' + desc for f in fields)
            if set(group) != values.members(platform.read(owner + '.class'), owner):
                raise ValueError('Unexpected SDK surface for ' + owner)
            ids.extend(group)

            # Scaling the binary fractions before converting to int keeps the
            # observations exact without relying on floating-point text formats.
            def read(obj, field):
                expr = obj + '.' + field
                return '(int)(' + expr + ' * 4)' if desc in ('F', 'D') else expr

            def show(obj):
                return ' + "/" + '.join(read(obj, f) for f in fields)

            args = ', '.join(numbers[:width])
            lines.extend([f'{{ {vector} zero = new {vector}();', f'System.out.println({show("zero")});',
                          f'{vector} v = new {vector}({args});', f'System.out.println({show("v")});',
                          f'{vector} alias = v;'])
            for i, field in enumerate(fields):
                lines.append(f'alias.{field} = {numbers[(i+1) % width]};')
                lines.append(f'System.out.println({read("v", field)} + "/" + {read("zero", field)});')
            lines.append('}')
        source = '\n'.join(imports + [f'public class {name} {{ public static void main(String[] args) {{',
                                      *lines, '}}', ''])
        probes[name] = dict(ids=ids, source=source)
    matrices, callers = generate_matrices(archive, platform)
    return {**files, **matrices}, {**probes, **callers}


def matrix_cases(kind, width):
    ref = 'L' + PACKAGE + kind + ';'
    cases = [
        ('<init>()V', f'{kind} a = new {kind}();', 'bits(a) + "/" + exercise()'),
        ('<init>([F)V', f'float[] input = seed(); {kind} b = new {kind}(input); input[0] = 0;', 'bits(b)'),
        ('getArray()[F', 'float[] live = a.getArray(); live[1] = -0.0f;', 'bits(a)'),
        ('set(IIF)V', 'a.set(1, 0, 16777217);', 'bits(a)'),
        ('get(II)F', '', 'Float.floatToIntBits(a.get(1, 0)) + "/" + Float.floatToIntBits(a.get(0, 1))'),
        (f'load({ref})V', 'a.load(b); b.set(0, 0, -2.5f);', 'bits(a) + "/" + Float.floatToIntBits(live[0])'),
        ('transpose()V', 'a.transpose();', 'bits(a)'),
        (f'loadMultiply({ref}{ref})V', 'a.loadMultiply(a, b);', 'bits(a)'),
        (f'multiply({ref})V', 'a.multiply(a);', 'bits(a)'),
        ('loadIdentity()V', 'a.loadIdentity();', 'bits(a)'),
    ]
    if width <= 3:
        cases.extend([
            ('loadRotate(F)V', 'a.loadRotate(30.25f);', 'bits(a)'),
            ('rotate(F)V', 'a.rotate(-72);', 'bits(a)'),
            ('loadScale(FF)V', 'a.loadScale(-0.3f, 1.75f);', 'bits(a)'),
            ('scale(FF)V', 'a.scale(2.25f, 0.1f);', 'bits(a)'),
        ])
    if width >= 3:
        shift = '1.5f, -3.25f' if width == 3 else '1.5f, -3.25f, 0.1f'
        args = 'F' * (width - 1)
        cases.extend([
            ('loadRotate(FFFF)V', 'a.loadRotate(47, 1.25f, -2.5f, 0.1f);', 'bits(a)'),
            ('rotate(FFFF)V', 'a.rotate(-14.5f, 0, 1, 0);', 'bits(a)'),
            ('loadScale(FFF)V', 'a.loadScale(0.1f, 2, -7);', 'bits(a)'),
            ('scale(FFF)V', 'a.scale(6.5f, -2, 0.25f);', 'bits(a)'),
            (f'loadTranslate({args})V', f'a.loadTranslate({shift});', 'bits(a)'),
            (f'translate({args})V', f'a.translate({shift});', 'bits(a)'),
        ])
    if width == 4:
        cases.extend([
            ('loadOrtho(FFFFFF)V', 'a.loadOrtho(-3, 2, -1, 4, 0.1f, 92);', 'bits(a)'),
            ('loadOrthoWindow(II)V', 'a.loadOrthoWindow(641, 479);', 'bits(a)'),
            ('loadFrustum(FFFFFF)V', 'a.loadFrustum(-1, 3, -2, 5, 0.1f, 100);', 'bits(a)'),
            ('loadPerspective(FFFF)V', 'a.loadPerspective(69, 1.25f, 0.1f, 200);', 'bits(a)'),
            ('loadProjectionNormalized(II)V', 'a.loadProjectionNormalized(851, 480);', 'bits(a)'),
            ('inverse()Z', 'a.rotate(23, 0.2f, -0.3f, 1.5f);', 'a.inverse() + "/" + bits(a)'),
            ('inverseTranspose()Z', '', 'a.inverseTranspose() + "/" + bits(a)'),
        ])
    return cases


def generate_matrices(archive, platform):
    files, probes = {}, {}
    for width in (2, 3, 4):
        kind = f'Matrix{width}f'
        name = 'Render' + kind
        owner = PACKAGE + kind
        source = archive.read('src/' + owner + '.java').decode()
        # The hidden field annotation is absent from the public platform jar.
        files[owner] = source.replace('import android.compat.annotation.UnsupportedAppUsage;', '').replace(
            '@UnsupportedAppUsage', '')
        cases = matrix_cases(kind, width)
        ids = [owner + '#' + desc for desc, _, _ in cases]
        if set(ids) != values.members(platform.read(owner + '.class'), owner):
            raise ValueError('Unexpected SDK matrix members for ' + kind)
        rotation = 'i - 27, 0, 1, 0' if width == 4 else 'i - 27'
        lines = [f'''import android.renderscript.*;
public class {name} {{
    static float[] seed() {{
        float[] a = new float[{width * width + 1}];
        for (int k = 0; k < a.length; k++) a[k] = (k - 3) * 0.17f;
        return a;
    }}
    static String bits({kind} m) {{
        float[] a = m.getArray();
        String s = "";
        for (int k = 0; k < a.length; k++) s += ":" + Float.floatToIntBits(a[k]);
        return s;
    }}
    static int exercise() {{
        {kind} a = new {kind}();
        {kind} b = new {kind}(seed());
        {kind} product = new {kind}();
        int sum = 0;
        for (int i = 0; i < 64; i++) {{
            a.loadRotate({rotation});
            product.loadMultiply(a, b);
            sum += (int)(product.get(i % {width}, 0) * 1024);
        }}
        return sum;
    }}
    public static void main(String[] args) {{''']
        for _, setup, expression in cases:
            if setup:
                lines.append('        ' + setup)
            lines.append(f'        System.out.println({expression});')
        probes[name] = dict(ids=ids, source='\n'.join([*lines, '    }', '}', '']))
    return files, probes


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
