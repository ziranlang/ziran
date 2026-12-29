"""Exercise Android RenderScript vectors, matrices and FieldPacker byte layout."""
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
    packers, packing = generate_packers(archive, platform)
    return {**files, **matrices, **packers}, {**probes, **callers, **packing}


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


PACKER = PACKAGE + 'FieldPacker'
SCALARS = [
    ('<init>(I)V', 'FieldPacker p = new FieldPacker(64);', 'bytes(p, 4) + "/" + exercise()'),
    ('<init>([B)V', 'byte[] input = {-1, 2, 3, 4}; FieldPacker q = new FieldPacker(input);', 'q.subI16()'),
    ('getData()[B', 'byte[] live = q.getData(); live[1] = 7;', 'input[1] + "/" + q.subI16()'),
    ('addI8(B)V', 'p.addI8((byte)-123);', 'bytes(p, 1)'),
    ('addI16(S)V', 'p.addI16((short)-2345);', 'bytes(p, 4)'),
    ('addI32(I)V', 'p.addI32(-16909061);', 'bytes(p, 8)'),
    ('addI64(J)V', 'p.addI64(-4294967301L);', 'bytes(p, 16)'),
    ('addBoolean(Z)V', 'p.addBoolean(false); p.addBoolean(true);', 'bytes(p, 18)'),
    ('addF32(F)V', 'p.addF32(-1.25f);', 'bytes(p, 24)'),
    ('addF64(D)V', 'p.addF64(16777217.125);', 'bytes(p, 32)'),
    ('subF64()D', '', 'p.subF64()'),
    ('subF32()F', '', 'Float.floatToIntBits(p.subF32())'),
    ('subBoolean()Z', '', 'p.subBoolean() + "/" + p.subBoolean()'),
    ('subI64()J', '', 'p.subI64()'),
    ('subI32()I', '', 'p.subI32()'),
    ('subI16()S', '', 'p.subI16()'),
    ('subI8()B', '', 'p.subI8()'),
    ('addU8(S)V', 'p.addU8((short)255);', 'bytes(p, 1)'),
    ('addU16(I)V', 'p.addU16(65025);', 'bytes(p, 4)'),
    ('addU32(J)V', 'p.addU32(4294967295L);', 'bytes(p, 8)'),
    ('addU64(J)V', 'p.addU64(8589934601L);', 'bytes(p, 16)'),
    ('reset()V', 'p.reset(); p.addI8((byte)42);', 'bytes(p, 4)'),
    ('align(I)V', 'p.align(8); p.addI8((byte)-3);', 'bytes(p, 9)'),
    ('subalign(I)V', 'p.subalign(8);', 'p.subI8()'),
    ('reset(I)V', 'q.reset(3); q.addBoolean(true);', 'bytes(q, 4)'),
    ('skip(I)V', 'q.skip(-3); q.addI8((byte)-7);', 'bytes(q, 4)'),
]

PACK_HELPERS = '''    static String bytes(FieldPacker p, int n) {
        byte[] data = p.getData();
        String out = "";
        for (int k = 0; k < n; k++) out += ":" + data[k];
        return out;
    }'''
SCALAR_LOOP = '''    static int exercise() {
        FieldPacker p = new FieldPacker(32);
        int sum = 0;
        for (int i = 0; i < 64; i++) {
            p.reset();
            p.addI8((byte)i);
            p.addF32((i - 13) * 0.25f);
            p.addI64(4294967301L + i);
            p.addBoolean(i % 3 == 0);
            if (p.subBoolean()) sum++;
            sum += (int)p.subI64() + (int)(p.subF32() * 4) + p.subI8();
        }
        return sum;
    }'''


