"""Pinned public tokens, key encoding and real enum identity/lookup behavior.

Names select fixed inventory members. Every expected value is produced by the
upstream JAR at run time, independent of the C implementation's value tables.
"""
import json
from pathlib import Path


def inventory():
    return json.loads(Path(__file__).with_name('contracts_inventory.json').read_text())


MAP_CLASSES = ('com.badlogic.gdx.maps.MapLayer', 'com.badlogic.gdx.maps.tiled.TiledMapTileLayer',
               'com.badlogic.gdx.graphics.g2d.TextureRegion', 'com.badlogic.gdx.maps.tiled.tiles.StaticTiledMapTile',
               'com.badlogic.gdx.maps.MapProperties', 'com.badlogic.gdx.maps.MapObject',
               'com.badlogic.gdx.maps.MapObjects', 'com.badlogic.gdx.maps.MapLayers', 'com.badlogic.gdx.maps.MapGroupLayer')


MAP_TYPES = ('com.badlogic.gdx.maps.Map', 'com.badlogic.gdx.maps.tiled.TiledMap')
TILE_SETS = ('com.badlogic.gdx.maps.tiled.TiledMapTileSet', 'com.badlogic.gdx.maps.tiled.TiledMapTileSets')
OBJECT_SHAPES = ('Rectangle', 'Circle', 'Ellipse', 'Point', 'Polygon', 'Polyline', 'Text', 'Texture')
OBJECT_CLASSES = tuple('com.badlogic.gdx.maps.objects.'+shape+'MapObject' for shape in OBJECT_SHAPES)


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
    _, tiled, region, tile = MAP_CLASSES[:4]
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


