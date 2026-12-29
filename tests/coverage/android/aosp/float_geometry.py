"""Android 37 floating-point graphics, excluding Parcel transport."""
import json
from pathlib import Path
import re
import sys

import graphics_geometry as geometry
import value_classes as values


POINT = [
    ('<init>()V', 'PointF p = new PointF();', 'p.toString() + "/" + exercise(p)'),
    ('<init>(FF)V', 'PointF q = new PointF(-3.75f, 5);', 'q.toString()'),
    ('<init>(Landroid/graphics/PointF;)V', 'PointF c = new PointF(q); q.x = 8;', 'c.toString()'),
    ('<init>(Landroid/graphics/Point;)V', 'PointF i = new PointF(integerPoint());', 'Float.floatToIntBits(i.x)'),
    ('x:F', 'PointF alias = p; alias.x = 1.25f;', 'p.x'),
    ('y:F', 'alias.y = -4.5f;', 'p.y'),
    ('negate()V', 'p.negate();', 'p.toString()'),
    ('offset(FF)V', 'p.offset(-2.5f, 0.5f);', 'p.toString()'),
    ('equals(FF)Z', '', 'p.equals(-3.75f, 5) + "/" + p.equals(-3.5f, 5)'),
    ('equals(Ljava/lang/Object;)Z', '', 'p.equals(c) + "/" + p.equals(null) + "/" + p.equals(q)'),
    ('hashCode()I', '', 'p.hashCode() + "/" + q.hashCode()'),
    ('length()F', '', 'p.length()'),
    ('length(FF)F', '', 'PointF.length(-6, 8) + "/" + Float.floatToIntBits(PointF.length(1, 1))'),
    ('set(FF)V', 'p.set(16777216, 0); p.offset(1, -1);', 'Float.floatToIntBits(p.x)'),
    ('set(Landroid/graphics/PointF;)V', 'p.set(q); q.negate();', 'p.toString()'),
    ('toString()Ljava/lang/String;', 'p.set(0.1f, -0.0f);', 'p.toString()'),
    ('describeContents()I', '', 'p.describeContents()'),
]
RECT = [
    ('<init>()V', 'RectF r = new RectF();', 'r.toString() + "/" + exercise(r)'),
    ('<init>(FFFF)V', 'RectF a = new RectF(-8.25f, -9, 5, 8.5f);', 'a.toString()'),
    ('<init>(Landroid/graphics/RectF;)V', 'RectF b = new RectF(a); a.left = 1;', 'b.toString()'),
    ('<init>(Landroid/graphics/Rect;)V', 'Rect dst = integerRect(); RectF c = new RectF(dst);', 'c.toString()'),
    ('left:F', 'RectF alias = r; alias.left = 12.5f;', 'r.left'),
    ('top:F', 'alias.top = 10;', 'r.top'),
    ('right:F', 'alias.right = -3.5f;', 'r.right'),
    ('bottom:F', 'alias.bottom = -12;', 'r.bottom'),
    ('isEmpty()Z', '', 'r.isEmpty() + "/" + a.isEmpty()'),
    ('width()F', '', 'r.width() + "/" + b.width()'),
    ('height()F', '', 'r.height() + "/" + b.height()'),
    ('centerX()F', '', 'b.centerX()'),
    ('centerY()F', '', 'b.centerY()'),
    ('sort()V', 'r.sort();', 'r.toString()'),
    ('contains(FF)Z', '', 'r.contains(-3.5f,-12) + "/" + r.contains(12.5f,0) + "/" + r.contains(1,10)'),
    ('contains(FFFF)Z', '', 'r.contains(-3,-12,12,10) + "/" + r.contains(0,0,13,4)'),
    ('contains(Landroid/graphics/RectF;)Z', '', 'r.contains(a) + "/" + r.contains(b)'),
    ('intersects(FFFF)Z', '', 'r.intersects(-4,1,-3.5f,4) + "/" + r.intersects(-4,1,-3,4)'),
    ('intersects(Landroid/graphics/RectF;Landroid/graphics/RectF;)Z', '', 'RectF.intersects(a,b)'),
    ('intersect(FFFF)Z', '', 'r.intersect(12.5f,0,13,1) + "/" + r.toString()'),
    ('intersect(Landroid/graphics/RectF;)Z', '', 'r.intersect(b) + "/" + r.toString()'),
    ('setIntersect(Landroid/graphics/RectF;Landroid/graphics/RectF;)Z', '', 'r.setIntersect(a,r) + "/" + r.toString()'),
    ('setEmpty()V', 'r.setEmpty();', 'r.toString()'),
    ('union(Landroid/graphics/RectF;)V', 'r.union(a);', 'r.toString()'),
    ('union(FF)V', 'r.union(-8.25f,12);', 'r.toString() + "/" + r.contains(-8.25f,12)'),
    ('union(FFFF)V', 'r.union(0,0,9.5f,7); r.union(-50,0,-50,9);', 'r.toString()'),
    ('set(Landroid/graphics/RectF;)V', 'r.set(b);', 'r.toString()'),
    ('equals(Ljava/lang/Object;)Z', '', 'r.equals(b) + "/" + r.equals(a) + "/" + r.equals(null)'),
    ('offset(FF)V', 'r.offset(6.5f,-9);', 'r.toString()'),
    ('offsetTo(FF)V', 'r.offsetTo(-4.25f,7);', 'r.toString()'),
    ('inset(FF)V', 'r.inset(-1,2.25f);', 'r.toString()'),
    ('toShortString()Ljava/lang/String;', '', 'r.toShortString()'),
    ('set(FFFF)V', 'r.set(-2.5f, -0.75f, 3.5f, 4.125f);', 'r.toString()'),
    ('round(Landroid/graphics/Rect;)V', 'r.round(dst);', 'text(dst)'),
    ('roundOut(Landroid/graphics/Rect;)V', 'r.roundOut(dst);', 'text(dst)'),
    ('hashCode()I', '', 'r.hashCode() + "/" + a.hashCode()'),
    ('set(Landroid/graphics/Rect;)V', 'r.set(dst);', 'r.toShortString()'),
    ('toString()Ljava/lang/String;', '', 'r.toString() + "/" + c.toString()'),
    ('describeContents()I', '', 'r.describeContents()'),
]

