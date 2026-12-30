"""Capacities, typed backing arrays, identity keys, predicates and shared pools."""
import re
from pathlib import Path

from collections_cases import MAPS, PACKAGE as U

ROOT = Path(__file__).resolve().parents[3]

OBJ = 'java.lang.Object'
CLS = 'java.lang.Class'
SUP = U + 'ArraySupplier'
PRED = U + 'Predicate'
PIT = PRED + '$PredicateIterator'
PAB = PRED + '$PredicateIterable'
FLUSH = U + 'FlushablePool'
POOLS = U + 'Pools'
NEW = [SUP, U+'AtomicQueue', FLUSH, U+'IdentityMap', U+'IdentitySet', POOLS, PRED, PIT, PAB]
S = 'var s=new Supply(); '
G = 'var g=new GridPoint2(1,2); var h=new GridPoint2(1,2); '


def attempt(body, after=''):
    """Report the exception by its class, then what is left afterwards."""
    return f'try {{ {body} }} catch(Exception e) {{ return Supply.kind(e){after}; }}'


def pair(key, value):
    """Two distinct keys and values of the given Java types."""
    keys = ('"one"', '"two"') if key == OBJ else ('0', '-7')
    values = {'int': ('3', '-5'), 'float': ('1.25f', '-0.5f'), 'long': ('30L', '-50L'), OBJ: ('"red"', '"blue"')}[value]
    return tuple(zip(keys, values))


def containers():
    """Every hashed container with its constructor, two insertions and a content summary."""
    for name, generic, key, value in MAPS:
        typ = name + (f'<{generic}>' if generic else '')
        (a, x), (b, y) = pair(key, value)
        default = {OBJ: '', 'float': ',-1.5f'}.get(value, ',-1')
        yield name, typ, f'm.put({a},{x}); m.put({b},{y}); ', f'm.size+"/"+m.get({a}{default})+"/"+m.get({b}{default})', value
    yield 'IdentityMap', 'IdentityMap<String,String>', 'm.put("one","red"); m.put("two","blue"); ', 'm.size+"/"+m.get("one")+"/"+m.get("two")', OBJ
    yield 'OrderedMap', 'OrderedMap<String,String>', 'm.put("one","red"); m.put("two","blue"); ', 'm.size+"/"+m.get("one")+"/"+m.get("two")+m.orderedKeys()', OBJ
    for name, typ, one, two, extra in (('ObjectSet', 'ObjectSet<String>', '"one"', '"two"', ''), ('IntSet', 'IntSet', '0', '-7', ''),
                                       ('LongSet', 'LongSet', '0', '-7', ''), ('IdentitySet', 'IdentitySet<String>', '"one"', '"two"', ''),
                                       ('OrderedSet', 'OrderedSet<String>', '"one"', '"two"', '+m.orderedItems()')):
        yield name, typ, f'm.add({one}); m.add({two}); ', f'm.size+"/"+m.contains({one})+"/"+m.contains({two}){extra}', None


CAPACITY = {'IdentityMap': (), 'IdentitySet': (), 'OrderedMap': ('clear',), 'OrderedSet': ('clear', 'ensureCapacity')}


def capacities():
    for name, typ, fill, show, _ in containers():
        fields = {'int': 'int', 'int,float': 'int,float'}
        if name not in ('ObjectSet', 'IntSet', 'LongSet', 'OrderedMap', 'OrderedSet'):
            for args in ('0', '1', '100', '-1', '1500000000'):
                yield U+name, f'<init>({fields["int"]})', attempt(f'var m=new {typ}({args}); {fill} return {show};')
            for args in ('0,0.5f', '64,0.99f', '3,0', '3,1', '3,-0.5f', '-1,0.5f', '700000000,0.25f'):
                yield U+name, f'<init>({fields["int,float"]})', attempt(f'var m=new {typ}({args}); {fill} return {show};')
        else:
            owner = U+name
            yield owner, '<init>(int,float)', attempt(f'var m=new {typ}(1500000000); return {show};')
        make = f'var m=new {typ}(); {fill}'
        for method in CAPACITY.get(name, ('clear', 'ensureCapacity', 'shrink')):
            # shrink() below the contents never returns in libGDX.
            for n in {'clear': ('0', '3', '51', '1000', '-1', '1500000000'), 'ensureCapacity': ('0', '200', '-1', '-2', '-3', '2147483647'),
                      'shrink': ('2', '10', '51', '500', '-1')}[method]:
                yield U+name, method+'(int)', make + attempt(f'm.{method}({n}); var left={show}; {fill} return left+"|"+{show};', f'+m.size')
        if name.startswith('Object') or name in ('IntMap', 'IntIntMap', 'IntFloatMap', 'LongMap'):
            if name in ('ObjectMap', 'ObjectSet'):
                continue
            separators = ('', '" + "', '""') if name.startswith('Object') else ('',)
            for arg in separators:
                signature = 'toString(java.lang.String)' if arg else 'toString()'
                yield U+name, signature, f'var m=new {typ}(); return m.toString({arg});'
                yield U+name, signature, make + f'return Supply.sorted(m.toString({arg}));'
                one, _ = fill.split('; ', 1)
                yield U+name, signature, f'var m=new {typ}(); {one}; return m.toString({arg});'
            if not name.startswith('Object'):
                yield U+name, 'toString()', make + 'return m.toString();'