def metadata_cases():
    layer, _, _, tile, props, obj, objects, layers, group = MAP_CLASSES
    base = 'var p = new MapProperties(); '
    stored = base+'var a = new MapObject(); p.put("item", a); '
    yield props, '<init>()', base+'return p.containsKey("item") ? 1 : 0;'
    yield props, 'get(java.lang.String)', base+'return p.get("item") == null ? 1 : 0;'
    yield props, 'get(java.lang.String)', stored+'return p.get("item") == a ? 1 : 0;'
    typed = 'get(java.lang.String,java.lang.Class)'
    defaulted = 'get(java.lang.String,java.lang.Object,java.lang.Class)'
    yield props, typed, stored+'return p.get("item", MapObject.class) == a ? 1 : 0;'
    yield props, typed, stored+'return p.get("missing", MapObject.class) == null ? 1 : 0;'
    for setup in ['', 'p.put("item", null); ', 'p.clear(); ']:
        yield props, defaulted, stored+setup+'var other = new MapObject(); return p.get("item", other, MapObject.class) == other ? 1 : 0;'
    yield props, 'put(java.lang.String,java.lang.Object)', stored+'p.put("item", p); return p.get("item") == p ? 1 : 0;'
    yield props, 'put(java.lang.String,java.lang.Object)', stored+'p.put("item", null); return p.get("item") == null ? 1 : 0;'
    yield props, 'containsKey(java.lang.String)', stored+'p.put("empty", null); return p.containsKey("empty") ? 1 : 0;'
    yield props, 'containsKey(java.lang.String)', stored+'return p.containsKey("Item") ? 1 : 0;'
    yield props, 'remove(java.lang.String)', stored+'p.remove("item"); return p.containsKey("item") ? 1 : 0;'
    yield props, 'clear()', stored+'p.put("second", null); p.clear(); return p.getKeys().hasNext() ? 1 : 0;'
    yield props, 'getKeys()', stored+'var it = p.getKeys(); var key = it.next(); return p.get(key) == a && !it.hasNext() ? 1 : 0;'
    yield props, 'getValues()', stored+'var it = p.getValues(); return it.next() == a && !it.hasNext() ? 1 : 0;'
    merged = stored+'var q = new MapProperties(); q.put("old", "v"); q.putAll(p); p.clear(); '
    for expr in ['q.get("item") == a', 'q.containsKey("old")', 'q.containsKey("item")']:
        yield props, 'putAll('+props+')', merged+'return '+expr+' ? 1 : 0;'
    compare = base+'var q = new MapProperties(); p.put("a", "value"); q.put("a", "value"); '
    for change in ['', 'q.put("a", null); ', 'q.put("b", "value"); ', 'p.clear(); q.clear(); ']:
        yield props, 'equals(java.lang.Object)', compare+change+'return p.equals(q) ? 1 : 0;'
    yield props, 'equals(java.lang.Object)', base+'return p.equals(null) ? 1 : 0;'
    for setup in ['', 'p.put("key", "value"); ', 'p.put("key", null); ', 'p.put("é", "abc"); p.put("other", "data"); ']:
        yield props, 'hashCode()', base+setup+'return p.hashCode();'
    for setup in ['', 'p.put("a", "value"); ', 'p.put("é", null); ']:
        yield props, 'toString()', base+setup+'return p.toString();'
    item = 'var a = new MapObject(); '
    yield obj, '<init>()', item+'return a.getOpacity();'
    yield obj, 'getName()', item+'return "".equals(a.getName()) ? 1 : 0;'
    yield obj, 'setName(java.lang.String)', item+'a.setName("layer"); return "layer".equals(a.getName()) ? 1 : 0;'
    yield obj, 'getOpacity()', item+'a.setOpacity(-1.75f); return a.getOpacity();'
    yield obj, 'setOpacity(float)', item+'a.setOpacity(1.23456789f); return a.getOpacity();'
    yield obj, 'isVisible()', item+'return a.isVisible() ? 1 : 0;'
    yield obj, 'setVisible(boolean)', item+'a.setVisible(false); return a.isVisible() ? 1 : 0;'
    yield obj, 'getColor()', item+'var c = a.getColor(); if (c == null) return -1; return c.a;'
    yield obj, 'getColor()', item+'var b = new MapObject(); return a.getColor() == b.getColor() ? 1 : 0;'
    yield obj, 'setColor(com.badlogic.gdx.graphics.Color)', item+'var b = new MapObject(); b.setColor(a.getColor()); return b.getColor() == a.getColor() ? 1 : 0;'
    yield obj, 'setColor(com.badlogic.gdx.graphics.Color)', item+'a.setColor(null); return a.getColor() == null ? 1 : 0;'
    for owner, create in [(obj,'new MapObject()'), (layer,'new MapLayer()'), (tile,'new StaticTiledMapTile(new TextureRegion())')]:
        setup = f'var a = {create}; var b = {create}; '
        yield owner, 'getProperties()', setup+'a.getProperties().put("id", a); return a.getProperties().get("id") == a ? 1 : 0;'
        yield owner, 'getProperties()', setup+'a.getProperties().put("id", a); return b.getProperties().containsKey("id") ? 1 : 0;'
        if owner != obj:
            yield owner, 'getObjects()', setup+'a.getObjects().add(new MapObject()); return a.getObjects().getCount() * 10 + b.getObjects().getCount();'
    original = 'var a = new StaticTiledMapTile(new TextureRegion()); '
    copied = 'var b = new StaticTiledMapTile(a); '
    ctor = '<init>('+tile+')'
    yield tile, ctor, original+copied+'return a.getObjects() == b.getObjects() ? 1 : 0;'
    yield tile, ctor, original+'a.getObjects(); '+copied+'return a.getObjects() == b.getObjects() ? 1 : 0;'
    yield tile, ctor, original+'a.getObjects().add(new MapObject()); '+copied+'a.getObjects().add(new MapObject()); return b.getObjects().getCount();'
    yield tile, ctor, original+'var item = new MapObject(); a.getProperties().put("id", item); '+copied+'a.getProperties().clear(); return b.getProperties().get("id") == item ? 1 : 0;'
    for collection, element in [(objects,obj), (layers,layer)]:
        start = 'var list = new '+collection.rsplit('.',1)[1]+'(); '
        new = 'new '+element.rsplit('.',1)[1]+'()'
        pair = start+f'var a = {new}; var b = {new}; a.setName("key"); b.setName("key"); list.add(a); list.add(b); '
        yield collection, '<init>()', start+'return list.getCount();'
        yield collection, 'getCount()', pair+'return list.getCount();'
        if collection == layers:
            yield collection, 'size()', pair+'list.add(a); return list.size();'
        yield collection, 'add('+element+')', pair+'list.add(a); return list.get(2) == a ? 1 : 0;'
        yield collection, 'get(int)', pair+'return list.get(1) == b ? 1 : 0;'
        for bad in [-1,2]:
            yield collection, 'get(int)', pair+f'try {{ list.get({bad}); return -1; }} catch (Exception e) {{ return list.getCount(); }}'
        yield collection, 'get(java.lang.String)', pair+'return list.get("key") == a ? 1 : 0;'
        yield collection, 'get(java.lang.String)', pair+'a.setName(null); return list.get("key") == b ? 1 : 0;'
        yield collection, 'get(java.lang.String)', pair+'return list.get("absent") == null ? 1 : 0;'
        yield collection, 'getIndex(java.lang.String)', pair+'a.setName("other"); return list.getIndex("key");'
        yield collection, 'getIndex(java.lang.String)', pair+'return list.getIndex("absent");'
        yield collection, 'getIndex('+element+')', pair+'return list.getIndex(b);'
        yield collection, 'getIndex('+element+')', pair+'return list.getIndex('+new+');'
        yield collection, 'remove(int)', pair+'list.remove(0); return list.get(0) == b ? list.getCount() : -1;'
        yield collection, 'remove('+element+')', pair+'list.remove(b); return list.get(0) == a ? list.getCount() : -1;'
        yield collection, 'remove('+element+')', pair+'list.remove('+new+'); return list.getCount();'
        yield collection, 'iterator()', pair+'var it = list.iterator(); return it.next() == a && it.next() == b && !it.hasNext() ? 1 : 0;'
        yield collection, 'iterator()', pair+'var it = list.iterator(); it.next(); it.remove(); return list.get(0) == b ? list.getCount() : -1;'
    parent = 'var g = new MapGroupLayer(); var a = new MapLayer(); g.getLayers().add(a); '
    yield group, '<init>()', 'return new MapGroupLayer().getLayers().getCount();'
    yield group, 'getLayers()', parent+'return g.getLayers().get(0) == a ? 1 : 0;'
    yield group, 'getLayers()', parent+'return a.getParent() == null ? 1 : 0;'
    tree = parent+'var top = new MapLayer(); g.setParent(top); a.setParent(g); a.setOffsetX(5); a.getRenderOffsetX(); top.setOffsetX(12); '
    yield group, 'invalidateRenderOffset()', tree+'g.invalidateRenderOffset(); return a.getRenderOffsetX();'
    yield group, 'invalidateRenderOffset()', tree+'g.setOffsetX(2); return a.getRenderOffsetX();'
    yield group, 'getLayers()', tree+'var other = new MapLayer(); other.setParent(g); g.getLayers().add(other); other.getRenderOffsetX(); return a.getRenderOffsetX();'