MATRIX = [
    ('<init>()V', 'ColorMatrix a = new ColorMatrix();', 'bits(a) + "/" + exercise()'),
    ('getArray()[F', 'float[] live = a.getArray(); live[4] = 3.25f; live[19] = -2;', 'bits(a)'),
    ('<init>([F)V', 'ColorMatrix b = new ColorMatrix(live); live[4] = -7;', 'bits(b)'),
    ('<init>(Landroid/graphics/ColorMatrix;)V', 'ColorMatrix c = new ColorMatrix(a); live[9] = 17;', 'bits(c)'),
    ('setScale(FFFF)V', 'c.setScale(2, -1, 0.125f, 0.75f);', 'bits(c)'),
    ('setConcat(Landroid/graphics/ColorMatrix;Landroid/graphics/ColorMatrix;)V', 'a.setConcat(c,b);', 'bits(a)'),
    ('preConcat(Landroid/graphics/ColorMatrix;)V', 'a.preConcat(b);', 'bits(a)'),
    ('postConcat(Landroid/graphics/ColorMatrix;)V', 'a.postConcat(b);', 'bits(a)'),
    ('set([F)V', 'c.set(live); live[1] = 0.5f;', 'bits(c)'),
    ('set(Landroid/graphics/ColorMatrix;)V', 'b.set(a); live[2] = 1.25f;', 'bits(b)'),
    ('equals(Ljava/lang/Object;)Z', '', 'a.equals(b) + "/" + c.equals(new ColorMatrix(c)) + "/" + c.equals(null)'),
    ('setRotate(IF)V', 'a.setRotate(2, -30);', 'bits(a) + "/" + errors()'),
    ('setSaturation(F)V', 'a.setSaturation(0.375f);', 'bits(a)'),
    ('setRGB2YUV()V', 'a.setRGB2YUV();', 'bits(a)'),
    ('setYUV2RGB()V', 'b.setYUV2RGB();', 'bits(b)'),
    ('reset()V', 'a.reset();', 'bits(a) + "/" + Float.floatToIntBits(live[4])'),
]