def identities():
    owner = U+'IdentityMap'
    start = G + 'var m=new IdentityMap<GridPoint2,String>(); m.put(g,"g"); m.put(h,"h"); '
    show = 'm.size+"/"+m.get(g)+"/"+m.get(h)+"/"+m.get(new GridPoint2(1,2))'
    yield owner, '<init>()', start + f'return {show};'
    yield owner, '<init>()', start + f'm.put(g,"again"); m.remove(h); return {show};'
    yield owner, '<init>()', start + 'g.x=9; return m.containsKey(g)+"/"+m.containsKey(h);'
    yield owner, f'<init>({owner})', start + f'var copy=new IdentityMap<GridPoint2,String>(m); m.clear(); m=copy; return {show};'
    for args in ('(4)', '(4,0.5f)'):
        yield owner, '<init>(int)' if ',' not in args else '<init>(int,float)', G + f'var m=new IdentityMap<GridPoint2,String>{args}; m.put(g,"g"); m.put(h,"h"); return {show};'
    yield owner, 'hashCode()', 'return new IdentityMap<String,String>().hashCode();'
    yield owner, 'hashCode()', start + 'var a=m.hashCode(); var b=new IdentityMap<GridPoint2,String>(m).hashCode(); g.x=5; return (a==b)+"/"+(a==m.hashCode());'
    yield owner, 'hashCode()', start + 'var a=m.hashCode(); m.put(g,"G"); return m.hashCode()-a;'
    yield owner, 'hashCode()', G + 'var m=new IdentityMap<GridPoint2,String>(); m.put(g,null); var a=m.hashCode(); m.put(g,"a"); return m.hashCode()-a;'
    owner = U+'IdentitySet'
    show = 'm.size+"/"+m.contains(g)+"/"+m.contains(h)+"/"+m.contains(new GridPoint2(1,2))'
    start = G + 'var m=new IdentitySet<GridPoint2>(); '
    yield owner, '<init>()', start + f'return m.add(g)+"/"+m.add(h)+"/"+m.add(g)+"/"+{show};'
    yield owner, '<init>()', start + f'm.add(g); m.remove(new GridPoint2(1,2)); return {show};'
    yield owner, f'<init>({owner})', start + f'm.add(g); m.add(h); var copy=new IdentitySet<GridPoint2>(m); m.clear(); m=copy; return {show};'
    for args in ('(4)', '(4,0.5f)'):
        yield owner, '<init>(int)' if ',' not in args else '<init>(int,float)', G + f'var m=new IdentitySet<GridPoint2>{args}; m.add(g); m.add(h); return {show};'
    yield owner, 'with(java.lang.Object[])', G + f'var m=IdentitySet.with(new GridPoint2[]{{g,h,g}}); return {show};'
    yield owner, 'with(java.lang.Object[])', G + f'var m=IdentitySet.with(new GridPoint2[]{{}}); return {show};'
    yield owner, 'hashCode()', 'return new IdentitySet<String>().hashCode();'
    yield owner, 'hashCode()', start + 'm.add(g); m.add(h); var a=m.hashCode(); g.x=5; var b=new IdentitySet<GridPoint2>(m); return (a==m.hashCode())+"/"+(a==b.hashCode());'


ITEMS = 'a.items.length+"/"+a.size+"/"+a.ordered'


