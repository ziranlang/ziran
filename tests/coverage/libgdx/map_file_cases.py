"""Tiled and tIDE map files, animated tiles, and the renderers of tiled maps, on the JVM and ZX.
A map is written once as the JSON of Tiled; tmx() writes the same map as XML. MapTrace says all that a loaded map holds."""
import base64
import gzip
import json
import re
import struct
import zlib
from pathlib import Path
from xml.sax.saxutils import escape, quoteattr

from loaded_cases import IMAGE
from pixmap_cases import FAIL
from skin_file_cases import BEGIN as SKIN_BEGIN, END, ts
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
M, T = G+'maps.', G+'maps.tiled.'
FILE, MANAGER, LOOK, TEXT = G+'files.FileHandle', G+'assets.AssetManager', T+'BaseTiledMapLoader$Parameters', 'java.lang.String'
RESOLVER, IMAGES = G+'assets.loaders.FileHandleResolver', M+'ImageResolver'
ANIMATED, SET = T+'tiles.AnimatedTiledMapTile', T+'TiledMapTileSet'
R, MAP, BATCH = T+'renderers.', T+'TiledMap', G+'graphics.g2d.Batch'
LOADERS = ('TmxMapLoader', 'TmjMapLoader', 'AtlasTmxMapLoader', 'AtlasTmjMapLoader', 'TiledMapLoader', 'TideMapLoader')
BEGIN = SKIN_BEGIN.replace('SkinTrace', 'MapTrace')
INTS, LIST = re.compile(r'new int\[\]\{([^}]*)\}'), r'[\1]'
ACROSS, DOWN, OVER = 1 << 31, 1 << 30, 1 << 29


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def attributes(values, names=None, skip=()):
    out = ''
    for name, value in values.items():
        if name in skip or isinstance(value, (dict, list)) or value is None:
            continue
        value = int(value) if isinstance(value, bool) else value
        out += f' {(names or {}).get(name, name)}={quoteattr(str(value))}'
    return out


def properties(values):
    out = ''
    for p in values.get('properties', ()):
        value = p.get('value')
        head = f'<property name={quoteattr(p["name"])}'+(f' type="{p["type"]}"' if p.get('type', 'string') != 'string' else '')
        if p.get('type') == 'class':
            inner = ''.join(f'<property name="{k}"'+(f'><properties>{"".join(nested(v))}</properties></property>' if isinstance(v, dict) else f' value="{text_of(v)}"/>') for k, v in value.items())
            out += head+f' propertytype="{p["propertytype"]}">'+(f'<properties>{inner}</properties>' if inner else '')+'</property>'
        elif p.get('long'):
            out += head+f'>{escape(value)}</property>'
        else:
            out += head+f' value={quoteattr(text_of(value))}/>'
    return f'<properties>{out}</properties>' if out else ''


def nested(values):
    return [f'<property name="{k}" value="{text_of(v)}"/>' for k, v in values.items()]


def text_of(value):
    return str(value).lower() if isinstance(value, bool) else str(value)


def picture(source, width=5, height=6):
    return f'<image source="{source}" width="{width}" height="{height}"/>'


def shape(o):
    if 'polygon' in o or 'polyline' in o:
        kind = 'polygon' if 'polygon' in o else 'polyline'
        return f'<{kind} points="{" ".join(str(p["x"])+","+str(p["y"]) for p in o[kind])}"/>'
    if 'text' in o:
        return f'<text{attributes(o["text"], skip=("text",))}>{escape(o["text"]["text"])}</text>'
    return ''.join(f'<{kind}/>' for kind in ('ellipse', 'point') if kind in o)


def xml_object(o):
    return f'<object{attributes(o, skip=("ellipse", "point"))}>{properties(o)}{shape(o)}</object>'


def xml_set(s, outer=''):
    if 'tiles' not in s and 'tilewidth' not in s:
        return f'<tileset{attributes(s)}/>'
    out = f'<tileset{attributes(s, skip=("image", "imagewidth", "imageheight"))}>'
    if 'tileoffset' in s:
        out += f'<tileoffset{attributes(s["tileoffset"])}/>'
    if 'image' in s:
        out += picture(s['image'], s.get('imagewidth', 5), s.get('imageheight', 6))
    out += properties(s)
    for t in s.get('tiles', ()):
        out += f'<tile{attributes(t, skip=("image",))}>{properties(t)}'
        if 'image' in t:
            out += picture(t['image'])
        if 'objectgroup' in t:
            out += '<objectgroup>'+''.join(map(xml_object, t['objectgroup']['objects']))+'</objectgroup>'
        if 'animation' in t:
            out += '<animation>'+''.join(f'<frame{attributes(f)}/>' for f in t['animation'])+'</animation>'
        out += '</tile>'
    return out+'</tileset>'


def xml_layer(l):
    kind, own = l['type'], attributes(l, skip=('type', 'image', 'data', 'encoding', 'compression'))
    if kind == 'tilelayer':
        data = l['data'] if isinstance(l['data'], str) else ',\n'.join(map(str, l['data']))
        how = l.get('encoding', 'csv')
        how = (f' encoding="{how}"' if how else '')+(f' compression="{l["compression"]}"' if l.get('compression') else '')
        return f'<layer{own}>{properties(l)}<data{how}>{data}</data></layer>'
    if kind == 'objectgroup':
        return f'<objectgroup{own}>{properties(l)}{"".join(map(xml_object, l["objects"]))}</objectgroup>'
    if kind == 'imagelayer':
        return f'<imagelayer{own}>{picture(l["image"]) if l.get("image") else ""}{properties(l)}</imagelayer>'
    if kind == 'group':
        return f'<group{own}>{properties(l)}{"".join(map(xml_layer, l["layers"]))}</group>'
    return f'<{kind}{own}/>'


def tmx(m):
    return f'<map{attributes(m)}>{properties(m)}{"".join(map(xml_set, m.get("tilesets", ())))}{"".join(map(xml_layer, m.get("layers", ())))}</map>'


def world(layers=(), sets=None, **more):
    return dict(dict(width=3, height=2, tilewidth=2, tileheight=2), **more, tilesets=[SHEET] if sets is None else sets, layers=list(layers))


def prop(name, value, type='string', **more):
    return dict(name=name, value=value, type=type, **more)


def tiles(data, width=3, height=2, **more):
    return dict(type='tilelayer', name='ground', width=width, height=height, data=data, **more)


def objects(*items, **more):
    return dict(type='objectgroup', name='things', objects=list(items), **more)


PROPS = [prop('n', 5, 'int'), prop('f', 2.5, 'float'), prop('b', True, 'bool'), prop('c', '#80112233', 'color'), prop('d', '#112233', 'color'),
         prop('s', 'x y'), prop('p', 'a/b.txt', 'file'), prop('o', 7, 'object'), prop('gone', 99, 'object')]
SHEET = dict(firstgid=1, name='set', tilewidth=2, tileheight=2, image='a.png', imagewidth=5, imageheight=6)
RICH = dict(SHEET, spacing=1, margin=0, tileoffset=dict(x=1, y=3), properties=[prop('kind', 'grass')], tiles=[
    dict(id=0, type='Wall', terrain='0,1,,2', probability=0.5, properties=PROPS[:3], objectgroup=dict(objects=[dict(id=30, x=1, y=1.5, width=2, height=1, name='hit')])),
    dict(id=1, animation=[dict(tileid=0, duration=1000000), dict(tileid=2, duration=5)]), dict(id=50, type='none')])
PICTURES = dict(firstgid=4, name='pictures', tilewidth=5, tileheight=6, tiles=[dict(id=2, image='a.png'), dict(id=5, image='b.png', type='B')])
FLIPS = [ACROSS+1, DOWN+2, ACROSS+DOWN+3, OVER+1, OVER+ACROSS+2, OVER+DOWN+3, OVER+ACROSS+DOWN+4, 5, 0, 77, 1, 2]
SHAPES = [
    dict(id=1, name='box', x=1.5, y=2, width=3, height=1, rotation=30, type='Wall', visible=False), dict(id=2, x=0, y=0),
    dict(id=3, name='round', x=1, y=1, width=2, height=4, ellipse=True), dict(id=4, name='dot', x=3, y=1.25, point=True),
    dict(id=5, x=1, y=2, polygon=[dict(x=0, y=0), dict(x=2, y=1), dict(x=1.5, y=-2)], properties=PROPS), dict(id=6, x=0.5, y=1, polyline=[dict(x=0, y=0), dict(x=2, y=1)]),
    dict(id=7, name='tile', gid=2, x=1, y=2, width=4, height=2, rotation=90), dict(id=8, gid=ACROSS+DOWN+3, x=0, y=1), dict(name='no id', x=1, y=1),
    dict(id=9, x=1, y=1, width=5, height=6, text=dict(text='Hello <you>', fontfamily='Sans', pixelSize=20, wrap=True, color='#ff0010ff', bold=True, italic=True, underline=True, strikeout=True, kerning=False, halign='right', valign='bottom')),
    dict(id=10, x=1, y=1, width=5, height=6, text=dict(text='plain'))]