GL_MATRIX = [
    ('<init>()V', 'Matrix token = new Matrix();', 'distinct(token, new Matrix()) + "/" + exercise()'),
    ('length(FFF)F', '', 'Float.floatToIntBits(Matrix.length(-0.1f, 3, 0.875f))'),
    ('setIdentityM([FI)V', 'float[] a = seed(); float[] b = seed(); Matrix.setIdentityM(a, 2);', 'bits(a)'),
    ('scaleM([FIFFF)V', 'Matrix.scaleM(a, 2, -2.1f, 1, 0.5f);', 'bits(a)'),
    ('scaleM([FI[FIFFF)V', 'Matrix.scaleM(b, 1, a, 2, 0.7f, -3, 2);', 'bits(b)'),
    ('translateM([FIFFF)V', 'Matrix.translateM(a, 2, 0.1f, -1, 1.25f);', 'bits(a)'),
    ('translateM([FI[FIFFF)V', 'Matrix.translateM(b, 1, a, 2, 1.1f, 2, 3);', 'bits(b)'),
    ('setRotateM([FIFFFF)V', 'Matrix.setRotateM(a, 2, 33.75f, 1.25f, -2.5f, 0.1f);', 'bits(a)'),
    ('rotateM([FIFFFF)V', 'Matrix.rotateM(b, 1, -72, 0, 1, 0);', 'bits(b)'),
    ('rotateM([FI[FIFFFF)V', 'Matrix.rotateM(a, 3, a, 2, 30, 0, 0, 1);', 'bits(a)'),
    ('multiplyMM([FI[FI[FI)V', 'Matrix.multiplyMM(b, 2, a, 3, b, 1);', 'bits(b)'),
    ('multiplyMV([FI[FI[FI)V', 'Matrix.multiplyMV(a, 4, b, 2, a, 3);', 'bits(a)'),
    ('transposeM([FI[FI)V', 'Matrix.transposeM(a, 2, b, 2);', 'bits(a)'),
    ('invertM([FI[FI)Z', 'boolean ok = Matrix.invertM(b, 2, b, 2);', 'ok + "/" + bits(b)'),
    ('setRotateEulerM([FIFFF)V', 'Matrix.setRotateEulerM(a, 2, 13, -31, 46);', 'bits(a)'),
    ('setRotateEulerM2([FIFFF)V', 'Matrix.setRotateEulerM2(a, 2, 13, -31, 46);', 'bits(a)'),
    ('setLookAtM([FIFFFFFFFFF)V', 'Matrix.setLookAtM(a, 2, 1.25f, 2, 3, 2, -1, 0, 0.1f, 1, 0);', 'bits(a)'),
    ('orthoM([FIFFFFFF)V', 'Matrix.orthoM(a, 2, -3, 2, -1, 4, -0.1f, 92);', 'bits(a)'),
    ('frustumM([FIFFFFFF)V', 'Matrix.frustumM(b, 1, -1, 3, -2, 5, 0.1f, 100);', 'bits(b)'),
    ('perspectiveM([FIFFFF)V', 'Matrix.perspectiveM(b, 1, 69, 1.25f, 0.1f, 200);', 'bits(b)'),
]