def arrays():
    for name in ('Array', 'SnapshotArray', 'DelayedRemovalArray'):
        owner, typ = U+name, f'{name}<String>'
        use = f'a.add("x"); a.add("y"); a.add("z"); a.removeIndex(0); return {ITEMS}+a+s.log;'
        for kind, arg in ((SUP, 's.array()'), (CLS, 'String.class')):
            yield owner, f'<init>({kind})', S + f'var a=new {typ}({arg}); return {ITEMS}+s.log;'
            yield owner, f'<init>({kind})', S + f'var a=new {typ}({arg}); {use}'
            for ordered in ('true', 'false'):
                for size in ('0', '2', '20'):
                    yield owner, f'<init>(boolean,int,{kind})', S + f'var a=new {typ}({ordered},{size},{arg}); {use}'
            yield owner, f'<init>(boolean,int,{kind})', S + attempt(f'var a=new {typ}(true,-1,{arg}); return a.size+"";', '+s.log')
    owner = U+'Array'
    for kind, arg in ((SUP, 's.array()'), (CLS, 'String.class')):
        yield owner, f'of({kind})', S + f'var a=Array.of({arg}); a.add("x"); return {ITEMS}+a+s.log;'
        for ordered in ('true', 'false'):
            yield owner, f'of(boolean,int,{kind})', S + f'var a=Array.of({ordered},3,{arg}); a.add("x"); a.add("y"); a.add("z"); a.removeIndex(0); return {ITEMS}+a+s.log;'
        for fill in ('', 'a.add("x"); ', 'a.add("x"); a.add(null); a.add("z"); '):
            yield owner, f'toArray({kind})', S + f'var a=new Array<String>(); {fill}var got=a.toArray({arg}); return got.length+"/"+(got.length==0 ? "none" : got[got.length-1])+s.log;'
        yield owner, f'toArray({kind})', S + f'var a=new Array<String>(); a.add("x"); var got=a.toArray({arg}); a.set(0,"y"); return got[0];'
    yield owner, f'toArray({SUP})', S + 'var a=new Array<String>(); a.add("x"); a.add("y"); ' + attempt('return a.toArray(s.single()).length+"";', '+s.log')
    owner = U+'Queue'
    for kind, arg in ((SUP, 's.array()'), (CLS, 'String.class')):
        for size in ('1', '4'):
            yield owner, f'<init>(int,{kind})', S + f'var q=new Queue<String>({size},{arg}); q.addFirst("x"); q.addLast("y"); q.addFirst("w"); q.removeLast(); return q+s.log;'
        yield owner, f'<init>(int,{kind})', S + attempt(f'var q=new Queue<String>(0,{arg}); q.addLast("x"); return q+"";', '+s.log')
        yield owner, f'<init>(int,{kind})', S + attempt(f'var q=new Queue<String>(-1,{arg}); return q+"";', '+s.log')
    owner = U+'ArrayMap'
    for kind, arg in ((SUP, 's.array(),s.array()'), (CLS, 'String.class,String.class')):
        use = 'm.put("a","x"); m.put("b","y"); m.put("c","z"); m.removeKey("a"); return m.keys.length+"/"+m.values.length+"/"+m.ordered+m+s.log;'
        yield owner, f'<init>({kind},{kind})', S + f'var m=new ArrayMap<String,String>({arg}); {use}'
        for ordered in ('true', 'false'):
            for size in ('0', '3', '9'):
                yield owner, f'<init>(boolean,int,{kind},{kind})', S + f'var m=new ArrayMap<String,String>({ordered},{size},{arg}); {use}'
    yield SUP, 'ANY', 'return ArraySupplier.ANY==ArraySupplier.object();'
    yield SUP, 'object()', 'return ArraySupplier.object()==ArraySupplier.object();'
    for n in (0, 1, 7):
        yield SUP, 'get(int)', S + f'return s.array().get({n}).length+s.log;'
        yield SUP, 'object()', f'return Supply.count(ArraySupplier.object(),{n});'
    yield SUP, 'get(int)', attempt('return Supply.count(ArraySupplier.object(),-1)+"";')


def queues():
    owner = U+'AtomicQueue'
    yield owner, '<init>(int)', 'var q=new AtomicQueue<String>(3); return q.poll();'
    for size in (0, 1, 2, 4):
        make = f'var q=new AtomicQueue<String>({size}); '
        yield owner, 'put(java.lang.Object)', attempt(make + 'return q.put("a")+"/"+q.put("b")+"/"+q.put("c")+"/"+q.put("d");')
        yield owner, 'poll()', attempt(make + 'q.put("a"); q.put("b"); q.put("c"); return q.poll()+"/"+q.poll()+"/"+q.poll()+"/"+q.poll();')
    yield owner, 'poll()', 'var q=new AtomicQueue<String>(3); var log=""; for(int i=0; i<9; i++) { q.put("a"+i); q.put("b"+i); log+=q.poll(); } return log;'
    yield owner, 'put(java.lang.Object)', 'var q=new AtomicQueue<String>(3); q.put(null); q.put("x"); return q.poll()+"/"+q.poll()+"/"+q.poll();'
    yield owner, '<init>(int)', attempt('var q=new AtomicQueue<String>(-1); return "made";')


WORDS = S + 'var a=new Array<String>(); a.add("a"); a.add("bbb"); a.add("cc"); a.add("dddd"); '
DRAIN = 'while(it.hasNext()) s.log+="="+it.next(); '


