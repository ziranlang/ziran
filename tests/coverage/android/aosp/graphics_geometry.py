"""Compare integer geometry against the pinned Android graphics implementations."""
import json
from pathlib import Path
import re
import sys

import value_classes as values

PACKAGE = 'android/graphics/'
# Omit parcel I/O, proto diagnostics and hidden splitting/scaling helpers.
SPANS = {
    'Point': [(29, 106), (133, 135)],
    'Rect': [(51, 224), (291, 713), (753, 755)],
    'Insets': [(35, 132), (163, 194), (197, 199)],
}


def sources(archive):
    def extract(owner, spans):
        lines = archive.read('src/' + owner + '.java').decode().splitlines(keepends=True)
        body = ''.join(''.join(lines[start-1:end]) for start, end in spans)
        return re.sub(r'@(NonNull|Nullable|CheckResult|UnsupportedAppUsage)\b', '', body)

    files = {'android/text/TextUtils': 'package android.text; public class TextUtils {\n' +
             extract('android/text/TextUtils', [(595, 597)]) + '}\n'}
    for kind, spans in SPANS.items():
        owner = PACKAGE + kind
        files[owner] = ('package android.graphics; import java.util.regex.*; import android.text.TextUtils;\n'
                        f'public class {kind} {{\n' + extract(owner, spans) + '}\n')
    return files


