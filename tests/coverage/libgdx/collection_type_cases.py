"""Runtime class identity and aliasing for maps, sets, arrays and queues."""
import re

from collections_cases import MAPS, PACKAGE
from contracts_cases import MAP_CLASSES, MAP_TYPES, TILE_SETS

REFLECT = PACKAGE + 'reflect.ClassReflection'
PARENTS = {'SnapshotArray': 'Array', 'DelayedRemovalArray': 'Array',
           'OrderedSet': 'ObjectSet', 'OrderedMap': 'ObjectMap', 'TiledMap': 'Map'}


def operations():
    for name, params, key_type, value_type in MAPS:
        key = '"k"' if key_type == 'java.lang.Object' else '-7'
        value = '"item"' if value_type == 'java.lang.Object' else '17'
        default = '' if value_type == 'java.lang.Object' else ',-1'
        yield name, params, f'alias.put({key},{value}); return source.get({key}{default});'
    for name in ('ArrayMap', 'OrderedMap'):
        yield name, 'String,String', 'alias.put("key","from alias"); return source.get("key");'
    for name in ('IntSet', 'LongSet'):
        yield name, '', 'alias.add(-23); return source.contains(-23);'
    for name in ('ObjectSet', 'OrderedSet'):
        yield name, 'String', 'alias.add("item"); return source.contains("item");'
    for name in ('Array', 'SnapshotArray', 'DelayedRemovalArray'):
        yield name, 'String', 'alias.add("item"); return source.get(0);'
    yield 'Queue', 'String', 'alias.addFirst("item"); return source.last();'
    yield 'LongQueue', '', 'alias.addFirst(27); return source.last();'
    yield 'Bits', '', 'alias.set(71); return source.get(71);'
    yield 'PooledLinkedList', 'String', 'alias.addFirst("item"); source.iter(); return source.next();'
    yield 'SortedIntList', 'String', 'alias.insert(-7,"item"); return source.get(-7);'


def map_operations():
    yield MAP_TYPES[0], 'alias.getLayers().add(new MapLayer()); return source.getLayers().getCount();'
    yield MAP_TYPES[1], ('alias.getTileSets().addTileSet(new TiledMapTileSet()); '
                         'return source.getTileSets().getTileSet(0)!=null;')
    yield MAP_CLASSES[4], 'alias.put("key",17); return source.containsKey("key");'
    yield MAP_CLASSES[6], 'alias.add(new MapObject()); return source.getCount();'
    yield MAP_CLASSES[7], 'alias.add(new MapLayer()); return source.getCount();'
    yield TILE_SETS[0], 'alias.setName("terrain"); return source.getName();'
    yield TILE_SETS[1], 'alias.addTileSet(new TiledMapTileSet()); return source.getTileSet(0)!=null;'
    yield MAP_CLASSES[1] + '$Cell', 'alias.setRotation(Cell.ROTATE_270); return source.getRotation();'


TYPES = {name: (PACKAGE + name, params, action) for name, params, action in operations()}
for owner, action in map_operations():
    TYPES[owner.replace('$', '.').split('.')[-1]] = (owner, '', action)
IMPORTS = [(owner.replace('$', '.'), 'collections.c' if owner.startswith(PACKAGE) else 'contracts.c')
           for owner, _, _ in TYPES.values()]
IMPORTS += [(owner, 'contracts.c') for owner in (REFLECT, MAP_CLASSES[0], MAP_CLASSES[5])]


def type_checks():
    for name, (owner, _, _) in TYPES.items():
        yield owner, '@type', f'collectionAlias{name}()'


def reflection():
    for name in TYPES:
        token = name + '.class'
        yield 'getSimpleName(java.lang.Class)', f'return ClassReflection.getSimpleName({token});'
        yield 'newInstance(java.lang.Class)', (
            f'try {{ var a=ClassReflection.newInstance({token}); var b=ClassReflection.newInstance({token}); '
            f'return a!=b && ClassReflection.isInstance({token},a); }} catch(Exception e) {{ return false; }}')
        other = 'IntSet' if name == 'Bits' else 'Bits'
        for candidate in (name, other):
            args = '3' if candidate == 'PooledLinkedList' else ''
            yield 'isInstance(java.lang.Class,java.lang.Object)', (
                f'return ClassReflection.isInstance({token},new {candidate}({args}));')
    for method in ('isMemberClass', 'isStaticClass'):
        yield f'{method}(java.lang.Class)', f'return ClassReflection.{method}(Cell.class);'
    for child, base in PARENTS.items():
        for left, right in ((base, child), (child, base)):
            yield 'isAssignableFrom(java.lang.Class,java.lang.Class)', (
                f'return ClassReflection.isAssignableFrom({left}.class,{right}.class);')
            yield 'isInstance(java.lang.Class,java.lang.Object)', (
                f'return ClassReflection.isInstance({left}.class,new {right}());')


def cases():
    yield from type_checks()
    for index, (signature, _) in enumerate(reflection()):
        yield REFLECT, signature, f'collectionReflect{index}()'


def helpers(language):
    java = language == 'java'
    for name, (_, params, action) in TYPES.items():
        typ = name + (f'<{params}>' if params else '')
        args = '3' if name == 'PooledLinkedList' else ''
        other = 'IntSet' if name == 'Bits' else 'Bits'
        if java:
            yield (f'static Object collectionAlias{name}() {{ var source=new {typ}({args}); '
                   f'Object a=source; Object b=new {other}(); if(!(a instanceof {name}) || '
                   f'b instanceof {name}) return "wrong type"; {typ} alias=({typ})a; {action} }}\n')
        else:
            token = 'GdxArray' if name == 'Array' else name
            typ = typ.replace('String', 'string').replace(name, token)
            alias = 'typeof source' if name == 'Map' else typ
            yield (f'function collectionAlias{name}() {{ const source=new {typ}({args}); '
                   f'const a:unknown=source; if(!ClassReflection.isInstance({token},a) || '
                   f'ClassReflection.isInstance({token},new {other}())) return "wrong type"; '
                   f'const alias=a as {alias}; {action} }}\n')
    for index, (_, body) in enumerate(reflection()):
        if java:
            yield f'static Object collectionReflect{index}() {{ {body} }}\n'
        else:
            body = re.sub(r'\bArray\b', 'GdxArray', body).replace('.class', '')
            body = body.replace('catch(Exception e)', 'catch(e)').replace('var ', 'const ')
            yield f'function collectionReflect{index}() {{ {body} }}\n'
