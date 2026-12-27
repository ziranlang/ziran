"""Tile aliases, coordinate ownership and texture snapshots in libGDX 1.14.2."""
import re

import texture_cases as textures

MAP = 'com.badlogic.gdx.maps.'
TILED = MAP + 'tiled.'
IMAGE = TILED + 'TiledMapImageLayer'
OBJECT = TILED + 'objects.TiledMapTileMapObject'
TILE = TILED + 'TiledMapTile'
STATIC = TILED + 'tiles.StaticTiledMapTile'
REGION = textures.G + 'g2d.TextureRegion'
NEW_TYPES = (IMAGE, OBJECT, TILE)
IMPORTS = textures.IMPORTS + [(name, 'contracts.c') for name in (
    *NEW_TYPES, STATIC, TILE + '.BlendMode', MAP + 'MapLayer', MAP + 'MapObject',
    MAP + 'MapObjects', MAP + 'objects.TextureMapObject')]
imports = textures.imports
SOURCE = textures.START + 'var region=new TextureRegion(t,2,4,15,9); '
BASE = SOURCE + 'var tile=new StaticTiledMapTile(region); '
FLAGS = ('true,true', 'false,true', 'true,false', 'false,false')


def image_layers():
    ctor = f'<init>({REGION},float,float,boolean,boolean)'
    for flags in FLAGS:
        start = SOURCE + f'var a=new TiledMapImageLayer(region,1.123456789f,-7.25f,{flags}); '
        for expr in ('a.getTextureRegion()==region', 'a.getX()', 'a.getY()', 'a.isRepeatX()',
                     'a.isRepeatY()', 'a.getOpacity()', 'a.supportsTransparency()'):
            yield IMAGE, ctor, start + f'return {expr};'
        for axis in 'XY':
            yield IMAGE, f'get{axis}()', start + f'a.setOffset{axis}(78); return a.get{axis}();'
            edit = start + f'a.set{axis}(-9.123456789f); '
            for expr in (f'a.get{axis}()', f'a.getRenderOffset{axis}()'):
                yield IMAGE, f'set{axis}(float)', edit + f'return {expr};'
            yield IMAGE, f'isRepeat{axis}()', start + f'return a.isRepeat{axis}();'
            edit = start + f'a.setRepeat{axis}(!a.isRepeat{axis}()); '
            for other in 'XY':
                yield IMAGE, f'setRepeat{axis}(boolean)', edit + f'return a.isRepeat{other}();'
    start = SOURCE + 'var a=new TiledMapImageLayer(region,2,3,true,false); '
    yield IMAGE, 'getTextureRegion()', start + 'return a.getTextureRegion()==region;'
    for value in ('null', 'new TextureRegion()', 'new TextureRegion(t)'):
        edit = start + f'var next={value}; a.setTextureRegion(next); '
        if value == 'null':
            edit = start + 'a.setTextureRegion(null); '
        check = 'null' if value == 'null' else 'next'
        yield IMAGE, f'setTextureRegion({REGION})', edit + f'return a.getTextureRegion()=={check};'
        yield IMAGE, 'supportsTransparency()', edit + 'return a.supportsTransparency();'
    for source in ('null', 'new TextureRegion()'):
        yield IMAGE, ctor, ('try { new TiledMapImageLayer(' + source + ',0,0,false,false); '
                            'return false; } catch (Exception e) { return true; }')


