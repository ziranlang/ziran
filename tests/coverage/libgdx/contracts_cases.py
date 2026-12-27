"""Pinned public tokens, key encoding and real enum identity/lookup behavior.

Names select fixed inventory members. Every expected value is produced by the
upstream JAR at run time, independent of the C implementation's value tables.
"""
import json
from pathlib import Path


def inventory():
    return json.loads(Path(__file__).with_name('contracts_inventory.json').read_text())


MAP_CLASSES = ('com.badlogic.gdx.maps.MapLayer', 'com.badlogic.gdx.maps.tiled.TiledMapTileLayer',
               'com.badlogic.gdx.graphics.g2d.TextureRegion', 'com.badlogic.gdx.maps.tiled.tiles.StaticTiledMapTile')


def map_cases():
    layer, tiled = MAP_CLASSES[:2]
    cell = tiled + '$Cell'
    base = 'var a = new MapLayer(); '
    parents = base+'var b = new MapLayer(); var c = new MapLayer(); a.setParent(b); b.setParent(c); '
    for expr in ['a.getParent() == null ? 1 : 0', 'a.getOpacity()', 'a.isVisible() ? 1 : 0', 'a.getTintColor().a']:
        yield layer, '<init>()', base+'return '+expr+';'
    yield layer, 'getName()', base+'return "".equals(a.getName()) ? 1 : 0;'
    yield layer, 'setName(java.lang.String)', base+'a.setName("layer"); return "layer".equals(a.getName()) ? 1 : 0;'
    yield layer, 'setName(java.lang.String)', base+'a.setName(null); return a.getName() == null ? 1 : 0;'
    yield layer, 'isVisible()', parents+'b.setVisible(false); return a.isVisible() ? 1 : 0;'
    yield layer, 'setVisible(boolean)', base+'a.setVisible(false); return a.isVisible() ? 1 : 0;'
    yield layer, 'getParent()', parents+'return a.getParent() == b ? 1 : 0;'
    parent_sig = 'setParent('+layer+')'
    yield layer, parent_sig, parents+'a.setParent(null); return a.getParent() == null ? 1 : 0;'
    yield layer, parent_sig, parents+'try { a.setParent(a); return -1; } catch (Exception e) { return a.getParent() == b ? 1 : 0; }'
    for prop in ['OffsetX', 'OffsetY', 'ParallaxX', 'ParallaxY', 'Opacity']:
        getter = 'get'+prop+'()'
        yield layer, getter, base+'return a.'+getter+';'
        for value in ['-3.125', '0', '1.123456789']:
            yield layer, 'set'+prop+'(float)', base+f'a.set{prop}({value}f); return a.{getter};'
    opacity = parents+'a.setOpacity(0.5f); b.setOpacity(0.75f); c.setOpacity(2); '
    yield layer, 'getOpacity()', opacity+'return a.getOpacity();'
    yield layer, 'getOpacity()', opacity+'a.getOpacity(); c.setOpacity(-2); return a.getOpacity();'
    tint = parents+'a.getTintColor().set(0.5f,1,0.25f,1); b.getTintColor().set(1,0.5f,0.5f,1); c.getTintColor().set(1,0.25f,1,0.5f); '
    for channel in 'rgba':
        yield layer, 'getCombinedTintColor()', tint+f'return a.getCombinedTintColor().{channel};'
        yield layer, 'getTintColor()', tint+f'a.getCombinedTintColor(); return a.getTintColor().{channel};'
    yield layer, 'getCombinedTintColor()', tint+'var color = a.getCombinedTintColor(); b.getTintColor().g = 0; return color == a.getCombinedTintColor() ? color.g : -1;'
    tint_sig = 'setTintColor(com.badlogic.gdx.graphics.Color)'
    yield layer, tint_sig, tint+'var color = a.getTintColor(); a.setTintColor(b.getTintColor()); b.getTintColor().g = 0; return color == a.getTintColor() ? color.g : -1;'
    offsets = parents+'a.setOffsetX(3); b.setOffsetX(5); c.setOffsetX(-2); a.setOffsetY(-4); b.setOffsetY(7); c.setOffsetY(12); '
    for axis in 'XY':
        getter = 'getRenderOffset'+axis+'()'
        yield layer, getter, offsets+'return a.'+getter+';'
        cached = offsets+'a.getRenderOffsetX(); c.setOffsetX(17); c.setOffsetY(-27); '
        yield layer, getter, cached+'return a.'+getter+';'
        yield layer, 'invalidateRenderOffset()', cached+'a.invalidateRenderOffset(); return a.'+getter+';'
        yield layer, getter, cached+'a.setOffsetY(8); return a.'+getter+';'
        yield layer, parent_sig, cached+'a.setParent(null); return a.'+getter+';'
    grid = 'var grid = new TiledMapTileLayer(3,2,16,24); '
    ctor = '<init>(int,int,int,int)'
    for prop in ['Width', 'Height', 'TileWidth', 'TileHeight']:
        yield tiled, 'get'+prop+'()', grid+'return grid.get'+prop+'();'
        yield tiled, ctor, 'return new TiledMapTileLayer(0,1,-7,0).get'+prop+'();'
    for dims in ['-1,3', '0,-1', '3,-1']:
        yield tiled, ctor, 'try { new TiledMapTileLayer('+dims+',1,1); return -1; } catch (Exception e) { return 1; }'
    read = 'getCell(int,int)'
    write = 'setCell(int,int,'+cell+')'
    placed = grid+'var item = new Cell(); grid.setCell(2,1,item); '
    yield tiled, read, placed+'return grid.getCell(2,1) == item ? 1 : 0;'
    yield tiled, write, placed+'grid.setCell(2,1,null); return grid.getCell(2,1) == null ? 1 : 0;'
    yield tiled, write, placed+'grid.setCell(0,0,item); item.setRotation(7); var other = grid.getCell(0,0); if (other == null) return -1; return other.getRotation();'
    for xy in ['-1,1', '1,-1', '3,0', '0,2', '2147483647,1', '1,0', '2,0']:
        yield tiled, read, placed+'return grid.getCell('+xy+') == null ? 1 : 0;'
        yield tiled, write, placed+'grid.setCell('+xy+',new Cell()); return grid.getCell(2,1) == item ? 1 : 0;'
    for xy in ['-1,1', '1,-1', '3,0', '0,2']:
        yield tiled, write, grid+'grid.setCell('+xy+',new Cell()); return grid.getCell('+xy+') == null ? 1 : 0;'
    yield tiled, write, placed+'var other = new Cell(); grid.setCell(2,1,other); return grid.getCell(2,1) == other ? 1 : 0;'
    yield tiled, read, grid+'var other = new TiledMapTileLayer(3,2,8,8); other.setCell(0,0,new Cell()); return grid.getCell(0,0) == null ? 1 : 0;'
    item = 'var a = new Cell(); '
    for expr in ['a.getRotation()', 'a.getFlipHorizontally() ? 1 : 0', 'a.getFlipVertically() ? 1 : 0', 'a.getTile() == null ? 1 : 0']:
        yield cell, '<init>()', item+'return '+expr+';'
    for axis, other in [('Horizontally','Vertically'),('Vertically','Horizontally')]:
        setup = item+f'a.setFlip{other}(true); '
        yield cell, 'getFlip'+axis+'()', setup+f'return a.getFlip{axis}() ? 1 : 0;'
        for value in ['true','false']:
            yield cell, 'setFlip'+axis+'(boolean)', setup+f'var result = a.setFlip{axis}(true).setFlip{axis}({value}); return result == a ? (a.getFlip{axis}() ? 1 : 0) : -1;'
    for value in ['Cell.ROTATE_90', 'Cell.ROTATE_270', '-7', '2147483647']:
        yield cell, 'getRotation()', item+f'a.setRotation({value}).setFlipVertically(true); return a.getRotation();'
        yield cell, 'setRotation(int)', item+f'return a.setRotation({value}) == a ? a.getRotation() : -1;'