def predicates():
    for n in range(5):
        yield U+'Array', f'select({PRED})', WORDS + f'var it=a.select(s.longer({n})).iterator(); {DRAIN}return s.log;'
        yield PRED, f'evaluate({OBJ})', S + f'return s.longer({n}).evaluate("bb")+s.log;'
    yield U+'Array', f'select({PRED})', WORDS + 'var one=a.select(s.longer(1)); var two=a.select(s.longer(3)); var it=one.iterator(); ' + DRAIN + 'return (one==two)+s.log;'
    yield U+'Array', f'select({PRED})', WORDS + 'var view=a.select(s.longer(1)); return view.iterator()==view.iterator();'
    yield U+'Array', f'select({PRED})', WORDS + 'Collections.allocateIterators=true; var one=a.select(s.longer(1)); var two=a.select(s.longer(1)); var same=one==two || one.iterator()==one.iterator(); Collections.allocateIterators=false; return same;'
    for owner, make in ((PIT, 'new PredicateIterator<String>(s.cursor(a),s.longer(1))'), (PIT, 'new PredicateIterator<String>(s.iterable(a),s.longer(1))'),
                        (PAB, 'new PredicateIterable<String>(a,s.longer(1)).iterator()')):
        source = 'java.util.Iterator' if 's.cursor(' in make else 'java.lang.Iterable'
        init = f'<init>({source},{PRED})'
        start = WORDS + f'var it={make}; '
        yield owner, init, start + DRAIN + 'return s.log;'
        yield owner if owner == PAB else PIT, 'iterator()' if owner == PAB else 'next()', start + 'return it.next()+"/"+it.next()+"/"+it.next()+"/"+it.next()+s.log;'
        yield PIT, 'hasNext()', start + 'return it.hasNext()+"/"+it.hasNext()+"/"+it.next()+s.log;'
        yield PIT, 'next()', start + 'it.hasNext(); return it.next()+"/"+it.next()+s.log;'
        yield PIT, 'remove()', start + 'it.next(); it.remove(); return a.toString();'
        yield PIT, 'remove()', start + 'it.next(); it.next(); it.next(); it.remove(); return a.toString();'
        yield PIT, 'remove()', start + 'it.next(); it.hasNext(); ' + attempt('it.remove(); return "removed";', '+e.getMessage()+a')
    direct = WORDS + 'var from=s.cursor(a); var test=s.longer(1); var it=new PredicateIterator<String>(from,test); '
    yield PIT, 'next', direct + 'it.hasNext(); var held=it.next; return held+"/"+it.next()+"/"+it.next;'
    yield PIT, 'next', direct + 'it.next="forced"; return it.next()+"/"+it.next();'
    yield PIT, 'iterator', direct + 'return it.iterator==from;'
    yield PIT, 'iterator', direct + 'it.next(); it.iterator=s.cursor(new Array<String>(new String[]{"new","n"})); return it.next()+"/"+it.next();'
    yield PIT, 'predicate', direct + 'return it.predicate==test;'
    yield PIT, 'predicate', direct + 'it.predicate=s.longer(3); return it.next();'
    for step in ('', 'it.hasNext(); ', 'it.next(); ', 'it.next(); it.next(); ', 'it.next(); it.next(); it.next(); ', 'it.next(); it.next(); it.next(); it.next(); '):
        yield PIT, 'end', direct + step + 'return it.end;'
        yield PIT, 'peeked', direct + step + 'return it.peeked;'
    yield PIT, 'end', direct + 'it.end=true; return it.hasNext()+"/"+it.next();'
    yield PIT, 'peeked', direct + 'it.next(); it.hasNext(); it.peeked=false; it.remove(); return a.toString();'
    other = 'var b=new Array<String>(new String[]{"x","yy","zzz"}); '
    for kind, arg in (('java.util.Iterator', 's.cursor(b)'), ('java.lang.Iterable', 's.iterable(b)')):
        for step in ('', 'it.hasNext(); ', 'while(it.hasNext()) it.next(); '):
            yield PIT, f'set({kind},{PRED})', direct + other + step + f's.log=""; it.set({arg},s.longer(2)); return it.end+"/"+it.peeked+"/"+it.next()+"/"+it.next()+s.log;'
    nulls = S + 'var a=new Array<String>(); a.add(null); a.add("x"); a.add(null); a.add("y"); var it=new PredicateIterator<String>(s.cursor(a),s.any()); '
    yield PIT, 'next()', nulls + 'return it.next()+"/"+it.next()+"/"+it.next()+"/"+it.next();'
    yield PIT, 'hasNext()', nulls + 'return it.hasNext()+"/"+it.next()+"/"+it.hasNext()+"/"+it.next();'
    view = WORDS + other + 'var from=s.iterable(a); var test=s.longer(2); var view=new PredicateIterable<String>(from,test); '
    yield PAB, 'iterator', view + 'return view.iterator==null;'
    yield PAB, 'iterator', view + 'var cached=view.iterator(); return cached==view.iterator;'
    yield PAB, 'iterator', view + 'var cached=view.iterator(); view.iterator=null; return cached==view.iterator();'
    yield PAB, 'iterable', view + 'return view.iterable==from;'
    yield PAB, 'iterable', view + 'view.iterable=s.iterable(b); return view.iterator().next();'
    yield PAB, 'predicate', view + 'return view.predicate==test;'
    yield PAB, 'predicate', view + 'view.predicate=s.longer(3); return view.iterator().next();'
    yield PAB, f'set(java.lang.Iterable,{PRED})', view + 'view.set(s.iterable(b),s.longer(1)); var it=view.iterator(); ' + DRAIN + 'return s.log;'
    yield PAB, 'iterator()', view + 'view.iterator().next(); var it=view.iterator(); ' + DRAIN + 'return s.log;'
    yield PAB, 'iterator()', view + 'return view.iterator()==view.iterator();'