def tile_objects():
    ctor = f'<init>({TILE},boolean,boolean)'
    for flags in FLAGS:
        start = BASE + f'var a=new TiledMapTileMapObject(tile,{flags}); '
        copy = start + 'var r=a.getTextureRegion(); if(r==null) return -1; '
        for expr in ('r!=region', 'r.getTexture()==t', 'r.getU()', 'r.getU2()', 'r.getV()', 'r.getV2()',
                     'r.getRegionWidth()', 'r.getRegionHeight()', 'region.isFlipX()', 'region.isFlipY()',
                     'a.getScaleX()', 'a.getScaleY()'):
            yield OBJECT, ctor, copy + f'return {expr};'
        for axis in ('Horizontally', 'Vertically'):
            yield OBJECT, f'isFlip{axis}()', start + f'return a.isFlip{axis}();'
            edit = copy + f'a.setFlip{axis}(!a.isFlip{axis}()); '
            for expr in ('a.isFlipHorizontally()', 'a.isFlipVertically()', 'r.isFlipX()', 'r.isFlipY()'):
                yield OBJECT, f'setFlip{axis}(boolean)', edit + f'return {expr};'
        yield OBJECT, 'getTile()', start + 'return a.getTile()==tile;'
        swap = copy + 'var next=new StaticTiledMapTile(new TextureRegion()); a.setTile(next); '
        for expr in ('a.getTile()==next', 'a.getTextureRegion()==r', 'r.getTexture()==t'):
            yield OBJECT, f'setTile({TILE})', swap + f'return {expr};'
    start = BASE + 'var a=new TiledMapTileMapObject(tile,true,false); '
    yield OBJECT, f'setTile({TILE})', start + 'a.setTile(null); return a.getTile()==null;'
    for name in ('TextureMapObject', 'TiledMapTileMapObject', 'MapObject'):
        yield OBJECT, ctor, (start + 'var list=new MapObjects(); list.add(a); list.add(new TextureMapObject()); '
                             f'return list.getByType({name}.class).size;')


def tile_methods():
    start = BASE + 'TiledMapTile a=tile; '
    for field, arg, value in [('Id', 'int', '-71'), ('OffsetX', 'float', '2.123456789f'),
                              ('OffsetY', 'float', '-12.375f'), ('BlendMode', TILE+'$BlendMode', 'BlendMode.NONE'),
                              ('TextureRegion', REGION, 'new TextureRegion(t)')]:
        edit = start + f'var next={value}; '
        # Compare the stored float, since TS literals retain double precision.
        check = '' if arg in ('int', 'float') else '==next'
        yield TILE, f'get{field}()', edit + f'tile.set{field}(next); return a.get{field}(){check};'
        yield TILE, f'set{field}({arg})', edit + f'a.set{field}(next); return tile.get{field}(){check};'
    yield TILE, 'getObjects()', start + 'a.getObjects().add(new MapObject()); return tile.getObjects().getCount();'
    yield TILE, 'getProperties()', start + 'a.getProperties().put("test",7); return tile.getProperties().containsKey("test");'


def fixtures():
    yield from image_layers()
    yield from tile_objects()
    yield from tile_methods()


def type_checks():
    for owner in (*NEW_TYPES, STATIC):
        yield owner, '@type', 'tiledIdentity' + owner.split('.')[-1] + '()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'tiledCase{i}()'


def helpers(language):
    java = language == 'java'
    prefix = ('static Object ' if java else 'function ')
    setup = 'var trace=new TextureTrace(); trace.prepare(); '
    for owner, _, expr in type_checks():
        name = owner.split('.')[-1]
        value, parent, setter, getter = {
            IMAGE: ('new TiledMapImageLayer(region,2,3,false,true)', 'MapLayer', 'setX', 'getX'),
            OBJECT: ('new TiledMapTileMapObject(tile,true,false)', 'TextureMapObject', 'setY', 'getY'),
            TILE: ('tile', 'TiledMapTile', 'setId', 'getId'),
            STATIC: ('tile', 'TiledMapTile', 'setId', 'getId'),
        }[owner]
        body = setup + BASE + f'var value={value}; '
        if java:
            body += (f'Object a=value; Object b=region; if(!(a instanceof {name}) || b instanceof {name} '
                     f'|| !(a instanceof {parent})) return false; {name} alias=({name})a; ')
        else:
            body += (f'const a:unknown=value; if(!ClassReflection.isInstance({name},a) || '
                     f'ClassReflection.isInstance({name},region) || !ClassReflection.isInstance({parent},a)) '
                     f'return false; const alias=a as {name}; ')
        yield f'{prefix}{expr} {{ {body}alias.{setter}(37); return value.{getter}()==37; }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if not java:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('TiledMapTile a=tile', 'const a:TiledMapTile=tile')
            body = body.replace('.class', '').replace('catch (Exception e)', 'catch (e)')
        yield f'{prefix}tiledCase{i}() {{ {setup}{body} }}\n'