BASIC = dict(opacity=0.5, visible=False, offsetx=3, offsety=-1.5, parallaxx=0.5, parallaxy=2, tintcolor='#80ff8000')
IDS = [1, 2, 3, 4, 5, 6]
RAW = struct.pack('<6I', *[ACROSS+1, 2, 3, 0, 5, OVER+6])
CLASSES = {'propertyTypes': [
    dict(type='enum', name='E', values=['a']), dict(type='class', name='Empty', members=[]),
    dict(type='class', name='Wall', members=[prop('solid', True, 'bool'), prop('hp', 10, 'int'), prop('look', '#ff112233', 'color'), prop('to', 7, 'object'), prop('n', 1, 'int'),
                                             dict(name='deep', type='class', propertyType='Inner', value={'speed': 2.5})]),
    dict(type='class', name='Inner', members=[prop('speed', 1.5, 'float'), prop('label', 'none')])]}


def packed(compression, data=RAW, **more):
    data = {'': data, 'gzip': gzip.compress(data, mtime=0), 'zlib': zlib.compress(data)}.get(compression, data)
    return tiles(base64.b64encode(data).decode(), encoding='base64', compression=compression, **more)


CUT = base64.b64encode(zlib.compress(RAW)[:9]).decode()
WORLDS = {
    'plain': world([tiles(IDS)]), 'nothing': world(sets=[]), 'layout': world([tiles(IDS, **BASIC, properties=PROPS)], orientation='orthogonal', backgroundcolor='#80ff0000', hexsidelength=4, staggeraxis='y', staggerindex='even', properties=PROPS),
    'rich': world([tiles(IDS)], [RICH]), 'pictures': world([tiles([6, 9, 0, 0, 1, 6])], [PICTURES]), 'two sets': world([tiles([1, 2, 6, 9, 0, 3])], [dict(SHEET, firstgid=1), PICTURES]),
    'flips': world([tiles(FLIPS, 3, 4)], height=4), 'shapes': world([objects(*SHAPES)]), 'layer props': world([objects(properties=PROPS, **BASIC), objects(SHAPES[0], **BASIC)]),
    'staggered': world([objects(*SHAPES[:2])], orientation='staggered', height=5), 'staggered row': world([objects(*SHAPES[:2])], orientation='staggered', height=1),
    'base64': world([packed('')]), 'gzip': world([packed('gzip')]), 'zlib': world([packed('zlib')]), 'odd packing': world([packed('zstd')]),
    'short data': world([packed('', RAW[:22])]), 'short zlib': world([packed('zlib', RAW[:21])]), 'cut zlib': world([tiles(CUT, encoding='base64', compression='zlib')]),
    'not gzip': world([dict(packed('zlib'), compression='gzip')]), 'even data': world([packed('', RAW[:20])]), 'odd encoding': world([dict(tiles('x'), encoding='hex')]),
    'image': world([dict(type='imagelayer', name='sky', image='b.png', offsetx=2, offsety=1.5, repeatx=True, properties=PROPS[:2]), dict(type='imagelayer', name='none', x=4, y=5, repeaty=True)]),
    'groups': world([dict(type='group', name='outer', parallaxx=0.5, parallaxy=2, offsetx=1, opacity=0.5, properties=PROPS[:1], layers=[
        tiles(IDS, parallaxx=0.5, offsety=2), dict(type='group', name='inner', parallaxx=3, tintcolor='#ff00ff00', layers=[objects(SHAPES[1], parallaxy=0.25)]), dict(type='what', name='w')])]),
    'bad property': world(properties=[prop('n', 'x', 'int')]), 'bad type': world(properties=[prop('n', 'x', 'point')]), 'bad object': world(properties=[prop('n', 'x', 'object')]),
    'bad float': world(properties=[prop('n', 'x', 'float')]), 'odd bool': world(properties=[prop('n', 'Yes', 'bool'), prop('m', 'TRUE', 'bool')]), 'class': world(properties=[prop('n', {}, 'class', propertytype='Wall')]),
    'missing image': world([tiles(IDS)], [dict(SHEET, image='gone.png')]), 'wall': world([objects(dict(id=1, x=0, y=0, type='Wall'), dict(id=2, x=0, y=0, type='Wall'))]),
}
OUTSIDE = world([tiles([1, 2, 9, 10, 0, 3])], [SHEET, dict(firstgid=9, source='sub/more.%s')])
TEMPLATES = world([objects(dict(id=1, template='sub/thing.%s', x=1, y=2, name='own', properties=[prop('n', 9, 'int'), prop('q', 'z')]), dict(id=2, template='sub/thing.%s', x=0, y=0), dict(id=3, template='sub/words.%s', x=1, y=1, width=9),
                           dict(id=4, template='sub/shape.%s', x=1, y=1, type='Mine'))], [SHEET, dict(firstgid=9, source='sub/more.%s')])
MORE = dict(name='more', tilewidth=2, tileheight=2, image='../b.png', imagewidth=5, imageheight=6, tileoffset=dict(x=2, y=0))
THINGS = {'thing': dict(tileset=dict(firstgid=1, source='more.%s'), object=dict(gid=2, name='shared', width=4, height=4, properties=PROPS[:3])),
          'words': dict(object=dict(width=5, height=6, text=dict(text='shared', wrap=True, color='#ff0000'))),
          'shape': dict(object=dict(name='shape', type='Wall', width=1, height=1, rotation=5, polygon=[dict(x=0, y=0), dict(x=1, y=1), dict(x=0, y=2)]))}
ATLAS = 'a.png\nsize:5,6\nformat:RGBA8888\nfilter:Nearest,Nearest\nrepeat:none\nset\nbounds:0,0,2,2\nindex:0\nset\nbounds:2,0,2,2\nindex:1\nset\nbounds:0,2,2,2\nindex:3\nset\nbounds:2,2,2,2\nindex:40\none\nbounds:0,4,2,2\npic.png\nbounds:1,1,3,4\n'
ON = [prop('atlas', 't.atlas')]
PACKED = {
    'atlas': world([tiles(IDS)], properties=ON), 'atlas rich': world([tiles(IDS), objects(*SHAPES[:1])], [dict(RICH, spacing=0)], properties=ON),
    'atlas tiles': world([tiles([1, 2, 3, 0, 0, 1])], [dict(firstgid=1, name='none', tilewidth=2, tileheight=2, tiles=[dict(id=1, image='one.png'), dict(id=2, type='x')])], properties=ON),
    'atlas no region': world([tiles(IDS)], [dict(firstgid=1, name='none', tilewidth=2, tileheight=2, tiles=[dict(id=1, image='two.png')])], properties=ON),
    'atlas image': world([dict(type='imagelayer', name='sky', image='atlas_imagelayer/pic.png')], properties=ON),
    'atlas gone': world(properties=[prop('atlas', 'gone.atlas')]), 'no atlas': world(properties=PROPS[:2]), 'no props': world([tiles(IDS)]),
}


def literal(text):
    return json.dumps(text)


def write(name, text):
    return f'g.write({literal(name)},{literal(text)}); '


def fill(value, end):
    return json.loads(json.dumps(value).replace('%s', end))


def files(m, kind):
    """What to write for this map, and the name of its file."""
    m = fill(m, 'tsx' if kind == 'tmx' else 'tsj')
    out = write('m.'+kind, tmx(m) if kind == 'tmx' else json.dumps(m))
    if m is None:
        return out
    if 'sub/' in json.dumps(m):
        xml = kind == 'tmx'
        out = out.replace('thing.tsx', 'thing.tx').replace('words.tsx', 'words.tx').replace('shape.tsx', 'shape.tx').replace('thing.tsj', 'thing.tj').replace('words.tsj', 'words.tj').replace('shape.tsj', 'shape.tj')
        out += write('sub/more.'+('tsx' if xml else 'tsj'), xml_set(MORE) if xml else json.dumps(MORE))
        for name, thing in THINGS.items():
            thing = fill(thing, 'tsx' if xml else 'tsj')
            text = '<template>'+(xml_set(thing['tileset']) if 'tileset' in thing else '')+xml_object(thing['object'])+'</template>' if xml else json.dumps(thing)
            out += write(f'sub/{name}.'+('tx' if xml else 'tj'), text)
    return out