def object_cases():
    for shape, owner in zip(OBJECT_SHAPES[:4], OBJECT_CLASSES[:4]):
        name = shape+'MapObject'
        fields = ['x','y'] + (['radius'] if shape=='Circle' else [] if shape=='Point' else ['width','height'])
        values = ['-2.25f','5.75f','8.5f','-11.25f'][:len(fields)]
        signature = '<init>('+','.join('float' for _ in fields)+')'
        getter = 'get'+shape+'()'
        default = 'var a = new '+name+'(); '
        custom = 'var a = new '+name+'('+','.join(values)+'); '
        for field in fields:
            yield owner, '<init>()', default+f'return a.{getter}.{field};'
            yield owner, signature, custom+f'return a.{getter}.{field};'
            yield owner, getter, custom+f'var v = a.{getter}; v.{field} = -9; return a.{getter}.{field};'
        yield owner, getter, default+f'return a.{getter} == new {name}().{getter} ? 1 : 0;'
    for shape, owner in zip(OBJECT_SHAPES[4:6], OBJECT_CLASSES[4:6]):
        name = shape+'MapObject'
        getter = 'get'+shape+'()'
        param = '(com.badlogic.gdx.math.'+shape+')'
        vertices = 'new float[]{0,0,3,0,3,4}'
        base = f'var vertices = {vertices}; var a = new {name}(vertices); '
        path = base+f'var path = a.{getter}; if (path == null) return -1; '
        yield owner, '<init>()', f'try {{ new {name}(); return -1; }} catch (Exception e) {{ return 1; }}'
        yield owner, '<init>(float[])', path+'vertices[2] = 12; return path.getVertices()[2];'
        yield owner, '<init>(float[])', f'try {{ new {name}(new float[]{{0,1}}); return -1; }} catch (Exception e) {{ return 1; }}'
        yield owner, '<init>'+param, path+f'var b = new {name}(path); return b.{getter} == path ? 1 : 0;'
        yield owner, getter, path+('return path.area();' if shape=='Polygon' else 'return path.getLength();')
        yield owner, 'set'+shape+param, path+f'var b = new {name}({vertices}); b.set{shape}(path); return b.{getter} == path ? 1 : 0;'
        yield owner, 'set'+shape+param, base+f'a.set{shape}(null); return a.{getter} == null ? 1 : 0;'
    text, texture = OBJECT_CLASSES[-2:]
    label = 'var a = new TextMapObject(); '
    bounds = 'var a = new TextMapObject(-3,5,8,11,"North"); '
    ctor = '<init>(float,float,float,float,java.lang.String)'
    yield text, ctor, bounds+'return "North".equals(a.getText()) ? 1 : 0;'
    for prop in ['X','Y','Width','Height']:
        yield text, '<init>()', label+'return a.get'+prop+'();'
        yield text, ctor, bounds+'return a.get'+prop+'();'
        yield text, 'get'+prop+'()', bounds+'a.getRectangle().'+prop.lower()+' = 17; return a.get'+prop+'();'
    yield text, 'getRectangle()', bounds+'return a.getRectangle() == a.getRectangle() ? 1 : 0;'
    for prop, value in [('Text','Árbol 🌱'),('FontFamily','Sans Bold'),('HorizontalAlign','right'),('VerticalAlign','bottom')]:
        yield text, 'get'+prop+'()', label+'return a.get'+prop+'();'
        for arg in ['"'+value+'"', 'null']:
            yield text, 'set'+prop+'(java.lang.String)', label+f'a.set{prop}({arg}); return a.get{prop}();'
    for prop in ['Bold','Italic','Underline','Strikeout','Kerning','Wrap']:
        yield text, 'is'+prop+'()', label+f'return a.is{prop}() ? 1 : 0;'
        for value in ['true','false']:
            yield text, 'set'+prop+'(boolean)', label+f'a.set{prop}({value}); return a.is{prop}() ? 1 : 0;'
    yield text, 'getPixelSize()', label+'return a.getPixelSize();'
    yield text, 'setPixelSize(int)', label+'a.setPixelSize(-7); return a.getPixelSize();'
    image = 'var a = new TextureMapObject(); '
    region = 'var r = new TextureRegion(); var a = new TextureMapObject(r); '
    yield texture, '<init>()', image+'return a.getTextureRegion() == null ? 1 : 0;'
    yield texture, '<init>('+MAP_CLASSES[2]+')', region+'return a.getTextureRegion() == r ? 1 : 0;'
    yield texture, 'getTextureRegion()', region+'return a.getTextureRegion() == r ? 1 : 0;'
    yield texture, 'setTextureRegion('+MAP_CLASSES[2]+')', region+'a.setTextureRegion(null); return a.getTextureRegion() == null ? 1 : 0;'
    yield texture, 'setTextureRegion('+MAP_CLASSES[2]+')', image+'var r = new TextureRegion(); a.setTextureRegion(r); return a.getTextureRegion() == r ? 1 : 0;'
    for owner, start, fields in [(text,label,['Rotation']), (texture,image,['X','Y','OriginX','OriginY','ScaleX','ScaleY','Rotation'])]:
        for prop in fields:
            yield owner, 'get'+prop+'()', start+f'return a.get{prop}();'
            for value in ['-4.125f', '123.456789f']:
                yield owner, 'set'+prop+'(float)', start+f'a.set{prop}({value}); return a.get{prop}();'