M44 = 'Landroid/graphics/Matrix44;'
MATRIX44 = [
    ('<init>()V', 'Matrix44 a = new Matrix44();', 'bits(a) + "/" + exercise()'),
    ('isIdentity()Z', 'Matrix44 b = new Matrix44();', 'a.isIdentity()'),
    ('set(IIF)V', 'a.set(2, 3, 16777217);', 'bits(a) + "/" + a.isIdentity()'),
    ('get(II)F', '', 'Float.floatToIntBits(a.get(2, 3)) + "/" + Float.floatToIntBits(a.get(3, 2))'),
    ('setValues([F)V', 'float[] data = seed(); a.setValues(data); data[0] = -17;', 'bits(a)'),
    ('getValues([F)V', 'a.getValues(data); a.set(0, 0, 0.33f);', 'array(data) + "/" + bits(a)'),
    ('map(FFFF)[F', 'float[] point = a.map(2, -1, 0.25f, 1);', 'array(point)'),
    ('map(FFFF[F)V', 'a.map(2, -1, 0.25f, 0, point);', 'array(point)'),
    ('scale(FFF)' + M44, 'Matrix44 c = b.scale(0.75f, -1.2f, 3);', 'same(c,b) + "/" + bits(b)'),
    ('translate(FFF)' + M44, 'c = b.translate(7, 1.3f, -0.4f);', 'same(c,b) + "/" + bits(b)'),
    ('rotate(FFFF)' + M44, 'c = b.rotate(31.25f, 1, -0.125f, 2);', 'same(c,b) + "/" + bits(b)'),
    ('concat(' + M44 + ')' + M44, 'c = a.concat(b);', 'same(c,a) + "/" + bits(a) + "/" + bits(b)'),
    ('invert()Z', 'boolean ok = a.invert();', 'ok + "/" + bits(a)'),
    ('hashCode()I', '', 'a.hashCode() + "/" + b.hashCode()'),
    ('equals(Ljava/lang/Object;)Z', 'a.getValues(data); c = new Matrix44(); c.setValues(data);',
     'a.equals(c) + "/" + a.equals(b) + "/" + a.equals(null)'),
    ('reset()V', 'a.reset();', 'bits(a) + "/" + a.isIdentity() + "/" + a.equals(c)'),
]

HELPERS = {
    'Matrix44': '''    static boolean same(Matrix44 a, Matrix44 b) { return a == b; }
    static float[] seed() {
        float[] data = new float[16];
        for (int k = 0; k < 16; k++) data[k] = ((k * k + 3) % 13 - 6) * 0.37f;
        return data;
    }
    static String array(float[] a) {
        String s = "";
        for (int k = 0; k < a.length; k++) s += ":" + Float.floatToIntBits(a[k]);
        return s;
    }
    static String bits(Matrix44 m) {
        float[] a = new float[16];
        m.getValues(a);
        return array(a);
    }
    static int exercise() {
        Matrix44 a = new Matrix44();
        Matrix44 b = new Matrix44();
        b.setValues(seed());
        float[] v = new float[4];
        int sum = 0;
        for (int i = 0; i < 256; i++) {
            a.reset();
            a.translate(i % 15, -1.2f, 0.3f).concat(b);
            a.map(i % 11, -2, 3.25f, 1, v);
            sum += (int)(v[i % 4] * 1024);
        }
        return sum;
    }''',
    'Matrix': '''    static boolean distinct(Matrix a, Matrix b) { return a != b; }
    static float[] seed() {
        float[] a = new float[20];
        for (int k = 0; k < a.length; k++) a[k] = (k - 5) * 0.17f;
        return a;
    }
    static String bits(float[] a) {
        String s = "";
        for (int k = 0; k < a.length; k++) s += ":" + Float.floatToIntBits(a[k]);
        return s;
    }
    static int exercise() {
        float[] a = seed();
        float[] b = seed();
        float[] out = seed();
        int sum = 0;
        for (int i = 0; i < 256; i++) {
            Matrix.setRotateM(a, 1, i - 135, 1, 0, 0);
            Matrix.multiplyMM(out, 3, a, 1, b, 2);
            sum += (int)(out[4 + i % 3] * 1024);
        }
        return sum;
    }''',
    'ColorMatrix': '''    static String bits(ColorMatrix m) {
        float[] data = m.getArray();
        String result = "";
        for (int k = 0; k < 20; k++) result += ":" + Float.floatToIntBits(data[k]);
        return result;
    }
    static int exercise() {
        ColorMatrix m = new ColorMatrix();
        int total = 0;
        for (int i = 0; i < 256; i++) {
            m.setRotate(i % 3, i - 128);
            float[] a = m.getArray();
            total += (int)((a[0] + a[7] + a[10] + a[5]) * 4096);
        }
        return total;
    }
    static String errors() {
        ColorMatrix m = new ColorMatrix();
        String result = "";
        m.setScale(2, 3, 4, 5);
        try { m.set(new float[19]); }
        catch (ArrayIndexOutOfBoundsException e) { result += "short/" + m.getArray()[0]; }
        try { m.setRotate(3, 90); }
        catch (RuntimeException e) { result += "/axis/" + m.getArray()[0]; }
        return result;
    }''',
    'PointF': '''    static Point integerPoint() { return new Point(16777217, -9); }
    static int exercise(PointF p) {
        int total = 0;
        for (int i = 0; i < 256; i++) {
            p.set(i % 23, i % 11);
            p.offset(0.5f, -0.25f);
            p.negate();
            total += (int)(p.length() * 16);
        }
        return total;
    }''',
    'RectF': '''    static Rect integerRect() { return new Rect(-2, 1, 3, 7); }
    static String text(Rect r) { return r.toShortString(); }
    static int exercise(RectF r) {
        int total = 0;
        RectF clip = new RectF(2, 1, 17, 12);
        for (int i = 0; i < 256; i++) {
            r.set(0, 0, 6, 4);
            r.offset(i % 23, i % 11);
            r.inset(0.25f, -0.5f);
            if (r.intersect(clip)) total += (int)(r.width() * r.height() * 16);
        }
        return total;
    }''',
}