STATE = 'p.getFree()+"/"+p.peak+"/"+p.max+"/"+s.made'


def pools():
    for owner, make in ((U+'Pool', 'pool'), (FLUSH, 'flushable')):
        for args in ('', '3', '0', '-1', '3,2', '3,0'):
            signature = f'<init>({",".join(["int"]*len(args.split(","))) if args else ""})'
            yield owner, signature, S + attempt(f'var p=s.{make}({args}); var x=p.obtain(); var y=p.obtain(); p.free(x); p.free(y); p.fill(4); return {STATE};')
            yield owner, signature, S + attempt(f'var p=s.{make}({args}); var x=p.obtain(); p.free(x); var y=p.obtain(); return (x==y)+"/"+y.x+"/"+{STATE};')
    start = S + 'var p=s.flushable(2,3); var x=p.obtain(); var y=p.obtain(); '
    yield FLUSH, 'obtain()', start + f'return x.x+"/"+y.x+"/"+{STATE};'
    yield FLUSH, 'obtain()', start + f'p.flush(); return (p.obtain()==y)+"/"+(p.obtain()==x)+"/"+{STATE};'
    yield FLUSH, 'flush()', start + f'p.flush(); p.flush(); return {STATE};'
    yield FLUSH, 'flush()', start + f'p.obtain(); p.obtain(); p.flush(); return {STATE};'
    yield FLUSH, 'flush()', S + f'var p=s.flushable(); p.flush(); return {STATE};'
    yield FLUSH, f'free({OBJ})', start + f'p.free(x); p.flush(); return {STATE};'
    yield FLUSH, f'free({OBJ})', start + f'p.free(new GridPoint2(x.x,x.y)); p.flush(); return {STATE};'
    yield FLUSH, f'free({OBJ})', start + attempt(f'p.free(null); return {STATE};', f'+{STATE}')
    several = 'var all=new Array<GridPoint2>(); all.add(y); all.add(null); all.add(new GridPoint2()); '
    yield FLUSH, f'freeAll({U}Array)', start + several + f'p.freeAll(all); var before={STATE}; p.flush(); return before+"|"+{STATE};'
    yield FLUSH, f'freeAll({U}Array)', start + f'p.freeAll(new Array<GridPoint2>()); return {STATE};'
    yield FLUSH, f'freeAll({U}Array)', start + attempt('p.freeAll(null); return "freed";')
    supply = U+'DefaultPool$PoolSupplier'
    reset = S + 'Pools.set(GridPoint2.class,s.pool(4,3)); '
    yield POOLS, f'set({CLS},{U}Pool)', S + 'var p=s.pool(); Pools.set(GridPoint2.class,p); return Pools.get(GridPoint2.class)==p;'
    yield POOLS, f'set({CLS},{U}Pool)', reset + 'var x=Pools.obtain(GridPoint2.class); Pools.free(x); return x.x+"/"+s.made+"/"+Pools.get(GridPoint2.class).getFree();'
    for args, signature in (('s.supplier()', f'set({supply})'), ('s.supplier(),1', f'set({supply},int)')):
        yield POOLS, signature, S + f'Pools.set({args}); var p=Pools.get(GridPoint2.class); var x=p.obtain(); var y=p.obtain(); p.free(x); p.free(y); return x.x+"/"+y.x+"/"+{STATE};'
    yield POOLS, f'get({CLS})', reset + f'var p=Pools.get(GridPoint2.class); return (p==Pools.get(GridPoint2.class,9))+"/"+{STATE};'
    yield POOLS, f'get({CLS})', 'var p=Pools.get(Rectangle.class); return p.max+"/"+(p==Pools.get(Rectangle.class,5));'
    yield POOLS, f'get({CLS},int)', 'var p=Pools.get(Ellipse.class,7); return p.max+"/"+p.getFree()+"/"+(p==Pools.get(Ellipse.class));'
    yield POOLS, f'get({CLS})', 'var p=Pools.get(Circle.class); return p.max+"/"+(p.obtain().radius==0);'
    yield POOLS, f'obtain({CLS})', reset + 'return Pools.obtain(GridPoint2.class).x+"/"+Pools.obtain(GridPoint2.class).x;'
    yield POOLS, f'obtain({CLS})', 'var x=Pools.obtain(Rectangle.class); return (x.width==0)+"/"+(x==Pools.obtain(Rectangle.class));'
    yield POOLS, f'obtain({CLS})', 'var x=Pools.obtain(Rectangle.class); Pools.free(x); return x==Pools.obtain(Rectangle.class);'
    yield POOLS, f'free({OBJ})', 'var x=new Rectangle(1,2,3,4); Pools.free(x); return Pools.obtain(Rectangle.class)==x;'
    yield POOLS, f'free({OBJ})', 'Pools.free(new Vector3()); return "ignored";'
    yield POOLS, f'free({OBJ})', attempt('Pools.free(null); return "freed";')
    mixed = reset + 'var all=new Array<Object>(); all.add(null); all.add(new Vector3()); all.add(new GridPoint2(5,6)); all.add(new GridPoint2(7,8)); '
    yield POOLS, f'freeAll({U}Array)', mixed + 'Pools.freeAll(all); return Pools.get(GridPoint2.class).getFree()+"/"+Pools.obtain(GridPoint2.class).x;'
    for same in ('true', 'false'):
        yield POOLS, f'freeAll({U}Array,boolean)', mixed + f'Pools.freeAll(all,{same}); return Pools.get(GridPoint2.class).getFree()+"/"+Pools.obtain(GridPoint2.class).x;'
    yield POOLS, f'freeAll({U}Array)', attempt('Pools.freeAll(null); return "freed";')
    yield POOLS, 'THROW_ON_REFLECTION_POOL_CREATION', 'return Pools.THROW_ON_REFLECTION_POOL_CREATION;'
    yield POOLS, 'THROW_ON_REFLECTION_POOL_CREATION', 'Pools.THROW_ON_REFLECTION_POOL_CREATION=true; try { Pools.get(Vector2.class); return "made"; } catch(Exception e) { return e.getMessage(); } finally { Pools.THROW_ON_REFLECTION_POOL_CREATION=false; }'
    yield POOLS, 'THROW_ON_REFLECTION_POOL_CREATION', 'Pools.THROW_ON_REFLECTION_POOL_CREATION=true; var p=Pools.get(Rectangle.class); Pools.THROW_ON_REFLECTION_POOL_CREATION=false; return p.max;'
    yield POOLS, 'WARN_ON_REFLECTION_POOL_CREATION', 'return Pools.WARN_ON_REFLECTION_POOL_CREATION;'
    yield POOLS, 'WARN_ON_REFLECTION_POOL_CREATION', 'Pools.WARN_ON_REFLECTION_POOL_CREATION=false; var p=Pools.get(Vector4.class); Pools.WARN_ON_REFLECTION_POOL_CREATION=true; return p.max;'