def tileset_cases():
    single, many = TILE_SETS
    base = 'var a = new TiledMapTileSet(); '
    yield single, '<init>()', base+'return a.size();'
    yield single, 'getName()', base+'return a.getName() == null ? 1 : 0;'
    yield single, 'setName(java.lang.String)', base+'a.setName("layer"); return "layer".equals(a.getName()) ? 1 : 0;'
    yield single, 'getProperties()', base+'a.getProperties().put("set", a); return a.getProperties().get("set") == a ? 1 : 0;'
    tiles = base+'var x = new StaticTiledMapTile(new TextureRegion()); var y = new StaticTiledMapTile(x); '
    put = 'putTile(int,com.badlogic.gdx.maps.tiled.TiledMapTile)'
    for key in [0,1,-37,2147483647,-2147483648]:
        stored = tiles+f'a.putTile({key}, x); '
        yield single, put, stored+f'x.setId(55); return a.getTile({key}) == x ? 1 : 0;'
        yield single, put, stored+f'a.putTile({key}, y); return a.getTile({key}) == y ? a.size() : -1;'
        yield single, 'getTile(int)', stored+f'return a.getTile({key}) == x ? 1 : 0;'
        yield single, 'removeTile(int)', stored+f'a.removeTile({key}); return a.getTile({key}) == null ? a.size() : -1;'
    yield single, 'size()', tiles+'a.putTile(0,x); a.putTile(1,x); a.putTile(-1,null); return a.size();'
    yield single, 'iterator()', tiles+'a.putTile(1,x); var it = a.iterator(); return it.next() == x && !it.hasNext() ? 1 : 0;'
    yield single, 'iterator()', tiles+'a.putTile(0,x); a.putTile(5,y); var it = a.iterator(); var first = it.next(); var second = it.next(); return (first == x && second == y) || (first == y && second == x) ? 1 : 0;'
    group = 'var sets = new TiledMapTileSets(); '
    yield many, '<init>()', group+'return sets.getTile(0) == null ? 1 : 0;'
    pair = group+tiles+'var b = new TiledMapTileSet(); a.setName("road"); b.setName("road"); sets.addTileSet(a); sets.addTileSet(b); '
    yield many, 'addTileSet('+single+')', pair+'return sets.getTileSet(1) == b ? 1 : 0;'
    yield many, 'getTileSet(int)', pair+'return sets.getTileSet(0) == a ? 1 : 0;'
    for bad in [-1,2]:
        yield many, 'getTileSet(int)', pair+f'try {{ sets.getTileSet({bad}); return -1; }} catch (Exception e) {{ return 1; }}'
    yield many, 'getTileSet(java.lang.String)', pair+'return sets.getTileSet("road") == a ? 1 : 0;'
    yield many, 'getTileSet(java.lang.String)', pair+'a.setName(null); return sets.getTileSet("road") == b ? 1 : 0;'
    yield many, 'getTileSet(java.lang.String)', pair+'return sets.getTileSet("unknown") == null ? 1 : 0;'
    yield many, 'iterator()', pair+'var it = sets.iterator(); return it.next() == a && it.next() == b && !it.hasNext() ? 1 : 0;'
    yield many, 'iterator()', pair+'var it = sets.iterator(); sets.getTileSet("road"); try { it.next(); return -1; } catch (Exception e) { return 1; }'
    layered = pair+'a.putTile(7,x); b.putTile(7,y); '
    yield many, 'getTile(int)', layered+'return sets.getTile(7) == y ? 1 : 0;'
    yield many, 'getTile(int)', layered+'b.removeTile(7); return sets.getTile(7) == x ? 1 : 0;'
    yield many, 'getTile(int)', layered+'b.putTile(7,null); return sets.getTile(7) == x ? 1 : 0;'
    yield many, 'getTile(int)', layered+'return sets.getTile(8) == null ? 1 : 0;'
    yield many, 'removeTileSet(int)', layered+'sets.removeTileSet(1); return sets.getTile(7) == x ? 1 : 0;'
    yield many, 'removeTileSet('+single+')', layered+'sets.removeTileSet(a); return sets.getTileSet(0) == b ? 1 : 0;'
    yield many, 'removeTileSet('+single+')', layered+'sets.removeTileSet(new TiledMapTileSet()); return sets.getTileSet(0) == a ? 1 : 0;'