def tile_cases():
    _, tiled, region, tile = MAP_CLASSES
    cell = tiled+'$Cell'
    base = 'var r = new TextureRegion(); '
    yield region, '<init>()', base+'return r.getTexture() == null ? 1 : 0;'
    for prop in ['RegionWidth', 'RegionHeight']:
        yield region, 'get'+prop+'()', base+f'return r.get{prop}();'
    # An untextured setter mutates the UV before the texture access throws.
    setup = base
    for prop, value in [('U', '0.875'), ('V', '-0.25'), ('U2', '-0.375'), ('V2', '0.5')]:
        call = f'r.set{prop}({value}f); '
        yield region, 'set'+prop+'(float)', base+'try { '+call+'return -77; } catch (Exception e) { return r.get'+prop+'(); }'
        setup += 'try { '+call+'} catch (Exception e) { } '
    for prop in ['U', 'V', 'U2', 'V2']:
        yield region, 'get'+prop+'()', setup+'return r.get'+prop+'();'
    for x in ['true','false']:
        for y in ['true','false']:
            flipped = setup+f'r.flip({x},{y}); '
            for prop in ['U', 'V', 'U2', 'V2']:
                yield region, 'flip(boolean,boolean)', flipped+'return r.get'+prop+'();'
            for axis in 'XY':
                yield region, 'isFlip'+axis+'()', flipped+'return r.isFlip'+axis+'() ? 1 : 0;'
    make = base+'var t = new StaticTiledMapTile(r); '
    ctor = '<init>('+region+')'
    yield tile, ctor, make+'return t.getTextureRegion() == r ? 1 : 0;'
    yield tile, ctor, make+'return t.getBlendMode() == BlendMode.ALPHA ? 1 : 0;'
    for prop,typ,vals in [('Id','int',['-7','2147483647']),('OffsetX','float',['1.75f','-0.375f']),('OffsetY','float',['-2.25f','12.5f'])]:
        getter = 'get'+prop+'()'
        yield tile, getter, make+'return t.'+getter+';'
        for value in vals:
            yield tile, 'set'+prop+'('+typ+')', make+f't.set{prop}({value}); return t.{getter};'
    for mode in ['BlendMode.NONE', 'BlendMode.ALPHA', 'null']:
        yield tile, 'setBlendMode(com.badlogic.gdx.maps.tiled.TiledMapTile$BlendMode)', make+f't.setBlendMode({mode}); return t.getBlendMode() == {mode} ? 1 : 0;'
    yield tile, 'getBlendMode()', make+'t.setBlendMode(BlendMode.NONE); return t.getBlendMode() == BlendMode.NONE ? 1 : 0;'
    put = 'setTextureRegion('+region+')'
    yield tile, put, make+'t.setTextureRegion(null); return t.getTextureRegion() == null ? 1 : 0;'
    yield tile, put, make+'var other = new TextureRegion(); t.setTextureRegion(other); return t.getTextureRegion() == other ? 1 : 0;'
    yield tile, 'getTextureRegion()', make+'return t.getTextureRegion() == r ? 1 : 0;'
    copy = make+'t.setBlendMode(BlendMode.NONE); t.setId(42); t.setOffsetX(3); t.setOffsetY(-7); var b = new StaticTiledMapTile(t); t.setId(5); t.setTextureRegion(null); '
    for expr in ['b.getId()', 'b.getOffsetX()', 'b.getOffsetY()', 'b.getTextureRegion() == r ? 1 : 0', 'b.getBlendMode() == BlendMode.ALPHA ? 1 : 0']:
        yield tile, '<init>('+tile+')', copy+'return '+expr+';'
    mounted = make+'var a = new Cell(); '
    put = 'setTile(com.badlogic.gdx.maps.tiled.TiledMapTile)'
    yield cell, put, mounted+'return a.setTile(t) == a ? 1 : 0;'
    yield cell, put, mounted+'a.setTile(t).setTile(null); return a.getTile() == null ? 1 : 0;'
    yield cell, put, mounted+'var b = new StaticTiledMapTile(t); a.setTile(t).setTile(b); return a.getTile() == b ? 1 : 0;'
    yield cell, 'getTile()', mounted+'a.setTile(t); return a.getTile() == t ? 1 : 0;'
    yield cell, 'getTile()', mounted+'a.setTile(t); t.setId(94); var linked = a.getTile(); if (linked == null) return -1; return linked.getId();'


def fixtures():
    yield from tile_cases()
    yield from map_cases()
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
            body = re.sub(r'(?<=\d)f\b', '', body)
            body = re.sub(r'("[^"]*")\.equals\(a.getName\(\)\)', r'\1 === a.getName()', body)
            body = body.replace('Vector3[] empty = new Vector3[1]', 'const empty: any = [null]')
            body = re.sub(r'\b[A-Z]\w*\[\] (\w+) =', r'const \1 =', body)
            body = body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)').replace('(null)', '(null as any)')
            output.append(f'function contractCase{index}(): number {{ {body} }}')
    return '\n'.join(output) + '\n'


def java_imports():
    data = inventory()
    return ''.join('import ' + owner.replace('$', '.') + '; ' for owner in list(data['constants']) + list(data['enums']) + list(MAP_CLASSES) if not owner.endswith('.ModelTexture'))


def exports():
    data = inventory()
    return ', '.join(owner.rsplit('.', 1)[1].rsplit('$', 1)[-1] for owner in list(data['constants']) + list(data['enums']) + list(MAP_CLASSES) if not owner.endswith('.ModelTexture'))
