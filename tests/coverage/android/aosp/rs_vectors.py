"""Exercise the complete public data surface of Android's RenderScript vector classes."""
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
    return files, probes


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