def map_filter_cases():
    select = 'getByType(java.lang.Class)'
    reuse = 'getByType(java.lang.Class,com.badlogic.gdx.utils.Array)'
    for owner, base, subclasses in [
        (MAP_CLASSES[6], 'MapObject', [name+'MapObject' for name in OBJECT_SHAPES]),
        (MAP_CLASSES[7], 'MapLayer', ['MapGroupLayer', 'TiledMapTileLayer']),
    ]:
        start = f'var list = new {base}s(); '
        yield owner, select, start+f'return list.getByType({base}.class).size;'
        yield owner, select, start+'return list.getByType(null).size;'
        yield owner, select, start+f'list.add(new {base}()); try {{ list.getByType(null); return -1; }} catch (Exception e) {{ return 1; }}'
        yield owner, reuse, start+f'try {{ list.getByType({base}.class, null); return -1; }} catch (Exception e) {{ return 1; }}'
        for i, name in enumerate(subclasses):
            params = {'TiledMapTileLayer':'1,1,16,16', 'PolygonMapObject':'new float[]{0,0,3,0,3,4}',
                      'PolylineMapObject':'new float[]{0,0,3,4}'}.get(name, '')
            create = f'new {name}({params})'
            setup = start+f'var a = {create}; var b = {create}; list.add(a); list.add(new {base}()); list.add(null); list.add(b); list.add(a); '
            yield owner, select, setup+f'return list.getByType({base}.class).size;'
            yield owner, select, setup+f'var selected = list.getByType({name}.class); return selected.get(0) == a && selected.get(1) == b && selected.get(2) == a ? selected.size : -1;'
            other = subclasses[(i+1) % len(subclasses)]
            yield owner, select, setup+f'return list.getByType({other}.class).size;'
            fill = setup+f'var out = new Array<{name}>(); out.add(b); var result = list.getByType({name}.class, out); '
            yield owner, reuse, fill+'return result == out && out.get(0) == a ? out.size : -1;'
            yield owner, reuse, fill+f'out.clear(); return list.getByType({name}.class).size;'
            yield owner, reuse, fill+f'list.remove(b); list.getByType({name}.class, out); return out.size;'