def loads():
    start = BEGIN+IMAGE
    worlds = dict(WORLDS, outside=OUTSIDE, templates=TEMPLATES)
    for kind, name in (('tmx', 'TmxMapLoader'), ('tmj', 'TmjMapLoader')):
        owner = T+name
        for key, m in worlds.items():
            make = start+files(m, kind)+f'var l=new {name}(g.near()); '
            yield owner, f'load({TEXT})', make+safe(f'g.tell(l.load("m.{kind}")); g.ids(l.getIdToObject());')+END
            if key in ('plain', 'rich', 'shapes', 'image', 'groups', 'templates', 'wall', 'class', 'missing image', 'staggered', 'outside', 'two sets'):
                for look in range(1, 5):
                    body = make+write('p.json', json.dumps(CLASSES))+safe(f'g.tell(l.load("m.{kind}",g.look({look})));')+END
                    yield owner, f'load({TEXT},{LOOK})', body
                managed = make+write('p.json', json.dumps(CLASSES))+safe(f'g.tell(g.managed(l,"m.{kind}",%s));')+END
                yield owner, f'loadAsync({MANAGER},{TEXT},{FILE},{LOOK})', managed % 'null'
                yield owner, f'loadSync({MANAGER},{TEXT},{FILE},{LOOK})', managed % 'g.look(1)'
                needs = make+safe(f'g.needs(l.getDependencies("m.{kind}",g.file("m.{kind}",null),%s));')+END
                yield T+f'Base{name[:3]}MapLoader', f'getDependencies({TEXT},{FILE},{LOOK})', needs % 'g.look(2)'
                yield T+f'Base{name[:3]}MapLoader', f'getDependencies({TEXT},{FILE},{LOOK})', needs % 'null'
                yield T+'BaseTiledMapLoader', 'getIdToObject()', make+safe(f'g.log+=l.getIdToObject()==null; l.load("m.{kind}"); g.ids(l.getIdToObject());')+END
                yield T+'TiledMapLoader', f'load({TEXT})', make+safe(f'g.tell(new TiledMapLoader(g.near()).load("m.{kind}"));')+END
        for look in range(5):
            yield owner, f'load({TEXT},{LOOK})', start+write('p.json', json.dumps(dict(propertyTypes=[]) if look else {}))+files(WORLDS['class'], kind)+safe(f'g.tell(new {name}(g.near()).load("m.{kind}",g.look({look})));')+END
        for text in ('{"layers":[]}', '<map', '{', '', '<map><tileset/></map>', '<map><layer width="1" height="1"><data>1</data></layer></map>', '{"tilesets":[],"layers":[{"type":"tilelayer"}]}'):
            if ('<' in text) == (kind == 'tmx') or not text:
                yield owner, f'load({TEXT})', start+write('m.'+kind, text)+safe(f'g.tell(new {name}(g.near()).load("m.{kind}"));')+END
        for name2, s in (('bare', dict(name='bare', tilewidth=2, tileheight=2, tiles=[dict(id=1, type='a')])), ('sheet', SHEET), ('pictures', PICTURES)):
            text = xml_set(s) if kind == 'tmx' else json.dumps(s)
            body = start+write('s.x', text)+f'var l=new {name}(g.near()); '
            yield owner, f'loadTileset({TEXT})', body+safe('g.set(l.loadTileset("s.x"));')+END
            yield owner, f'loadTileset({TEXT},{LOOK})', body+safe('g.set(l.loadTileset("s.x",g.look(1)));')+END
            node = G+('utils.XmlReader$Element' if kind == 'tmx' else 'utils.JsonValue')
            yield T+f'Base{name[:3]}MapLoader', f'loadTileSet({node},{FILE},{IMAGES})', body+safe(f'g.set(l.loadTileSet(g.{kind}("s.x"),g.file("s.x",null),g.pictures()));')+END
        for key in ('plain', 'flips', 'base64', 'gzip', 'zlib', 'odd packing', 'short data', 'short zlib', 'cut zlib', 'not gzip', 'even data', 'odd encoding'):
            layer = WORLDS[key]['layers'][0]
            text = xml_layer(layer) if kind == 'tmx' else json.dumps(layer)
            node = G+('utils.XmlReader$Element' if kind == 'tmx' else 'utils.JsonValue')
            yield T+f'Base{name[:3]}MapLoader', f'getTileIds({node},int,int)', start+write('l.x', text)+safe(f'g.whole(Base{name[:3]}MapLoader.getTileIds(g.{kind}("l.x"),{layer["width"]},{layer["height"]}));')+END
        for args, sig in (('', ''), ('g.near()', RESOLVER)):
            for owned, more in ((name, ''), ('Atlas'+name, '')):
                yield T+owned, f'<init>({sig})', BEGIN+f'var l=new {owned}({args}); g.log+=l.getIdToObject()==null;'+END
        yield T+f'Base{name[:3]}MapLoader', f'<init>({RESOLVER})', BEGIN+f'var l=new {name}(g.near()); g.log+=g.clean(l.resolve("a/b").path());'+END
    yield T+'BaseTiledMapLoader', f'<init>({RESOLVER})', BEGIN+'var l=new TmxMapLoader(g.near()); g.log+=g.clean(l.resolve("c").path());'+END
    for color in ('#80112233', '#112233', '#abc', '#', '#1234567890'):
        yield T+'BaseTiledMapLoader', f'tiledColorToLibGDXColor({TEXT})', f'return BaseTiledMapLoader.tiledColorToLibGDXColor("{color}");'


def atlases():
    start = BEGIN+IMAGE+write('t.atlas', ATLAS)
    for kind, name in (('tmx', 'AtlasTmxMapLoader'), ('tmj', 'AtlasTmjMapLoader')):
        for key, m in PACKED.items():
            make = start+files(m, kind)+f'var l=new {name}(g.near()); '
            yield T+name, f'load({TEXT})', make+safe(f'g.tell(l.load("m.{kind}"));')+END
            yield T+name, f'load({TEXT},{LOOK})', make+safe(f'g.tell(l.load("m.{kind}",g.look(1)));')+END
            managed = make+safe(f'g.tell(g.managed(l,"m.{kind}",%s));')+END
            yield T+name, f'loadAsync({MANAGER},{TEXT},{FILE},{LOOK})', managed % 'null'
            yield T+name, f'loadSync({MANAGER},{TEXT},{FILE},{LOOK})', managed % 'g.look(1)'
            whole = start+files(m, kind)+'var l=new TiledMapLoader(g.near()); '
            yield T+'TiledMapLoader', f'load({TEXT},{LOOK})', whole+safe(f'g.tell(l.load("m.{kind}",g.look(1)));')+END
            yield T+'TiledMapLoader', f'loadAsync({MANAGER},{TEXT},{FILE},{LOOK})', whole+safe(f'g.tell(g.managed(l,"m.{kind}",null));')+END
            yield T+'TiledMapLoader', f'loadSync({MANAGER},{TEXT},{FILE},{LOOK})', whole+safe(f'g.tell(g.managed(l,"m.{kind}",g.look(1)));')+END
            yield T+'TiledMapLoader', f'getDependencies({TEXT},{FILE},{LOOK})', whole+safe(f'g.needs(l.getDependencies("m.{kind}",g.file("m.{kind}",null),null));')+END
        for which in ('Direct', 'AssetManager'):
            owner = T+name+f'$AtlasResolver${which}AtlasResolver'
            for region in ('one', 'gone', 'x/atlas_imagelayer/pic.png', 'atlas_imagelayer', 'x/one'):
                body = start+safe(f'g.picks("{kind}",{"true" if which == "Direct" else "false"},"{region}");')+END
                for member in (f'<init>({G}graphics.g2d.TextureAtlas)' if which == 'Direct' else f'<init>({MANAGER},{TEXT})', 'getAtlas()', f'getImage({TEXT})'):
                    yield owner, member, body
    for ext in ('txt', 'TMX', ''):
        body = start+write('m.'+ext, tmx(WORLDS['plain']))+'var l=new TiledMapLoader(g.near()); '
        yield T+'TiledMapLoader', f'load({TEXT})', body+safe(f'g.tell(l.load("m.{ext}"));')+END
        yield T+'TiledMapLoader', f'getDependencies({TEXT},{FILE},{LOOK})', body+safe(f'g.needs(l.getDependencies("m.{ext}",g.file("m.{ext}",null),g.look(1)));')+END
    for args, sig in (('', ''), ('g.near()', RESOLVER)):
        yield T+'TiledMapLoader', f'<init>({sig})', BEGIN+f'var l=new TiledMapLoader({args}); g.log+=l!=null;'+END
    for i, name in enumerate(('DirectImageResolver', 'AssetManagerImageResolver', 'TextureAtlasImageResolver')):
        for picture_name in ('a.png', 'one', 'gone'):
            body = start+safe(f'g.sought({i},"{picture_name}");')+END
            arg = (G+'utils.ObjectMap', MANAGER, G+'graphics.g2d.TextureAtlas')[i]
            for member in (f'<init>({arg})', f'getImage({TEXT})'):
                yield M+'ImageResolver$'+name, member, body
            yield M+'ImageResolver', f'getImage({TEXT})', body


def sheet(id='one', image='a.png', size='2 x 3', margin='0 x 0', more=''):
    return f'<TileSheet Id="{id}"><Description>d</Description><ImageSource>{image}</ImageSource><Alignment SheetSize="{size}" TileSize="2 x 2" Margin="{margin}" Spacing="0 x 0"/>{more}</TileSheet>'


def tide(sheets, rows, visible='True', more='', head=''):
    rows = ''.join(f'<Row>{r}</Row>' for r in rows)
    return f'<Map Id="m">{head}<TileSheets>{sheets}</TileSheets><Layers><Layer Id="l" Visible="{visible}"><Dimensions LayerSize="3 x 2" TileSize="2 x 2"/><TileArray>{rows}</TileArray>{more}</Layer></Layers></Map>'


FACTS = '<Properties><Property Key="n" Type="Int32">5</Property><Property Key="s" Type="String">a b</Property><Property Key="b" Type="Boolean">TRUE</Property><Property Key="x" Type="Single">2.5</Property></Properties>'
ROWS = ('<TileSheet Ref="one"/><Static Index="1"/><Null Count="1"/><Static Index="2"/>', '<Static Index="0"/><Animated Interval="250"><Frames><Static Index="1"/><TileSheet Ref="two"/><Static Index="0"/></Frames></Animated><Static Index="3"/>')