# Each entry observes the corresponding descriptor. Additional calls in the
# same line exercise boundary cases without counting a member twice.
POINT = [
    ('<init>()V', 'Point p = new Point();', 'p.toString()'),
    ('<init>(II)V', 'Point q = new Point(-7, 9);', 'q.toString()'),
    ('<init>(Landroid/graphics/Point;)V', 'Point c = new Point(q); q.x = 8;', 'c.toString()'),
    ('x:I', 'Point alias = p; alias.x = -2147483648;', 'p.x'),
    ('y:I', 'alias.y = 2147483647;', 'p.y'),
    ('negate()V', 'p.negate();', 'p.toString()'),
    ('offset(II)V', 'p.offset(-1, -4);', 'p.toString()'),
    ('hashCode()I', '', 'p.hashCode()'),
    ('set(II)V', 'p.set(-7, 9);', 'p.toString()'),
    ('equals(II)Z', '', 'p.equals(-7, 9) + "/" + p.equals(-7, 8)'),
    ('equals(Ljava/lang/Object;)Z', '', 'p.equals(c) + "/" + p.equals(q) + "/" + p.equals(null)'),
    ('toString()Ljava/lang/String;', '', 'p.toString() + "/" + q.toString()'),
    ('describeContents()I', '', 'p.describeContents()'),
]
RECT = [
    ('<init>()V', 'Rect r = new Rect();', 'r.toString()'),
    ('<init>(IIII)V', 'Rect a = new Rect(-8, -9, 5, 8);', 'a.toString()'),
    ('<init>(Landroid/graphics/Rect;)V', 'Rect b = new Rect(a); a.left = 1;', 'b.toString()'),
    ('left:I', 'Rect alias = r; alias.left = 12;', 'r.left'),
    ('top:I', 'alias.top = 10;', 'r.top'),
    ('right:I', 'alias.right = -3;', 'r.right'),
    ('bottom:I', 'alias.bottom = -12;', 'r.bottom'),
    ('isEmpty()Z', '', 'r.isEmpty() + "/" + a.isEmpty()'),
    ('width()I', '', 'r.width() + "/" + a.width()'),
    ('height()I', '', 'r.height() + "/" + a.height()'),
    ('centerX()I', '', 'b.centerX()'),
    ('centerY()I', '', 'b.centerY()'),
    ('exactCenterX()F', '', 'b.exactCenterX()'),
    ('exactCenterY()F', '', 'b.exactCenterY()'),
    ('sort()V', 'r.sort();', 'r.toString()'),
    ('contains(II)Z', '', 'r.contains(-3,-12) + "/" + r.contains(12,0) + "/" + r.contains(1,10)'),
    ('contains(IIII)Z', '', 'r.contains(-3,-12,12,10) + "/" + r.contains(0,0,13,4)'),
    ('contains(Landroid/graphics/Rect;)Z', '', 'r.contains(a) + "/" + r.contains(b)'),
    ('intersects(IIII)Z', '', 'r.intersects(-4,1,-3,4) + "/" + r.intersects(-4,1,-2,4)'),
    ('intersects(Landroid/graphics/Rect;Landroid/graphics/Rect;)Z', '', 'Rect.intersects(a,b)'),
    ('intersect(IIII)Z', '', 'r.intersect(12,0,13,1) + "/" + r.toString()'),
    ('intersect(Landroid/graphics/Rect;)Z', '', 'r.intersect(b) + "/" + r.toString()'),
    ('setIntersect(Landroid/graphics/Rect;Landroid/graphics/Rect;)Z', '', 'r.setIntersect(a,r) + "/" + r.toString()'),
    ('setEmpty()V', 'r.setEmpty();', 'r.toString()'),
    ('union(Landroid/graphics/Rect;)V', 'r.union(a);', 'r.toString()'),
    ('union(II)V', 'r.union(-8, 12);', 'r.toString() + "/" + r.contains(-8,12)'),
    ('union(IIII)V', 'r.union(0,0,9,7); r.union(-50,0,-50,9);', 'r.toString()'),
    ('set(Landroid/graphics/Rect;)V', 'r.set(b);', 'r.toString()'),
    ('equals(Ljava/lang/Object;)Z', '', 'r.equals(b) + "/" + r.equals(a) + "/" + r.equals(null)'),
    ('offset(II)V', 'r.offset(6,-9);', 'r.toString()'),
    ('offsetTo(II)V', 'r.offsetTo(-4,7);', 'r.toString()'),
    ('inset(II)V', 'r.inset(-1,2);', 'r.toString()'),
    ('inset(IIII)V', 'r.inset(1,2,3,4);', 'r.toString()'),
    ('inset(Landroid/graphics/Insets;)V', 'r.inset(Insets.of(-1,0,2,-3));', 'r.toString()'),
    ('toShortString()Ljava/lang/String;', '', 'r.toShortString()'),
    ('flattenToString()Ljava/lang/String;', '', 'r.flattenToString()'),
    ('unflattenFromString(Ljava/lang/String;)Landroid/graphics/Rect;', '',
     'Rect.unflattenFromString(r.flattenToString()).toString()'),
    ('set(IIII)V', 'r.set(2147483647,-2147483648,2,-3);', 'r.centerX() + "/" + r.centerY() + "/" + r.height()'),
    ('hashCode()I', '', 'r.hashCode()'),
    ('toString()Ljava/lang/String;', '', 'r.toString()'),
    ('describeContents()I', '', 'r.describeContents()'),
]
INSETS = [
    ('NONE:Landroid/graphics/Insets;', '', 'Insets.NONE.toString()'),
    ('of(IIII)Landroid/graphics/Insets;', 'Insets a = Insets.of(-4, 7, 2147483647, 0);', 'a.toString()'),
    ('of(Landroid/graphics/Rect;)Landroid/graphics/Insets;',
     'Rect r = new Rect(6, 1, 2, -9); Insets b = Insets.of(r); r.setEmpty();', 'b.toString()'),
    *((field + ':I', '', 'a.' + field + ' + "/" + b.' + field) for field in ('left', 'top', 'right', 'bottom')),
    *((op + '(Landroid/graphics/Insets;Landroid/graphics/Insets;)Landroid/graphics/Insets;', '',
       'Insets.' + op + '(a,b).toString()') for op in ('add', 'subtract', 'min', 'max')),
    ('equals(Ljava/lang/Object;)Z', '', 'a.equals(b) + "/" + b.equals(Insets.of(6,1,2,-9)) + "/" + b.equals(r)'),
    ('hashCode()I', '', 'a.hashCode() + "/" + b.hashCode()'),
    ('toString()Ljava/lang/String;', '', 'a.toString() + "/" + b.toString()'),
    ('describeContents()I', '', 'a.describeContents()'),
]


def generate(archive, platform):
    probes = {}
    for kind, cases in [('Point', POINT), ('Rect', RECT), ('Insets', INSETS)]:
        owner = PACKAGE + kind
        ids = [owner + '#' + desc for desc, _, _ in cases]
        api = values.members(platform.read(owner + '.class'), owner)
        if set(ids) != {key for key in api if 'Landroid/os/Parcel' not in key}:
            raise ValueError('Unexpected SDK geometry surface for ' + kind)
        name = 'Graphics' + kind
        lines = ['import android.graphics.*;', f'public class {name} {{ public static void main(String[] args) {{']
        for _, setup, observation in cases:
            if setup:
                lines.append(setup)
            lines.append('System.out.println(' + observation + ');')
        probes[name] = dict(ids=ids, source='\n'.join([*lines, '}}', '']))
    return sources(archive), probes


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