def map_resource_cases():
    owner, tiled = MAP_TYPES
    base = 'var a = new Map(); '
    yield owner, '<init>()', base+'return a.getLayers().getCount();'
    yield owner, 'dispose()', base+'a.getLayers().add(new MapLayer()); a.dispose(); a.dispose(); return a.getLayers().getCount();'
    yield owner, 'getLayers()', base+'var layer = new MapLayer(); a.getLayers().add(layer); return a.getLayers().get(0) == layer ? 1 : 0;'
    yield owner, 'getProperties()', base+'a.getProperties().put("owner", a); return a.getProperties().get("owner") == a ? 1 : 0;'
    yield owner, 'getProperties()', base+'return new Map().getProperties() != a.getProperties() ? 1 : 0;'
    start = 'var map = new TiledMap(); '
    yield tiled, '<init>()', start+'return map.getLayers().size();'
    yield tiled, 'getTileSets()', start+'var set = new TiledMapTileSet(); map.getTileSets().addTileSet(set); return map.getTileSets().getTileSet(0) == set ? 1 : 0;'
    yield tiled, 'getTileSets()', start+'return map.getTileSets() != new TiledMap().getTileSets() ? 1 : 0;'
    yield tiled, 'dispose()', start+'map.dispose(); return map.getLayers().getCount();'
    own = 'setOwnedResources(com.badlogic.gdx.utils.Array)'
    assigned = start+'var resources = new Array<TiledMap>(); map.setOwnedResources(resources); '
    invalid = 'try { map.dispose(); return -1; } catch (Exception e) { return resources.size; }'
    yield tiled, own, assigned+'resources.add(null); '+invalid
    yield tiled, own, assigned+'resources.add(null); map.setOwnedResources(null); map.dispose(); return resources.size;'
    yield tiled, own, assigned+'resources.add(null); map.setOwnedResources(new Array<TiledMap>()); map.dispose(); return resources.size;'
    yield tiled, 'dispose()', assigned+'resources.add(new TiledMap()); map.dispose(); resources.add(null); '+invalid
    nested = assigned+'var child = new TiledMap(); var inner = new Array<TiledMap>(); inner.add(new TiledMap()); child.setOwnedResources(inner); '
    # Obtaining a second pooled iterator invalidates the first. This observes
    # traversal of the child's resources without a mock Disposable.
    check = 'try { it.next(); return 0; } catch (Exception e) { return 1; }'
    yield tiled, 'dispose()', nested+'resources.add(child); var it = inner.iterator(); map.dispose(); '+check
    yield tiled, 'dispose()', nested+'resources.add(child); map.dispose(); var it = inner.iterator(); map.dispose(); '+check
    for sequence in ('resources.add(null); resources.add(child); ', 'resources.add(child); resources.add(null); '):
        yield tiled, 'dispose()', nested+sequence+'var it = inner.iterator(); try { map.dispose(); return -1; } catch (Exception e) {} '+check
    yield tiled, 'dispose()', nested+'resources.add(child); inner.add(null); '+invalid