def tides():
    texts = [tide(sheet()+sheet('two', 'b.png', margin='1 x 1'), ROWS), tide(sheet(more=FACTS)+sheet('two', 'b.png'), ROWS, 'false', FACTS, FACTS), tide(sheet(), ROWS), tide('', ()), tide(sheet(size='2'), ROWS),
             tide(sheet(size='a x b'), ROWS), tide(sheet(), ('<Static Index="1"/>',)), tide(sheet(image='gone.png'), ()), tide(sheet(more=FACTS.replace('>5<', '>x<')), ()), '<Map/>', '<Map', tide(sheet(image='.\\\\a.png'), ())]
    for text in texts:
        make = BEGIN+IMAGE+write('m.tide', text)+'var l=new TideMapLoader(g.near()); '
        yield T+'TideMapLoader', f'load({TEXT})', make+safe('g.tell(l.load("m.tide"));')+END
        yield T+'TideMapLoader', f'load({MANAGER},{TEXT},{FILE},{T}TideMapLoader$Parameters)', make+safe('g.tell(g.managed(l,"m.tide",g.tide()));')+END
        yield T+'TideMapLoader', f'getDependencies({TEXT},{FILE},{T}TideMapLoader$Parameters)', make+safe('g.needs(l.getDependencies("m.tide",g.file("m.tide",null),null));')+END
    for args, sig in (('', ''), ('g.near()', RESOLVER)):
        yield T+'TideMapLoader', f'<init>({sig})', BEGIN+f'var l=new TideMapLoader({args}); g.log+=l!=null;'+END
    yield T+'TideMapLoader$Parameters', '<init>()', 'var g=new MapTrace(); return g.tide().loadedCallback==null;'


def animated():
    init = f'<init>({G}utils.IntArray,{G}utils.Array)', f'<init>(float,{G}utils.Array)'
    for form in range(5):
        make = BEGIN+f'var t=g.moving({form}); '
        for member in ('getAnimationIntervals()', 'getFrameTiles()', init[form > 2]):
            yield ANIMATED, member, make+'g.whole(t.getAnimationIntervals()); g.frames(t);'+END
        for member in ('getCurrentFrameIndex()', 'getCurrentFrame()', 'getOffsetX()', 'getOffsetY()', 'getTextureRegion()', 'updateAnimationBaseTime()'):
            yield ANIMATED, member, make+safe('g.pass(); g.log+=t.getCurrentFrameIndex()+"/"+t.getCurrentFrame().getId()+"/"+g.n(t.getOffsetX())+"/"+g.n(t.getOffsetY())+"/"+t.getTextureRegion().getRegionWidth();')+END
        for call in ('int[]{1000000,1,2}', 'int[]{1}', 'int[]{0,1000000,5}', 'int[]{1,2,3,4}'):
            yield ANIMATED, 'setAnimationIntervals(int[])', make+safe(f'g.pass(); t.setAnimationIntervals(new {call}); g.whole(t.getAnimationIntervals()); g.log+=t.getCurrentFrameIndex();')+END
    make = BEGIN+'var t=g.moving(0); '
    for id in ('5', '-1'):
        for member in ('getId()', 'setId(int)'):
            yield ANIMATED, member, make+f'g.log+=t.getId(); t.setId({id}); g.log+="/"+t.getId();'+END
    for member in ('getBlendMode()', f'setBlendMode({T}TiledMapTile$BlendMode)'):
        yield ANIMATED, member, make+'g.log+=t.getBlendMode(); t.setBlendMode(BlendMode.NONE); g.log+=t.getBlendMode();'+END
    yield ANIMATED, 'getProperties()', make+'t.getProperties().put("a","b"); g.log+=t.getProperties()==t.getProperties(); g.props(t.getProperties());'+END
    yield ANIMATED, 'getObjects()', make+'g.log+=t.getObjects()==t.getObjects(); g.log+=t.getObjects().getCount();'+END
    for call, member in (('setOffsetX(1)', 'setOffsetX(float)'), ('setOffsetY(1)', 'setOffsetY(float)'), ('setTextureRegion(new TextureRegion())', f'setTextureRegion({G}graphics.g2d.TextureRegion)')):
        yield ANIMATED, member, make+safe(f't.{call};')+END


BIG = [1, 2, 3, 4, ACROSS+1, DOWN+2, ACROSS+DOWN+3, OVER+1, OVER+ACROSS+2, OVER+DOWN+3, OVER+ACROSS+DOWN+4, 0, 5, 6, 77, 1, 2, 3, 4, 5]
SKY = dict(type='imagelayer', name='sky', image='b.png', offsetx=2, offsety=1)
SCENES = [
    [tiles(BIG, 5, 4)], [tiles(BIG, 5, 4, offsetx=1.5, offsety=2, parallaxx=0.5, parallaxy=2, tintcolor='#80ff8000', opacity=0.5)],
    [SKY], [dict(SKY, repeatx=True, opacity=0.5, tintcolor='#80ff8000')], [dict(SKY, repeaty=True, parallaxx=0.5, image='a.png', tintcolor='#80ff8000')], [dict(SKY, repeatx=True, repeaty=True)],
    [objects(*SHAPES[:3]), tiles(BIG, 5, 4, visible=False)],
    [dict(type='group', name='g', layers=[tiles(BIG, 5, 4), dict(type='group', name='h', visible=False, layers=[objects(SHAPES[0])]), objects(SHAPES[1])]), objects(SHAPES[2])],
]
WAYS = {'OrthogonalTiledMapRenderer': [{}], 'IsometricTiledMapRenderer': [{}], 'IsometricStaggeredTiledMapRenderer': [{}], 'OrthoCachedTiledMapRenderer': [{}],
        'HexagonalTiledMapRenderer': [dict(staggeraxis='x', staggerindex='even', hexsidelength=1), dict(staggeraxis='y', staggerindex='odd', hexsidelength=1), dict(staggeraxis='y', staggerindex='even', height=5), {}]}
VIEWS = ('r.setView(new Matrix4(),0,0,10,8);', 'r.setView(new Matrix4(),3,-2.5f,4,5);', 'r.setView(g.above(1,0));', 'r.setView(g.above(0.5f,30));')


def scene(layers, set_=None, **more):
    return files(world(layers, [set_ or RICH], **dict(dict(width=5, height=4), **more)), 'tmx')