def generate(archive, platform):
    sources = geometry.sources(archive)
    fast = 'com/android/internal/util/FastMath'
    lines = archive.read('src/' + fast + '.java').decode().splitlines(keepends=True)
    sources[fast] = lines[16] + ''.join(lines[24:31] + lines[32:37])
    probes = {}
    for kind, cases, start, end in [('PointF', POINT, 28, 133), ('RectF', RECT, 37, 550),
                                    ('ColorMatrix', MATRIX, None, None), ('Matrix', GL_MATRIX, None, None),
                                    ('Matrix44', MATRIX44, None, None)]:
        owner = 'android/opengl/Matrix' if kind == 'Matrix' else geometry.PACKAGE + kind
        source = archive.read('src/' + owner + '.java').decode()
        if kind == 'Matrix':
            sources[owner] = source.replace('import androidx.annotation.NonNull;', '').replace('@NonNull ', '')
        elif kind == 'Matrix44':
            # Keep the original arithmetic and array handling. The second constructor
            # requires the native android.graphics.Matrix implementation.
            lines = source.splitlines(keepends=True)
            body = ''.join(lines[34:46] + lines[70:])
            body = re.sub(r'@FlaggedApi\([^)]*\)|@IntRange\([^)]*\)|@NonNull\b', '', body)
            sources[owner] = 'package android.graphics; import java.util.Arrays;\n' + body
        elif start is None:
            sources[owner] = source
        else:
            lines = source.splitlines(keepends=True)
            body = re.sub(r'@(NonNull|Nullable|Override)\b', '', ''.join(lines[start-1:end]))
            sources[owner] = ('package android.graphics; import com.android.internal.util.FastMath; '
                              'import java.io.PrintWriter;\n' + f'public class {kind} {{\n' + body + '}\n')
        ids = [owner + '#' + desc for desc, _, _ in cases]
        api = values.members(platform.read(owner + '.class'), owner)
        if kind == 'Matrix44':
            api.remove(owner + '#<init>(Landroid/graphics/Matrix;)V')
            api.remove(owner + '#toString()Ljava/lang/String;')
        if set(ids) != {key for key in api if 'Landroid/os/Parcel' not in key}:
            raise ValueError('Unexpected SDK surface for ' + kind)
        name = 'Graphics' + kind
        imported = 'android.opengl.Matrix' if kind == 'Matrix' else 'android.graphics.*'
        lines = [f'import {imported};', f'public class {name} {{', HELPERS[kind],
                 '    public static void main(String[] args) {']
        for _, setup, expression in cases:
            if setup:
                lines.append('        ' + setup)
            lines.append(f'        System.out.println({expression});')
        probes[name] = dict(ids=ids, source='\n'.join([*lines, '    }', '}', '']))
    return sources, probes


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