def particle_channel_cases():
    owner = 'com.badlogic.gdx.graphics.g3d.particles.ParticleChannels'
    descriptor = 'com.badlogic.gdx.graphics.g3d.particles.ParallelArray$ChannelDescriptor'
    fields = ('Life', 'Position', 'PreviousPosition', 'Color', 'TextureRegion', 'Rotation2D',
              'Rotation3D', 'Scale', 'ModelInstance', 'ParticleController', 'Acceleration',
              'AngularVelocity2D', 'AngularVelocity3D', 'Interpolation', 'Interpolation4', 'Interpolation6')
    for index, field in enumerate(fields):
        source = 'ParticleChannels.' + field
        other = 'ParticleChannels.' + fields[index - 1]
        yield owner, field, f'return {source}.id;'
        yield owner, field, f'return {source}.count;'
        yield owner, field, f'var a = {source}; return a == {source} && a != {other} ? 1 : 0;'
    for field in ('id', 'count'):
        for channel in ('Interpolation', 'Position'):
            source = 'ParticleChannels.' + channel
            yield descriptor, field, (f'var a = {source}; var saved = a.{field}; a.{field} = 81; '
                                      f'var observed = {source}.{field}; a.{field} = saved; return observed;')
    yield owner, '<init>()', 'var a = new ParticleChannels(); return a.newId();'
    yield owner, 'newId()', ('var a = new ParticleChannels(); var b = new ParticleChannels(); '
                             'a.newId(); a.newId(); return a.newId() - b.newId();')
    yield owner, 'newGlobalId()', 'return ParticleChannels.newGlobalId();'
    yield owner, 'newGlobalId()', ('var a = new ParticleChannels(); var first = ParticleChannels.newGlobalId(); '
                                   'var second = ParticleChannels.newGlobalId(); return second - first + a.newId() - first;')
    yield owner, '<init>()', ('var old = new ParticleChannels(); ParticleChannels.newGlobalId(); '
                              'var current = new ParticleChannels(); return current.newId() - old.newId();')
    yield owner, 'newId()', ('var a = new ParticleChannels(); a.newId(); '
                             'var b = new ParticleChannels(); return b.newId();')