def small():
    yield U+'Scaling', '<init>()', S + 'var v=s.scale().apply(1.5f,2.25f,30,40); return v.x+"/"+v.y;'
    yield U+'Disposable', 'dispose()', S + 's.gone().dispose(); return s.log;'
    yield U+'Align', '<init>()', 'return new Align()!=new Align();'


def fixtures():
    yield from capacities()
    yield from identities()
    yield from arrays()
    yield from queues()
    yield from predicates()
    yield from pools()
    yield from small()


ARRAY = 'new Array<String>()'
CURSOR = 'Iterator<String>'
TYPES = {
    U+'Array$ArrayIterator': (f'{ARRAY}.iterator()', ARRAY), U+'Array$ArrayIterable': (f'new ArrayIterable<String>({ARRAY})', ARRAY),
    U+'Queue$QueueIterator': ('new Queue<String>().iterator()', ARRAY), U+'Queue$QueueIterable': ('new QueueIterable<String>(new Queue<String>())', ARRAY),
    U+'ObjectSet$ObjectSetIterator': ('new ObjectSet<String>().iterator()', 'new IntSet().iterator()'), U+'IntSet$IntSetIterator': ('new IntSet().iterator()', 'new LongSet().iterator()'),
    U+'LongSet$LongSetIterator': ('new LongSet().iterator()', 'new IntSet().iterator()'), U+'OrderedSet$OrderedSetIterator': ('new OrderedSet<String>().iterator()', 'new ObjectSet<String>().iterator()'),
    U+'OrderedMap$OrderedMapEntries': ('new OrderedMap<String,String>().entries()', 'new ObjectMap<String,String>().entries()'),
    U+'OrderedMap$OrderedMapKeys': ('new OrderedMap<String,String>().keys()', 'new OrderedMap<String,String>().values()'),
    U+'OrderedMap$OrderedMapValues': ('new OrderedMap<String,String>().values()', 'new ObjectMap<String,String>().values()'),
    U+'ArrayMap$Entries': ('new ArrayMap<String,String>().entries()', 'new ObjectMap<String,String>().entries()'), U+'ArrayMap$Values': ('new Values<String>(new ArrayMap<Object,String>())', 'new ArrayMap<String,String>().entries()'),
    U+'Sort': ('Sort.instance()', 'Select.instance()'), U+'Select': ('Select.instance()', 'Sort.instance()'), U+'QuickSelect': ('new QuickSelect<String>()', 'new Sort()'),
    U+'Collections': ('new Collections()', ARRAY), SUP: ('s.array()', 's'), U+'AtomicQueue': ('new AtomicQueue<String>(1)', 'new Queue<String>()'),
    FLUSH: ('s.flushable()', 's.pool()'), U+'IdentityMap': ('new IdentityMap<String,String>()', 'new ObjectMap<String,String>()'),
    U+'IdentitySet': ('new IdentitySet<String>()', 'new ObjectSet<String>()'), PRED: ('s.any()', 's'), PIT: (f'new PredicateIterator<String>(s.cursor({ARRAY}),s.any())', f'{ARRAY}.iterator()'),
    PAB: (f'{ARRAY}.select(s.any())', ARRAY), U+'DefaultPool$PoolSupplier': ('s.supplier()', 's'),
    U+'BinaryHeap': ('new BinaryHeap()', ARRAY), U+'Scaling': ('Scaling.fill', ARRAY), U+'Disposable': ('s.gone()', 's'), U+'Align': ('new Align()', ARRAY),
}


