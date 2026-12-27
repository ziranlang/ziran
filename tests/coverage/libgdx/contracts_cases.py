"""Pinned public tokens, key encoding and real enum identity/lookup behavior.

Names select fixed inventory members. Every expected value is produced by the
upstream JAR at run time, independent of the C implementation's value tables.
"""
import json
from pathlib import Path


def inventory():
    return json.loads(Path(__file__).with_name('contracts_inventory.json').read_text())


def fixtures():
    for owner, names in inventory()['enums'].items():
        name = owner.rsplit('.', 1)[1].rsplit('$', 1)[-1]
        first, last = names[0], names[-1]
        yield owner, 'values()', f'{name}[] values = {name}.values(); values[0] = {name}.{last}; return {name}.values()[0] == {name}.{first} ? 1 : 0;'
        yield owner, 'values()', f'return {name}.values().length;'
        for value in names:
            yield owner, 'valueOf(java.lang.String)', f'return {name}.valueOf("{value}") == {name}.{value} ? 1 : 0;'
            yield owner, value, f'return {name}.{value}.equals({name}.valueOf("{value}")) ? 1 : 0;'
        for value in ['""', '"unrecognized-value"', 'null']:
            yield owner, 'valueOf(java.lang.String)', f'try {{ {name}.valueOf({value}); return -1; }} catch (Exception e) {{ return 7; }}'
        # Inherited Enum methods are exercised, but add no inventory signatures.
        yield owner, 'values()', f'return {name}.values()[0].compareTo({name}.{last});'
    owner = 'com.badlogic.gdx.graphics.Cubemap$CubemapSide'
    for face in inventory()['enums'][owner]:
        for field, getter in (('up', 'getUp'), ('direction', 'getDirection')):
            source = f'CubemapSide.{face}.{field}'
            call = f'CubemapSide.{face}.{getter}'
            signature = getter + '(Vector3)'
            yield owner, field, f'return {source} == CubemapSide.valueOf("{face}").{field} ? 1 : 0;'
            yield owner, field, f'return {source}.len2();'
            for axis in 'xyz':
                yield owner, field, f'return {source}.{axis};'
                yield owner, signature, f'return {call}(new Vector3(4,5,6)).{axis};'
            yield owner, signature, f'var out = new Vector3(); return {call}(out) == out ? 1 : 0;'
            yield owner, signature, f'var out = new Vector3(); {call}(out).setZero(); return {source}.len2();'
            yield owner, signature, f'Vector3[] empty = new Vector3[1]; try {{ {call}(empty[0]); return -1; }} catch (Exception e) {{ return 7; }}'
            yield owner, signature, (f'var saved = {source}.cpy(); {source}.set(7,8,9); '
                                     f'var copy = {call}(new Vector3()); {source}.set(saved); return copy.y;')
    fmt = 'com.badlogic.gdx.graphics.Pixmap$Format'
    raw = 'com.badlogic.gdx.graphics.g2d.Gdx2DPixmap'
    for method in ('toGdx2DPixmapFormat', 'toGlFormat', 'toGlType'):
        yield fmt, f'{method}({fmt})', f'try {{ Format.{method}(null); return -1; }} catch (Exception e) {{ return 7; }}'
    for code in (-2147483648, -1, 0, 7, 2147483647):
        for owner, name, method in ((fmt, 'Format', 'fromGdx2DPixmapFormat'),
                                    (raw, 'Gdx2DPixmap', 'toGlFormat'), (raw, 'Gdx2DPixmap', 'toGlType')):
            yield owner, method + '(int)', f'try {{ {name}.{method}({code}); return -1; }} catch (Exception e) {{ return 7; }}'
    owner = 'com.badlogic.gdx.Input$Keys'
    for value in [-1, 256]:
        yield owner, 'toString(int)', f'try {{ Keys.toString({value}); return -1; }} catch (Exception e) {{ return 7; }}'
    yield owner, 'valueOf(java.lang.String)', 'try { Keys.valueOf(null); return -1; } catch (Exception e) { return 7; }'