def fixtures():
    yield from map_resource_cases()
    yield from map_filter_cases()
    yield from tileset_cases()
    yield from object_cases()
    yield from metadata_cases()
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

    yield from particle_channel_cases()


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

    base = 'com.badlogic.gdx.utils.compression.lzma.Base'
    yield base, 'StateInit()', 'Base.StateInit()'
    for state in (*range(12), -1, 12, -2147483648, 2147483647):
        for method in ('StateUpdateChar', 'StateUpdateMatch', 'StateUpdateRep', 'StateUpdateShortRep', 'StateIsCharState'):
            yield base, method+'(int)', f'Base.{method}({state})'
    for length in (-2147483648, -2147483647, -1, 0, 1, 2, 3, 4, 5, 6, 273, 2147483647):
        yield base, 'GetLenToPosState(int)', f'Base.GetLenToPosState({length})'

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
    for index, (owner, sig, body) in enumerate(fixtures()):
        string_result = sig == 'toString()' or (owner.endswith('.TextMapObject') and sig.split('(')[0][3:] in ('Text', 'FontFamily', 'HorizontalAlign', 'VerticalAlign'))
        if language == 'java':
            result = 'Object' if string_result else 'double'
            output.append(f'static {result} contractCase{index}() {{ {body} }}')
        else:
            body = re.sub(r'(?<=\d)f\b', '', body)
            body = re.sub(r'("[^"]*")\.equals\(a.getName\(\)\)', r'\1 === a.getName()', body)
            body = re.sub(r'new float\[\]\{([^}]*)\}', r'[\1]', body)
            body = body.replace('"North".equals(a.getText())', '"North" === a.getText()')
            body = re.sub(r'\b(\w+)\.class\b', r'\1', body)
            body = body.replace('new Array<', 'new GdxArray<')
            body = body.replace('Vector3[] empty = new Vector3[1]', 'const empty: any = [null]')
            body = re.sub(r'\b[A-Z]\w*\[\] (\w+) =', r'const \1 =', body)
            body = body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)').replace('(null)', '(null as any)')
            result = 'string | null' if string_result else 'number'
            output.append(f'function contractCase{index}(): {result} {{ {body} }}')
    return '\n'.join(output) + '\n'


def java_imports():
    data = inventory()
    return ''.join('import ' + owner.replace('$', '.') + '; ' for owner in list(data['constants']) + list(data['enums']) + list(MAP_CLASSES + OBJECT_CLASSES + TILE_SETS + MAP_TYPES) if not owner.endswith(('.ModelTexture', '.RepeatAction', '.Gdx2DPixmap')))


def exports():
    data = inventory()
    return ', '.join(owner.rsplit('.', 1)[1].rsplit('$', 1)[-1] for owner in list(data['constants']) + list(data['enums']) + list(MAP_CLASSES + OBJECT_CLASSES + TILE_SETS + MAP_TYPES) if not owner.endswith(('.ModelTexture', '.RepeatAction', '.Gdx2DPixmap')))