def simple(owner):
    return owner.replace('$', '.').split('.')[-1]


def type_checks():
    for owner in TYPES:
        yield owner, '@type', f'container{simple(owner)}Type()'
    yield POOLS, '@type', 'containerPoolsType()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'containerCase{i}()'


def ts(body):
    body = re.sub(r'\bit\.next\b(?!\()', 'it.nextValue', body)
    body = re.sub(r'\bview\.iterator\b(?!\()', 'view.cachedIterator', body)
    body = re.sub(r'new String\[\]\{([^}]*)\}|new GridPoint2\[\]\{([^}]*)\}', lambda m: f'[{m[1] or m[2] or ""}]', body)
    body = re.sub(r'new (\w+)<([^(]*)>\(', lambda m: f'new {m[1]}<{",".join(["any"] * len(m[2].split(",")))}>(', body)
    body = re.sub(r'(?<=\d)[fL]\b', '', body).replace('String.class', 'GridPoint2').replace('.class', '').replace('Pools.', 'pooled.')
    body = re.sub(r'\bArray\b', 'GdxArray', body)
    body = body.replace('for(int i', 'for(let i').replace('catch(Exception e)', 'catch(e:any)').replace('e.getMessage()', 'e.message')
    return re.sub(r'\bvar (\w+)=', r'let \1:any=', body)


def helpers(language):
    java = language == 'java'
    if not java:
        yield 'const pooled:any=Pools;\n'
    for owner, (value, other) in TYPES.items():
        name = simple(owner)
        if java:
            yield f'static Object container{name}Type() {{ {S}Object wide={value}; Object other={other}; return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function container{name}Type() {{ {ts(S)} const wide:unknown={ts(value)}; const other:unknown={ts(other)}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); }}\n'
    check = 'return ClassReflection.getSimpleName({0})+ClassReflection.isAssignableFrom({0},{0})+ClassReflection.isAssignableFrom({0},{1})+ClassReflection.isInstance({0},new Rectangle());'
    if java:
        yield f'static Object containerPoolsType() {{ {check.format("Pools.class", "Rectangle.class")} }}\n'
    else:
        yield f'function containerPoolsType() {{ {check.format("Pools", "Rectangle")} }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object containerCase{i}() {{ {body} }}\n'
        else:
            yield f'function containerCase{i}():any {{ {ts(body)} }}\n'