def packed_values(width):
    cases, helpers = [], []
    fields = 'xyzw'[:width]
    for kind, suffix, size in [('Byte', 'I8', 1), ('Short', 'I16', 2), ('Int', 'I32', 4),
                               ('Long', 'I64', 8), ('Float', 'F32', 4), ('Double', 'F64', 8)]:
        vector = kind + str(width)
        args = ', '.join(CASES[kind][1][:width])
        show = ' + "/" + '.join('v.' + f if kind != 'Float' else f'Float.floatToIntBits(v.{f})' for f in fields)
        helpers.append(f'    static {vector} make{kind}() {{ return new {vector}({args}); }}')
        helpers.append(f'    static String read{kind}({vector} v) {{ return {show}; }}')
        setup = 'FieldPacker p = new FieldPacker(64);' if not cases else 'p.reset();'
        cases.append((f'add{suffix}(L{PACKAGE}{vector};)V', f'{setup} p.add{suffix}(make{kind}());',
                      f'bytes(p, {size * width})' + (' + "/" + exercise()' if not cases else '')))
        cases.append((f'sub{vector}()L{PACKAGE}{vector};', '', f'read{kind}(p.sub{vector}())'))
    for suffix, kind, size, numbers in [
        ('U8', 'Short', 1, ['(short)255', '(short)0', '(short)128', '(short)17']),
        ('U16', 'Int', 2, ['65535', '256', '32768', '3']),
        ('U32', 'Long', 4, ['4294967295L', '2147483648L', '17L', '65537L']),
        ('U64', 'Long', 8, ['4294967301L', '123L', '65535L', '1234567890123L'])]:
        vector = kind + str(width)
        args = ', '.join(numbers[:width])
        helpers.append(f'    static {vector} make{suffix}() {{ return new {vector}({args}); }}')
        cases.append((f'add{suffix}(L{PACKAGE}{vector};)V', f'p.reset(); p.add{suffix}(make{suffix}());',
                      f'bytes(p, {size * width})'))
    matrix = f'Matrix{width}f'
    helpers.append(f'''    static {matrix} matrix() {{
        {matrix} m = new {matrix}();
        float[] a = m.getArray();
        for (int k = 0; k < a.length; k++) a[k] = (k - 3) * 0.13f;
        return m;
    }}
    static String readMatrix({matrix} m) {{
        float[] a = m.getArray();
        String out = "";
        for (int k = 0; k < a.length; k++) out += ":" + Float.floatToIntBits(a[k]);
        return out;
    }}
    static int exercise() {{
        FieldPacker p = new FieldPacker(96);
        {matrix} m = matrix();
        Int{width} v = makeInt();
        int sum = 0;
        for (int i = 0; i < 64; i++) {{
            p.reset();
            v.x = i + 9;
            m.set(0, 1, i * 0.125f);
            p.addI32(v);
            p.addMatrix(m);
            sum += (int)(p.sub{matrix}().get(0, 1) * 8) + p.subInt{width}().x;
        }}
        return sum;
    }}''')
    cases.append((f'addMatrix(L{PACKAGE}{matrix};)V', 'p.reset(); p.addMatrix(matrix());',
                  f'bytes(p, {width * width * 4})'))
    cases.append((f'sub{matrix}()L{PACKAGE}{matrix};', '', f'readMatrix(p.sub{matrix}())'))
    return cases, '\n'.join(helpers)


def generate_packers(archive, platform):
    # Omit the hidden object dispatcher, resizing helpers and pointer-dependent
    # addObj. Preserve range checks and throws, removing just Android Log.e calls.
    lines = archive.read('src/' + PACKER + '.java').decode().splitlines(keepends=True)
    body = lines[:53] + lines[62:249] + lines[270:623] + lines[807:]
    if sum('android.util.Log.e(' in line for line in body) != 4:
        raise ValueError('Unexpected FieldPacker logging')
    files = {PACKER: ''.join(line for line in body if 'android.util.Log.e(' not in line)}
    for exception in ('RSIllegalArgumentException', 'RSRuntimeException'):
        files[PACKAGE + exception] = archive.read('src/' + PACKAGE + exception + '.java').decode()
    probes = {}
    for suffix, cases, helpers in [('Scalars', SCALARS, SCALAR_LOOP),
                                   *((str(n), *packed_values(n)) for n in (2, 3, 4))]:
        name = 'Pack' + suffix
        lines = ['import android.renderscript.*;', f'public class {name} {{', PACK_HELPERS, helpers,
                 '    public static void main(String[] args) {']
        for _, setup, expression in cases:
            if setup:
                lines.append('        ' + setup)
            lines.append(f'        System.out.println({expression});')
        probes[name] = dict(ids=[PACKER + '#' + desc for desc, _, _ in cases],
                            source='\n'.join([*lines, '    }', '}', '']))
    api = values.members(platform.read(PACKER + '.class'), PACKER)
    api.remove(PACKER + '#addObj(Landroid/renderscript/BaseObj;)V')
    if {key for probe in probes.values() for key in probe['ids']} != api:
        raise ValueError('Unexpected FieldPacker surface')
    return files, probes


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