def renders():
    start = BEGIN+IMAGE+'g.lose(); '
    for name, shapes in WAYS.items():
        owner, cached = R+name, name.startswith('OrthoCached')
        for more in shapes:
            for i, layers in enumerate(SCENES):
                make = start+scene(layers, dict(SHEET, tileoffset=dict(x=1, y=1)), **more)+'var m=new TmxMapLoader(g.near()).load("m.tmx"); '
                ctors = ((f'{MAP}', 'm'), (f'{MAP},float', 'm,0.5f'), (f'{MAP},float,int', 'm,2,3000')) if cached else ((f'{MAP},{BATCH}', 'm,g.pen()'), (f'{MAP},float,{BATCH}', 'm,0.5f,g.pen()'))
                for sig, args in ctors:
                    for v, view in enumerate(VIEWS):
                        if len(shapes) > 1 and v % 2 and i > 1:
                            continue
                        body = make+safe(f'var r=new {name}({args}); g.log=""; {view} r.render();')+END
                        layer = layers[0]['type']
                        yield owner, f'<init>({sig})', body
                        if layer == 'tilelayer':
                            yield owner, f'renderTileLayer({T}TiledMapTileLayer)', body
                        if layer == 'imagelayer':
                            yield (owner if name != 'OrthogonalTiledMapRenderer' else R+'BatchTiledMapRenderer'), f'renderImageLayer({T}TiledMapImageLayer)', body
                        base = owner if cached else R+'BatchTiledMapRenderer'
                        matrix = 'Matrix4' in view
                        sign = f'setView({G}math.Matrix4,float,float,float,float)' if matrix else f'setView({G}graphics.OrthographicCamera)'
                        yield base, sign, body
                        yield base, 'render()', body
                        yield M+'MapRenderer', sign, body
                        yield M+'MapRenderer', 'render()', body
                if i > 5 or i == 0:
                    several = make+safe(f'var r=new {name}({ctors[0][1]}); r.setView(new Matrix4(),0,0,10,8); g.log=""; r.render(new int[]{{{"0" if i != 6 else "2,0"}}});')+END
                    for who in (owner if cached else R+'BatchTiledMapRenderer', M+'MapRenderer'):
                        yield who, 'render(int[])', several
                    drawn = make+safe(f'var r=g.hears("{name}",m); r.setView(new Matrix4(),0,0,10,8); g.log=""; r.render();')+END
                    who = owner if cached else R+'BatchTiledMapRenderer'
                    for whose in (who, T+'TiledMapRenderer'):
                        yield whose, f'renderObject({M}MapObject)', drawn
                        yield whose, f'renderObjects({M}MapLayer)', drawn
                    if not cached:
                        yield who, f'renderMapLayer({M}MapLayer)', drawn
        if not cached:
            make = start+scene(SCENES[0], SHEET, **shapes[0])+'var m=new TmxMapLoader(g.near()).load("m.tmx"); '
            for sig, args in ((MAP, 'm'), (f'{MAP},float', 'm,2.5f')):
                body = make+safe(f'var r=new {name}({args}); g.log=""; r.setView(new Matrix4(),0,0,10,8); r.render(); r.dispose(); g.log+=g.n(r.getUnitScale())+(r.getBatch()!=null)+(r.getMap()==m);')+END
                yield owner, f'<init>({sig})', body
                yield R+'BatchTiledMapRenderer', f'<init>({sig})', body
                yield R+'BatchTiledMapRenderer', 'dispose()', body
            for sig, args in ((f'{MAP},{BATCH}', 'm,p'), (f'{MAP},float,{BATCH}', 'm,2.5f,p')):
                body = make+f'var p=g.pen(); var r=new {name}({args}); r.setView(new Matrix4(),1,2,3,4); g.log=""; var v=r.getViewBounds(); g.log+=g.n(v.x)+g.n(v.y)+g.n(v.width)+g.n(v.height)+g.n(r.getUnitScale())+(r.getBatch()==p)+(r.getMap()==m); r.setMap(null); g.log+=r.getMap()==null; r.dispose();'+END
                for member in (f'<init>({sig})', 'getViewBounds()', 'getUnitScale()', 'getBatch()', 'getMap()', f'setMap({MAP})', 'dispose()'):
                    yield R+'BatchTiledMapRenderer', member, body
    layers = [tiles(BIG, 5, 4), SKY]
    for whose in (R+'OrthoCachedTiledMapRenderer', T+'TiledMapRenderer'):
        for call, sig in (('renderTileLayer(g.tiled(m,0))', f'renderTileLayer({T}TiledMapTileLayer)'), ('renderImageLayer(g.pictured(m,1))', f'renderImageLayer({T}TiledMapImageLayer)')):
            name = 'OrthoCachedTiledMapRenderer(m)' if 'Cached' in whose else 'OrthogonalTiledMapRenderer(m,g.pen())'
            open_, close = ('r.getSpriteCache().beginCache(); ', ' g.log+=r.getSpriteCache().endCache();') if 'Cached' in whose else ('', '')
            yield whose, sig, start+scene(layers, SHEET)+'var m=new TmxMapLoader(g.near()).load("m.tmx"); '+safe(f'var r=new {name}; r.setView(new Matrix4(),0,0,10,8); g.log=""; {open_}r.{call};{close}')+END
    small = [tiles(list(range(1, 7))*20, 12, 10)]
    make = start+scene(small, SHEET, width=12, height=10)+'var m=new TmxMapLoader(g.near()).load("m.tmx"); var r=new OrthoCachedTiledMapRenderer(m); '
    C = R+'OrthoCachedTiledMapRenderer'
    for setup, member in (('', 'isCached()'), ('r.setOverCache(0);', 'setOverCache(float)'), ('r.setMaxTileSize(3,4);', 'setMaxTileSize(float,float)'), ('r.setBlending(true);', 'setBlending(boolean)'), ('r.setOverCache(2);', 'setOverCache(float)')):
        for x, y in ((5, 5), (9, 5), (5, 12), (4.5, 5), (-20, -20)):
            body = make+safe(f'{setup} r.setView(new Matrix4(),5,5,6,6); g.log=""; g.log+=r.isCached(); r.render(); g.log+=r.isCached(); r.setView(new Matrix4(),{x}f,{y}f,6,6); g.log+=r.isCached(); r.render();')+END
            yield C, member, body
            yield C, 'isCached()', body
    yield C, 'invalidateCache()', make+safe('r.setView(new Matrix4(),5,5,6,6); r.render(); g.log=""; r.invalidateCache(); g.log+=r.isCached(); r.render(); g.log+=r.isCached();')+END
    yield C, 'getSpriteCache()', make+'g.log=""; g.log+=(r.getSpriteCache()==r.getSpriteCache())+""+(r.getSpriteCache()!=null);'+END
    yield C, 'dispose()', make+'g.log=""; r.dispose();'+END
    H = R+'HexagonalTiledMapRenderer'
    for more in WAYS['HexagonalTiledMapRenderer']+[dict(height=3, staggeraxis='y')]:
        body = start+scene(small if 'height' not in more else [], SHEET, **dict(dict(width=12, height=10), **more))+'var m=new TmxMapLoader(g.near()).load("m.tmx"); g.log=""; '
        for lost in ('', 'm.getProperties().remove("hexsidelength"); ', 'm.getProperties().remove("hexsidelength"); m.getProperties().remove("tilewidth"); m.getProperties().remove("tileheight"); '):
            show = 'g.log+=g.n(r.getHexSideLength())+r.isStaggerAxisX()+r.isStaggerIndexEven();'
            for member in ('getHexSideLength()', 'isStaggerAxisX()', 'isStaggerIndexEven()'):
                yield H, member, body+lost+safe('var r=new HexagonalTiledMapRenderer(m,g.pen()); '+show)+END
            for call, member in (('setHexSideLength(3.5f)', 'setHexSideLength(float)'), ('setStaggerAxisX(false)', 'setStaggerAxisX(boolean)'), ('setStaggerIndexEven(true)', 'setStaggerIndexEven(boolean)')):
                yield H, member, body+lost+safe(f'var r=new HexagonalTiledMapRenderer(m,g.pen()); r.{call}; '+show)+END


def fixtures():
    for group in (loads, atlases, tides, animated, renders):
        yield from group()


TYPES = tuple(T+n for n in ('BaseTiledMapLoader', 'BaseTmxMapLoader', 'BaseTmjMapLoader', *LOADERS, 'TideMapLoader$Parameters')) + (
    M+'ImageResolver', M+'ImageResolver$DirectImageResolver', M+'ImageResolver$AssetManagerImageResolver', M+'ImageResolver$TextureAtlasImageResolver', ANIMATED, M+'MapRenderer', T+'TiledMapRenderer') + tuple(
    R+n for n in ('BatchTiledMapRenderer', *WAYS)) + tuple(T+f'AtlasTm{k}MapLoader$AtlasResolver${n}AtlasResolver' for k in 'xj' for n in ('Direct', 'AssetManager'))


def type_checks():
    for i, owner in enumerate(TYPES):
        yield owner, TYPE, f'new MapTrace().family({i})'


def cases():
    yield from type_checks()
    seen = {}
    for owner, member, body in fixtures():
        yield owner, member, f'mapFileCase{seen.setdefault(body, len(seen))}()'


def bodies():
    return list(dict.fromkeys(body for _, _, body in fixtures()))


def helpers(language):
    java = language == 'java'
    for i, body in enumerate(bodies()):
        yield f'static Object mapFileCase{i}() {{ {body} }}\n' if java else f'function mapFileCase{i}():any {{ {ts(INTS.sub(LIST, body))} }}\n'