JAVA = '''package probes;
import com.badlogic.gdx.math.GridPoint2;
import com.badlogic.gdx.math.Vector2;
import com.badlogic.gdx.utils.*;
public class Supply {
    public String log = "";
    public int made;
    public static String kind(Exception e) { return e.getClass().getSimpleName(); }
    public static String sorted(String text) { char[] all = text.toCharArray(); java.util.Arrays.sort(all); return new String(all); }
    public static int count(ArraySupplier<?> supplier, int size) { return ((Object[]) supplier.get(size)).length; }
    public ArraySupplier<String[]> array() {
        return size -> { log += "+" + size; return new String[size]; };
    }
    public ArraySupplier<String[]> single() { return size -> { log += "+" + size; return new String[1]; }; }
    public Predicate<String> longer(int length) {
        return text -> { log += "?" + text; return text.length() > length; };
    }
    public Predicate<String> any() { return text -> true; }
    public Iterable<String> iterable(Array<String> items) { return () -> items.iterator(); }
    public java.util.Iterator<String> cursor(Array<String> items) { return items.iterator(); }
    GridPoint2 point() { return new GridPoint2(++made, 0); }
    public DefaultPool.PoolSupplier<GridPoint2> supplier() { return this::point; }
    public Pool<GridPoint2> pool() { return new Pool<GridPoint2>() { protected GridPoint2 newObject() { return point(); } }; }
    public Pool<GridPoint2> pool(int capacity) { return new Pool<GridPoint2>(capacity) { protected GridPoint2 newObject() { return point(); } }; }
    public Pool<GridPoint2> pool(int capacity, int max) { return new Pool<GridPoint2>(capacity, max) { protected GridPoint2 newObject() { return point(); } }; }
    public FlushablePool<GridPoint2> flushable() { return new FlushablePool<GridPoint2>() { protected GridPoint2 newObject() { return point(); } }; }
    public FlushablePool<GridPoint2> flushable(int capacity) { return new FlushablePool<GridPoint2>(capacity) { protected GridPoint2 newObject() { return point(); } }; }
    public FlushablePool<GridPoint2> flushable(int capacity, int max) { return new FlushablePool<GridPoint2>(capacity, max) { protected GridPoint2 newObject() { return point(); } }; }
    public Scaling scale() {
        return new Scaling() {
            public Vector2 apply(float sourceWidth, float sourceHeight, float targetWidth, float targetHeight) {
                return new Vector2(targetWidth - sourceWidth, targetHeight - sourceHeight);
            }
        };
    }
    public Disposable gone() { return () -> log += "gone"; }
}
'''
TS = '''
const mark=(name:string)=>"[[java:com.badlogic.gdx.utils."+name+"]]";
function named<T extends object>(name:string, value:T):T { (value as any)[mark(name)]=true; return value; }
export class Supply {
    log="";
    made=0;
    static kind(e:any){ return e.name; }
    static sorted(text:string){ return text.split("").sort().join(""); }
    static count(supplier:any,size:number){ return supplier.get(size).length; }
    array():any { return named("ArraySupplier",{get:(size:number)=>{ this.log+="+"+size; if(size<0) throw {name:"NegativeArraySizeException"}; const items:(string|null)[]=[]; for(let i=0;i<size;i++) items.push(null); return items; }}); }
    single():any { return {get:(size:number)=>{ this.log+="+"+size; return [null]; }}; }
    longer(length:number):any { return named("Predicate",{evaluate:(text:string)=>{ this.log+="?"+text; return text.length>length; }}); }
    any():any { return named("Predicate",{evaluate:()=>true}); }
    iterable(items:any):any { return {iterator:()=>items.iterator()}; }
    cursor(items:any):any { return items.iterator(); }
    point(){ return new GridPoint2(++this.made,0); }
    supplier():any { return named("DefaultPool.PoolSupplier",{get:()=>this.point()}); }
    pool(capacity?:number,max?:number):any { const p=new Pool<any>(capacity,max); p.newObject=()=>this.point(); return p; }
    flushable(capacity?:number,max?:number):any { const p=new FlushablePool<any>(capacity,max); p.newObject=()=>this.point(); return p; }
    scale():any { const x=new Scaling(); x.apply=(a:number,b:number,c:number,d:number)=>new Vector2(c-a,d-b); return x; }
    gone():any { return named("Disposable",{dispose:()=>{ this.log+="gone"; }}); }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/Supply.java').write_text(JAVA)
    M = f'{ROOT}/modules/gdx/'
    (directory/'supply.ts').write_text(f'import {{Pool, FlushablePool}} from "{M}collections.c";\nimport {{GridPoint2}} from "{M}geometry.c";\nimport {{Scaling, Vector2}} from "{M}gdx.c";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.Supply supply.ts\n')
    java = 'import probes.Supply;\n' + ''.join(f'import {owner.replace("$", ".")};\n' for owner in NEW)
    return java, f'import {{Supply}} from "./supply.ts";\nimport {{{", ".join(simple(x) for x in NEW)}}} from "{M}collections.c";\n'