def cases():
    data = inventory()
    for owner, names in data['constants'].items():
        name = owner.rsplit('.', 1)[1].rsplit('$', 1)[-1]
        for field in names:
            yield owner, field, name + '.' + field
    for owner, names in data['enums'].items():
        name = owner.rsplit('.', 1)[1].rsplit('$', 1)[-1]
        for field in names:
            yield owner, field, name + '.' + field + '.name()'
            yield owner, field, name + '.' + field + '.ordinal()'
    for key in range(256):
        yield 'com.badlogic.gdx.Input$Keys', 'toString(int)', f'Keys.toString({key})'
    for value in ['A', 'Z', 'Num 0', 'Unknown', 'L-Shift', 'F24', ':', '', 'a', 'unrecognized-value']:
        yield 'com.badlogic.gdx.Input$Keys', 'valueOf(java.lang.String)', f'Keys.valueOf({json.dumps(value)})'
    for index, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'contractCase{index}()'

    status = 'com.badlogic.gdx.net.HttpStatus'
    for value in (-2147483648, -1, 0, 99, 100, 200, 418, 503, 600, 2147483647):
        yield status, '<init>(int)', f'new HttpStatus({value}).getStatusCode()'
    for constant in data['constants'][status]:
        yield status, 'getStatusCode()', f'new HttpStatus(HttpStatus.{constant}).getStatusCode()'

    fmt = 'com.badlogic.gdx.graphics.Pixmap$Format'
    raw = 'com.badlogic.gdx.graphics.g2d.Gdx2DPixmap'
    for field in data['enums'][fmt]:
        for method in ('toGdx2DPixmapFormat', 'toGlFormat', 'toGlType'):
            yield fmt, f'{method}({fmt})', f'Format.{method}(Format.{field})'
        yield fmt, 'fromGdx2DPixmapFormat(int)', f'Format.fromGdx2DPixmapFormat(Format.toGdx2DPixmapFormat(Format.{field})).name()'
    for code in range(1, 7):
        yield fmt, 'fromGdx2DPixmapFormat(int)', f'Format.fromGdx2DPixmapFormat({code}).ordinal()'
        for method in ('toGlFormat', 'toGlType'):
            yield raw, method + '(int)', f'Gdx2DPixmap.{method}({code})'

    for owner, members in {
        'com.badlogic.gdx.graphics.Texture$TextureFilter': ('getGLEnum()', 'isMipMap()'),
        'com.badlogic.gdx.graphics.Texture$TextureWrap': ('getGLEnum()',),
        'com.badlogic.gdx.graphics.Cubemap$CubemapSide': ('index', 'glEnum', 'getGLEnum()'),
        'com.badlogic.gdx.graphics.glutils.ShapeRenderer$ShapeType': ('getGlType()',),
        'com.badlogic.gdx.graphics.g2d.PixmapPackerIO$ImageFormat': ('getExtension()',),
    }.items():
        name = owner.rsplit('$', 1)[1]
        for i, field in enumerate(data['enums'][owner]):
            for member in members:
                yield owner, member, f'{name}.{field}.{member}'
                yield owner, member, f'{name}.values()[{i}].{member}'
                yield owner, member, f'{name}.valueOf("{field}").{member}'

    justify = 'com.badlogic.gdx.utils.Justify'
    for mode in data['enums'][justify]:
        for method in ('isNone', 'isParagraph', 'isWrappedLines', 'isAllLines', 'isBySpace', 'isByGlyph'):
            yield justify, method + '()', f'Justify.{mode}.{method}()'
        for code in (-1, 0, 9, 10, 32, 65, 160, 0x3000, 0x1f680):
            yield justify, 'matchChar(int)', f'Justify.valueOf("{mode}").matchChar({code})'
    output = 'com.badlogic.gdx.utils.JsonWriter$OutputType'
    strings = ('', 'simple', 'false', 'true', 'null', '123', 'hello there', ' padded', 'padded ',
               'a:b', 'a,b', 'a}', 'a]', 'a{', 'a[', 'a/b', 'x//y', 'x/*y', 'x"y', '"first',
               'x\ny', 'x\ry', 'x\ty', '\\it', 'a\\"b', '雪🚀', 'ab$12', '_ab', '$', '0ab',
               'a-b', 'a.b', ':abc', '{abc', '[abc', '/abc', ',abc', 'a\n"b\\c')
    for mode in data['enums'][output]:
        for text in strings:
            arg = json.dumps(text, ensure_ascii=False)
            yield output, 'quoteName(java.lang.String)', f'OutputType.{mode}.quoteName({arg})'
            yield output, 'quoteValue(java.lang.Object)', f'OutputType.{mode}.quoteValue({arg})'
        for literal in ('null', 'false', 'true', '0', '-19', '2.5', 'Justify.ParagraphBySpace'):
            yield output, 'quoteValue(java.lang.Object)', f'OutputType.valueOf("{mode}").quoteValue({literal})'

    for method in ['isLeft','isRight','isTop','isBottom','isCenterVertical','isCenterHorizontal','toString']:
        for bits in [0,1,2,4,8,16,31,-1]:
            yield 'com.badlogic.gdx.utils.Align',method+'(int)',f'Align.{method}({bits})'
    for method in ['isHigher','isHigherEqual','isLower','isLowerEqual']:
        for major,minor,rev in [(0,99,99),(1,13,99),(1,14,1),(1,14,2),(1,14,3),(1,15,0),(2,0,0),(1,14,2147483647),(1,14,-2147483648)]:
            yield 'com.badlogic.gdx.Version',method+'(int,int,int)',f'Version.{method}({major},{minor},{rev})'


def helpers(language):
    import re
    output = []
    for index, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            output.append(f'static double contractCase{index}() {{ {body} }}')
        else:
            body = body.replace('Vector3[] empty = new Vector3[1]', 'const empty: any = [null]')
            body = re.sub(r'\b[A-Z]\w*\[\] (\w+) =', r'const \1 =', body)
            body = body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)').replace('(null)', '(null as any)')
            output.append(f'function contractCase{index}(): number {{ {body} }}')
    return '\n'.join(output) + '\n'


def java_imports():
    data = inventory()
    return ''.join('import ' + owner.replace('$', '.') + '; ' for owner in list(data['constants']) + list(data['enums']) if not owner.endswith('.ModelTexture'))


def exports():
    data = inventory()
    return ', '.join(owner.rsplit('.', 1)[1].rsplit('$', 1)[-1] for owner in list(data['constants']) + list(data['enums']) if not owner.endswith('.ModelTexture'))