SIMPLE = [n.split('.')[-1].split('$')[-1] for n in TYPES]
QUALIFIED = [n.split('.')[-1].replace('$', '.') for n in TYPES[:-4]]
JAVA = r"""package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.assets.*;
import com.badlogic.gdx.assets.loaders.*;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.maps.*;
import com.badlogic.gdx.maps.objects.*;
import com.badlogic.gdx.maps.tiled.*;
import com.badlogic.gdx.maps.tiled.objects.*;
import com.badlogic.gdx.maps.tiled.renderers.*;
import com.badlogic.gdx.maps.tiled.tiles.*;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.Array;
import java.util.TreeSet;
public final class MapTrace extends SkinTrace {
    static final class InAtlasX extends AtlasTmxMapLoader {
        static ImageResolver of(TextureAtlas a, AssetManager m) { return a != null ? new AtlasResolver.DirectAtlasResolver(a) : new AtlasResolver.AssetManagerAtlasResolver(m, "own.atlas"); }
        static TextureAtlas atlas(ImageResolver r) { return ((AtlasResolver)r).getAtlas(); }
        static String name(boolean direct) { return (direct ? AtlasResolver.DirectAtlasResolver.class : AtlasResolver.AssetManagerAtlasResolver.class).getSimpleName(); }
    }
    static final class InAtlasJ extends AtlasTmjMapLoader {
        static ImageResolver of(TextureAtlas a, AssetManager m) { return a != null ? new AtlasResolver.DirectAtlasResolver(a) : new AtlasResolver.AssetManagerAtlasResolver(m, "own.atlas"); }
        static TextureAtlas atlas(ImageResolver r) { return ((AtlasResolver)r).getAtlas(); }
        static String name(boolean direct) { return (direct ? AtlasResolver.DirectAtlasResolver.class : AtlasResolver.AssetManagerAtlasResolver.class).getSimpleName(); }
    }
    @Override protected Object call(String name, Object[] a) {
        if (name.equals("glBufferData") && a[2] instanceof java.nio.ByteBuffer && (Integer)a[0] == 34962) { java.nio.FloatBuffer b = ((java.nio.ByteBuffer)a[2]).asFloatBuffer(); float[] v = new float[b.limit()]; b.get(v); a = new Object[] {a[0], a[1], v, a[3]}; }
        if (name.equals("glBufferData") && (Integer)a[0] == 34963) { java.nio.ShortBuffer b = a[2] instanceof java.nio.ShortBuffer ? (java.nio.ShortBuffer)a[2] : ((java.nio.ByteBuffer)a[2]).asShortBuffer(); float[] v = new float[b.limit()]; for (int i = 0; i < v.length; i++) v[i] = b.get(i); a = new Object[] {a[0], a[1], v, a[3]}; }
        Object out = super.call(name, a); return name.endsWith("Location") && Integer.valueOf(-1).equals(out) ? ((String)a[1]).length() : out; }
    @Override public String n(double v) { return Math.abs(v) > 1e14 ? Integer.toHexString(Float.floatToIntBits((float)v)) : super.n(v); }
    @Override public String text(Object v) { if (!(v instanceof float[])) return super.text(v); StringBuilder out = new StringBuilder(); for (float x : (float[])v) out.append(out.length() > 0 ? "," : "").append(n(x)); return out.toString(); }
    @Override public String fault(Exception e) { return super.fault(e).replaceAll("NullPointerException: .*", "NullPointerException"); }
    public FileHandleResolver near() { String at = file("near", null).parent().path(); return name -> name.startsWith(at) ? new FileHandle(name) : file(name, null); }
    public BaseTiledMapLoader.Parameters look(int i) {
        BaseTiledMapLoader.Parameters p = new BaseTiledMapLoader.Parameters();
        if (i == 0) return null;
        if (i == 2) { p.generateMipMaps = true; p.textureMinFilter = Texture.TextureFilter.Linear; p.convertObjectToTileSpace = true; }
        if (i == 3) { p.flipY = false; p.textureMagFilter = Texture.TextureFilter.Linear; p.projectFilePath = "p.json"; }
        if (i == 4) { p.flipY = false; p.convertObjectToTileSpace = true; p.projectFilePath = " "; }
        if (i == 1) p.projectFilePath = "p.json";
        return p;
    }
    public TideMapLoader.Parameters tide() { return new TideMapLoader.Parameters(); }
    private String value(Object v) {
        if (v == null) return "null";
        if (v instanceof Number) return n(((Number)v).floatValue());
        if (v instanceof MapObject) return "object " + ((MapObject)v).getName();
        if (v instanceof MapProperties) { String held = log; log = ""; props((MapProperties)v); String out = log; log = held; return out; }
        return v.toString();
    }
    public void props(MapProperties p) { TreeSet<String> names = new TreeSet<String>(); java.util.Iterator<String> it = p.getKeys(); while (it.hasNext()) names.add(it.next()); log += "{"; for (String name : names) log += name + "=" + value(p.get(name)) + ","; log += "}"; }
    private void region(TextureRegion r) { log += r == null ? "none" : "[" + r.getRegionX() + "," + r.getRegionY() + "," + r.getRegionWidth() + "," + r.getRegionHeight() + "]"; }
    private void bounds(Rectangle r) { log += "(" + n(r.x) + "," + n(r.y) + "," + n(r.width) + "," + n(r.height) + ")"; }
    private void object(MapObject o) {
        log += "\n  " + o.getClass().getSimpleName() + " " + o.getName() + o.isVisible() + n(o.getOpacity()) + o.getColor(); props(o.getProperties());
        if (o instanceof RectangleMapObject) bounds(((RectangleMapObject)o).getRectangle());
        if (o instanceof EllipseMapObject) { Ellipse e = ((EllipseMapObject)o).getEllipse(); log += "(" + n(e.x) + "," + n(e.y) + "," + n(e.width) + "," + n(e.height) + ")"; }
        if (o instanceof PointMapObject) at(((PointMapObject)o).getPoint());
        if (o instanceof PolygonMapObject) reals(((PolygonMapObject)o).getPolygon().getTransformedVertices());
        if (o instanceof PolylineMapObject) reals(((PolylineMapObject)o).getPolyline().getTransformedVertices());
        if (o instanceof TextMapObject) { TextMapObject t = (TextMapObject)o; log += n(t.getX()) + "," + n(t.getY()) + "," + n(t.getWidth()) + "," + n(t.getHeight()) + t.getText() + t.getFontFamily() + t.getPixelSize() + t.getHorizontalAlign() + t.getVerticalAlign() + t.isBold() + t.isItalic() + t.isUnderline() + t.isStrikeout() + t.isWrap() + t.isKerning(); }
        if (o instanceof TiledMapTileMapObject) { TiledMapTileMapObject t = (TiledMapTileMapObject)o; log += t.getTile().getId() + "" + t.isFlipHorizontally() + t.isFlipVertically() + n(t.getX()) + "," + n(t.getY()) + "," + n(t.getScaleX()) + "," + n(t.getScaleY()) + "," + n(t.getRotation()); }
    }
    private void tile(TiledMapTile t) {
        log += "\n " + t.getClass().getSimpleName() + t.getId() + t.getBlendMode() + n(t.getOffsetX()) + "," + n(t.getOffsetY()); region(t.getTextureRegion()); props(t.getProperties());
        if (t instanceof AnimatedTiledMapTile) whole(((AnimatedTiledMapTile)t).getAnimationIntervals());
        for (MapObject o : t.getObjects()) object(o);
    }
    public void set(TiledMapTileSet s) { log += "\nset " + s.getName() + s.size(); props(s.getProperties()); java.util.TreeMap<Integer, TiledMapTile> all = new java.util.TreeMap<Integer, TiledMapTile>(); for (TiledMapTile t : s) all.put(t.getId(), t); for (TiledMapTile t : all.values()) tile(t); }
    private void layer(MapLayer l) {
        log += "\n" + l.getClass().getSimpleName() + " " + l.getName() + n(l.getOpacity()) + l.isVisible() + n(l.getOffsetX()) + "," + n(l.getOffsetY()) + "," + n(l.getParallaxX()) + "," + n(l.getParallaxY()) + l.getTintColor() + (l.getParent() == null ? "" : l.getParent().getName()); props(l.getProperties());
        for (MapObject o : l.getObjects()) object(o);
        if (l instanceof MapGroupLayer) for (MapLayer c : ((MapGroupLayer)l).getLayers()) layer(c);
        if (l instanceof TiledMapImageLayer) { TiledMapImageLayer i = (TiledMapImageLayer)l; log += n(i.getX()) + "," + n(i.getY()) + i.isRepeatX() + i.isRepeatY(); region(i.getTextureRegion()); }
        if (l instanceof TiledMapTileLayer) { TiledMapTileLayer t = (TiledMapTileLayer)l; log += t.getWidth() + "x" + t.getHeight() + "x" + t.getTileWidth() + "x" + t.getTileHeight(); for (int y = 0; y < t.getHeight(); y++) for (int x = 0; x < t.getWidth(); x++) { TiledMapTileLayer.Cell c = t.getCell(x, y); log += c == null ? "|-" : "|" + (c.getTile() == null ? "none" : c.getTile().getId()) + (c.getFlipHorizontally() ? "h" : "") + (c.getFlipVertically() ? "v" : "") + c.getRotation(); } }
    }
    public void tell(TiledMap m) { log += "\nmap "; props(m.getProperties()); for (TiledMapTileSet s : m.getTileSets()) set(s); for (MapLayer l : m.getLayers()) layer(l); gone(m); }
    private void gone(TiledMap m) { String held = log; log = ""; m.dispose(); String[] all = log.split(";"); java.util.Arrays.sort(all); log = held + String.join(";", all); }
    public void ids(IntMap<MapObject> all) { log += "\nids " + all.size; for (int i = 0; i < 40; i++) if (all.get(i) != null) log += "," + i + all.get(i).getClass().getSimpleName(); }
    public TiledMap managed(AssetLoader l, String name, AssetLoaderParameters p) {
        AssetManager m = new AssetManager(near()); m.setLoader(TiledMap.class, l); m.load(name, TiledMap.class, p);
        for (int i = 0; i < 200 && !m.update(); i++) Thread.yield(); m.finishLoading(); return m.get(name, TiledMap.class);
    }
    public void needs(Array<AssetDescriptor> all) { for (AssetDescriptor d : all) { log += clean(d.fileName) + d.type.getSimpleName(); if (d.params instanceof TextureLoader.TextureParameter) { TextureLoader.TextureParameter p = (TextureLoader.TextureParameter)d.params; log += "" + p.genMipMaps + p.minFilter + p.magFilter; } log += ";"; } }
    public XmlReader.Element tmx(String name) { return new XmlReader().parse(file(name, null)); }
    public JsonValue tmj(String name) { return new JsonReader().parse(file(name, null)); }
    public ImageResolver pictures() { return name -> { log += "ask " + clean(name) + ";"; return new TextureRegion(paper()); }; }
    private AssetManager holding(TextureAtlas a) {
        AssetManager m = new AssetManager(near()); if (a == null) { m.load("a.png", Texture.class); m.finishLoading(); return m; }
        m.setLoader(TextureAtlas.class, new SynchronousAssetLoader<TextureAtlas, AssetLoaderParameters<TextureAtlas>>(near()) { public Array<AssetDescriptor> getDependencies(String name, FileHandle file, AssetLoaderParameters<TextureAtlas> p) { return null; } public TextureAtlas load(AssetManager manager, String name, FileHandle file, AssetLoaderParameters<TextureAtlas> p) { return a; } });
        m.load("own.atlas", TextureAtlas.class); m.finishLoading(); return m;
    }
    public void picks(String kind, boolean direct, String name) { TextureAtlas a = new TextureAtlas(file("t.atlas", null)); boolean x = kind.equals("tmx"); AssetManager m = direct ? null : holding(a); ImageResolver r = x ? InAtlasX.of(direct ? a : null, m) : InAtlasJ.of(direct ? a : null, m); log = ""; log += (x ? InAtlasX.atlas(r) : InAtlasJ.atlas(r)) == a; region(r.getImage(name)); }
    public void sought(int i, String name) {
        ImageResolver r; Texture t = paper(); ObjectMap<String, Texture> all = new ObjectMap<String, Texture>(); all.put("a.png", t);
        if (i == 0) r = new ImageResolver.DirectImageResolver(all); else if (i == 1) r = new ImageResolver.AssetManagerImageResolver(holding(null)); else r = new ImageResolver.TextureAtlasImageResolver(new TextureAtlas(file("t.atlas", null)));
        log = ""; region(r.getImage(name));
    }
    public AnimatedTiledMapTile moving(int form) {
        Array<StaticTiledMapTile> l = new Array<StaticTiledMapTile>(); Texture t = paper(); for (int i = 0; i < (form == 2 ? 0 : 3); i++) { StaticTiledMapTile s = new StaticTiledMapTile(new TextureRegion(t, 0, 0, i % 2 + 1, 1)); s.setId(10 + i); s.setOffsetX(i + 0.5f); s.setOffsetY(-i); l.add(s); }
        log = ""; if (form == 0) return new AnimatedTiledMapTile(IntArray.with(1000000, 5, 6), l); if (form == 1) return new AnimatedTiledMapTile(IntArray.with(0, 1000000, 6), l); if (form == 2) return new AnimatedTiledMapTile(new IntArray(), l); return new AnimatedTiledMapTile(form == 3 ? 500.5f : 0, l);
    }
    public void frames(AnimatedTiledMapTile t) { for (StaticTiledMapTile f : t.getFrameTiles()) log += f.getId() + ";"; }
    public void pass() { long start = System.nanoTime(); while (System.nanoTime() - start < 3000000) {} AnimatedTiledMapTile.updateAnimationBaseTime(); }
    public OrthographicCamera above(float zoom, float turn) { OrthographicCamera c = new OrthographicCamera(8, 6); c.position.set(4, 3, 0); c.zoom = zoom; c.rotate(turn); c.update(); return c; }
    public Batch pen() {
        SpriteBatch b = new SpriteBatch(10, new ShaderProgram("a", "b")) {
            @Override public void begin() { log += "begin;"; } @Override public void end() { log += "end;"; } @Override public void dispose() { log += "dispose;"; } @Override public void setProjectionMatrix(Matrix4 m) { reals(m.val); }
            @Override public void draw(Texture t, float[] v, int from, int count) { log += from + "/" + count + t.getWidth(); reals(v); }
        }; b.setColor(1, 0.5f, 0.75f, 0.9f); log = ""; return b;
    }
    public TiledMapRenderer hears(String name, TiledMap m) {
        Batch b = name.startsWith("OrthoC") ? null : pen();
        switch (name) {
        case "OrthogonalTiledMapRenderer": return new OrthogonalTiledMapRenderer(m, b) { @Override public void renderObject(MapObject o) { log += "see " + o.getName() + ";"; } };
        case "IsometricTiledMapRenderer": return new IsometricTiledMapRenderer(m, b) { @Override public void renderObject(MapObject o) { log += "see " + o.getName() + ";"; } };
        case "IsometricStaggeredTiledMapRenderer": return new IsometricStaggeredTiledMapRenderer(m, b) { @Override public void renderObject(MapObject o) { log += "see " + o.getName() + ";"; } };
        case "HexagonalTiledMapRenderer": return new HexagonalTiledMapRenderer(m, b) { @Override public void renderObject(MapObject o) { log += "see " + o.getName() + ";"; } };
        default: return new OrthoCachedTiledMapRenderer(m) { @Override public void renderObject(MapObject o) { log += "see " + o.getName() + ";"; } };
        }
    }
    public TiledMapTileLayer tiled(TiledMap m, int i) { return (TiledMapTileLayer)m.getLayers().get(i); }
    public TiledMapImageLayer pictured(TiledMap m, int i) { return (TiledMapImageLayer)m.getLayers().get(i); }
    @Override public String family(int i) { Class[] all = {%CLASSES%}; return i < all.length ? all[i].getSimpleName() : i < all.length + 2 ? InAtlasX.name(i == all.length) : InAtlasJ.name(i == all.length + 2); }
}
"""

TS = r'''
const MAP_RENDERERS:any={OrthogonalTiledMapRenderer,IsometricTiledMapRenderer,IsometricStaggeredTiledMapRenderer,HexagonalTiledMapRenderer};
const mapKind=(v:any):string=>v.__gdxConcreteClass.split(".").pop();
export class MapTrace extends SkinTrace {
    call(name:string,a:any[]):any { const out=super.call(name,a); return name.endsWith("Location")&&out===-1 ? a[1].length : out; }
    n(v:number):string { return Math.abs(v)>1e14 ? (NumberUtils.floatToIntBits(v)>>>0).toString(16) : super.n(v); }
    text(v:any):string { if(v===null||typeof v!=="object"||typeof v.limit==="function") return super.text(v); const out:string[]=[]; for(let i=0;i<v.length;i++) out.push(this.n(v[i])); return out.join(","); }
    near():any { const at=this.file("near",null).parent().path(); return {resolve:(name:string)=>this.file(name.startsWith(at+"/") ? name.slice(at.length+1) : name,null)}; }
    look(i:number):any {
        const p:any=new MapParameters();
        if(i===0) return null;
        if(i===2) { p.generateMipMaps=true; p.textureMinFilter=TextureFilter.Linear; p.convertObjectToTileSpace=true; }
        if(i===3) { p.flipY=false; p.textureMagFilter=TextureFilter.Linear; p.projectFilePath="p.json"; }
        if(i===4) { p.flipY=false; p.convertObjectToTileSpace=true; p.projectFilePath=" "; }
        if(i===1) p.projectFilePath="p.json";
        return p;
    }
    tide():any { return new TideParameters(); }
    held2(v:any):string {
        if(v===null||v===undefined) return "null";
        if(typeof v==="number") return this.n(Math.fround(v));
        if(typeof v!=="object") return ""+v;
        if(mapKind(v).endsWith("MapObject")) return "object "+v.getName();
        if(mapKind(v)==="MapProperties") { const held=this.log; this.log=""; this.props(v); const out=this.log; this.log=held; return out; }
        return v.toString();
    }
    props(p:any):void { const names:string[]=[]; for(const it=p.getKeys();it.hasNext();) names.push(it.next()); names.sort(); this.log+="{"; for(const name of names) this.log+=name+"="+this.held2(p.get(name))+","; this.log+="}"; }
    region(r:any):void { this.log+=r===null ? "none" : "["+r.getRegionX()+","+r.getRegionY()+","+r.getRegionWidth()+","+r.getRegionHeight()+"]"; }
    bounds(r:any):void { this.log+="("+this.n(r.x)+","+this.n(r.y)+","+this.n(r.width)+","+this.n(r.height)+")"; }
    object(o:any):void {
        const kind=mapKind(o), n=(v:number)=>this.n(v); this.log+="\n  "+kind+" "+o.getName()+o.isVisible()+n(o.getOpacity())+o.getColor().toString(); this.props(o.getProperties());
        if(kind==="RectangleMapObject") this.bounds(o.getRectangle());
        if(kind==="EllipseMapObject") this.bounds(o.getEllipse());
        if(kind==="PointMapObject") this.at(o.getPoint());
        if(kind==="PolygonMapObject") this.reals(o.getPolygon().getTransformedVertices());
        if(kind==="PolylineMapObject") this.reals(o.getPolyline().getTransformedVertices());
        if(kind==="TextMapObject") this.log+=n(o.getX())+","+n(o.getY())+","+n(o.getWidth())+","+n(o.getHeight())+o.getText()+o.getFontFamily()+o.getPixelSize()+o.getHorizontalAlign()+o.getVerticalAlign()+o.isBold()+o.isItalic()+o.isUnderline()+o.isStrikeout()+o.isWrap()+o.isKerning();
        if(kind==="TiledMapTileMapObject") this.log+=o.getTile().getId()+""+o.isFlipHorizontally()+o.isFlipVertically()+n(o.getX())+","+n(o.getY())+","+n(o.getScaleX())+","+n(o.getScaleY())+","+n(o.getRotation());
    }
    tile(t:any):void {
        const kind=mapKind(t); this.log+="\n "+kind+t.getId()+t.getBlendMode().toString()+this.n(t.getOffsetX())+","+this.n(t.getOffsetY()); this.region(t.getTextureRegion()); this.props(t.getProperties());
        if(kind==="AnimatedTiledMapTile") this.whole(t.getAnimationIntervals());
        for(const it=t.getObjects().iterator();it.hasNext();) this.object(it.next());
    }
    set(s:any):void { this.log+="\nset "+s.getName()+s.size(); this.props(s.getProperties()); const all:any[]=[]; for(const it=s.iterator();it.hasNext();) all.push(it.next()); all.sort((a:any,b:any)=>a.getId()-b.getId()); for(const t of all) this.tile(t); }
    layer(l:any):void {
        const kind=mapKind(l), n=(v:number)=>this.n(v);
        this.log+="\n"+kind+" "+l.getName()+n(l.getOpacity())+l.isVisible()+n(l.getOffsetX())+","+n(l.getOffsetY())+","+n(l.getParallaxX())+","+n(l.getParallaxY())+l.getTintColor().toString()+(l.getParent()===null ? "" : l.getParent().getName()); this.props(l.getProperties());
        for(const it=l.getObjects().iterator();it.hasNext();) this.object(it.next());
        if(kind==="MapGroupLayer") for(const it=l.getLayers().iterator();it.hasNext();) this.layer(it.next());
        if(kind==="TiledMapImageLayer") { this.log+=n(l.getX())+","+n(l.getY())+l.isRepeatX()+l.isRepeatY(); this.region(l.getTextureRegion()); }
        if(kind==="TiledMapTileLayer") { this.log+=l.getWidth()+"x"+l.getHeight()+"x"+l.getTileWidth()+"x"+l.getTileHeight(); for(let y=0;y<l.getHeight();y++) for(let x=0;x<l.getWidth();x++) { const c=l.getCell(x,y); this.log+=c===null ? "|-" : "|"+(c.getTile()===null ? "none" : c.getTile().getId())+(c.getFlipHorizontally() ? "h" : "")+(c.getFlipVertically() ? "v" : "")+c.getRotation(); } }
    }
    tell(m:any):void { this.log+="\nmap "; this.props(m.getProperties()); for(const it=m.getTileSets().iterator();it.hasNext();) this.set(it.next()); for(const it=m.getLayers().iterator();it.hasNext();) this.layer(it.next()); this.gone(m); }
    gone(m:any):void { const held=this.log; this.log=""; m.dispose(); this.log=held+this.log.split(";").filter(v=>v!=="").sort().join(";"); }
    ids(all:any):void { this.log+="\nids "+all.size; for(let i=0;i<40;i++) if(all.get(i)!==null) this.log+=","+i+mapKind(all.get(i)); }
    managed(l:any,name:string,p:any):any { const m:any=new AssetManager(this.near()); m.setLoader(TiledMap,l); m.load(name,TiledMap,p); for(let i=0;i<200&&!m.update();i++) {} m.finishLoading(); return m.get(name,TiledMap); }
    needs(all:any):void { for(let i=0;i<all.size;i++) { const d=all.get(i), p=d.params; this.log+=this.clean(d.fileName)+ClassReflection.getSimpleName(d.type); if(p!==null&&p!==undefined) this.log+=""+p.genMipMaps+p.minFilter.toString()+p.magFilter.toString(); this.log+=";"; } }
    tmx(name:string):any { return new XmlReader().parse(this.file(name,null)); }
    tmj(name:string):any { return new JsonReader().parse(this.file(name,null)); }
    pictures():any { return {getImage:(name:string)=>{ this.log+="ask "+this.clean(name)+";"; return new TextureRegion(this.paper()); }}; }
    holding(a:any):any {
        const m:any=new AssetManager(this.near()); if(a===null) { m.load("a.png",AssetTexture); m.finishLoading(); return m; }
        const l:any=new SynchronousAssetLoader(this.near()); l.getDependencies=()=>null; l.load=()=>a; m.setLoader(TextureAtlas,l); m.load("own.atlas",TextureAtlas); m.finishLoading(); return m;
    }
    picks(kind:string,direct:boolean,name:string):void { const a:any=new TextureAtlas(this.file("t.atlas",null)), from:any=kind==="tmx" ? AtlasTmxMapLoader : AtlasTmjMapLoader; const r=direct ? new from.DirectAtlasResolver(a) : new from.AssetManagerAtlasResolver(this.holding(a),"own.atlas"); this.log=""; this.log+=r.getAtlas()===a; this.region(r.getImage(name)); }
    sought(i:number,name:string):void {
        const all:any=new ObjectMap<string,any>(); all.put("a.png",this.paper());
        const r:any=i===0 ? new DirectImageResolver(all) : i===1 ? new AssetManagerImageResolver(this.holding(null)) : new TextureAtlasImageResolver(new TextureAtlas(this.file("t.atlas",null)) as any); this.log=""; this.region(r.getImage(name));
    }
    moving(form:number):any {
        const l:any=new FrameList<any>(), t=this.paper(); for(let i=0;i<(form===2 ? 0 : 3);i++) { const s:any=new StaticTiledMapTile(new TextureRegion(t,0,0,i%2+1,1)); s.setId(10+i); s.setOffsetX(i+0.5); s.setOffsetY(-i); l.add(s); }
        this.log=""; if(form===0) return new AnimatedTiledMapTile(IntArray.with([1000000,5,6]),l); if(form===1) return new AnimatedTiledMapTile(IntArray.with([0,1000000,6]),l); if(form===2) return new AnimatedTiledMapTile(new IntArray(),l); return new AnimatedTiledMapTile(form===3 ? 500.5 : 0,l);
    }
    frames(t:any):void { for(const f of t.getFrameTiles()) this.log+=f.getId()+";"; }
    pass():void { const start=Date.now(); while(Date.now()-start<3) {} AnimatedTiledMapTile.updateAnimationBaseTime(); }
    above(zoom:number,turn:number):any { const c:any=new OrthographicCamera(8,6); c.position.set(4,3,0); c.zoom=zoom; c.rotate(turn); c.update(); return c; }
    pen():any {
        const color=new Color(1,0.5,0.75,Math.fround(0.9));
        return {getColor:()=>color,begin:()=>{ this.log+="begin;"; },end:()=>{ this.log+="end;"; },dispose:()=>{ this.log+="dispose;"; },setProjectionMatrix:(m:any)=>{ this.reals(m.val); },
            draw:(t:any,v:any,from:number,count:number)=>{ this.log+=from+"/"+count+t.getWidth(); this.reals(v); }};
    }
    hears(name:string,m:any):any { const b=this.pen(); const r:any=name in MAP_RENDERERS ? new MAP_RENDERERS[name](m,b) : new OrthoCachedTiledMapRenderer(m); r.renderObject=(o:any)=>{ this.log+="see "+o.getName()+";"; }; return r; }
    tiled(m:any,i:number):any { return m.getLayers().get(i); }
    pictured(m:any,i:number):any { return m.getLayers().get(i); }
    family(i:number):string { return ClassReflection.getSimpleName(([%NAMES%,(AtlasTmxMapLoader as any).DirectAtlasResolver,(AtlasTmxMapLoader as any).AssetManagerAtlasResolver,(AtlasTmjMapLoader as any).DirectAtlasResolver,(AtlasTmjMapLoader as any).AssetManagerAtlasResolver] as any[])[i]); }
}
'''

NAMES = {
    'maps': 'ImageResolver DirectImageResolver AssetManagerImageResolver TextureAtlasImageResolver AnimatedTiledMapTile BaseTiledMapLoader BaseTmxMapLoader BaseTmjMapLoader TmxMapLoader TmjMapLoader AtlasTmxMapLoader AtlasTmjMapLoader TiledMapLoader TideMapLoader',
    'maprenderers': 'MapRenderer TiledMapRenderer BatchTiledMapRenderer '+' '.join(WAYS), 'contracts': 'TiledMap StaticTiledMapTile TextureFilter TextureRegion TextureAtlas', 'records': 'XmlReader JsonReader',
    'collections': 'ObjectMap', 'arrays': 'IntArray', 'vector3': 'OrthographicCamera', 'color': 'Color NumberUtils', 'assets': 'AssetManager SynchronousAssetLoader',
}


def imports(directory):
    directory = Path(directory)
    java = JAVA.replace('%CLASSES%', ', '.join(f'{n}.class' for n in QUALIFIED))
    (directory/'fixture/MapTrace.java').write_text(java)
    m = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    text = trace.read_text()
    held = set(re.findall(r'\b\w+\b', ' '.join(n.split(' as ')[-1] for line in re.findall(r'import (?:type )?\{([^}]*)\}', text) for n in line.split(','))))
    head = f'import {{Parameters as TideParameters}} from {m}maps.c";\nimport {{Parameters as MapParameters}} from {m}records.c";\n'
    for module, names in NAMES.items():
        wanted = [n for n in names.split() if n not in held]
        if wanted:
            head += f'import {{{", ".join(wanted)}}} from {m}{module}.c";\n'
    names = ','.join('TideParameters' if n == 'Parameters' else n for n in SIMPLE[:-4])
    trace.write_text(head+text+TS.replace('%NAMES%', names))
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.MapTrace gl-trace.ts\n')
    loaders = [*LOADERS, 'BaseTiledMapLoader', 'BaseTmxMapLoader', 'BaseTmjMapLoader']
    out = 'import probes.MapTrace;\n'+''.join(f'import {T}{n};\n' for n in loaders)+''.join(f'import {R}{n};\n' for n in WAYS)
    return out, f'import {{MapTrace}} from "./gl-trace.ts";\nimport {{{", ".join(loaders)}}} from {m}maps.c";\nimport {{{", ".join(WAYS)}}} from {m}maprenderers.c";\n'
