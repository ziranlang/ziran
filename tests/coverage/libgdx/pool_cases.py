"""Object ownership, bounded reuse, supplier dispatch and exact class lookup."""
from font_cases import RUN, LAYOUT

UTIL = 'com.badlogic.gdx.utils.'
POOL = UTIL + 'Pool'
DEFAULT = UTIL + 'DefaultPool'
REFLECT = UTIL + 'ReflectionPool'
MANAGER = UTIL + 'PoolManager'
RESET = POOL + '$Poolable'
SUPPLIER = DEFAULT + '$PoolSupplier'
CLASS = 'java.lang.Class'
TYPES = (POOL, DEFAULT, REFLECT, MANAGER, RESET, SUPPLIER)
IMPORTS = [(name.replace('$', '.'), 'collections.c') for name in (*TYPES, UTIL + 'Array')]
IMPORTS += [(RUN.replace('$','.'), 'records.c'), (LAYOUT,'records.c'),
            ('com.badlogic.gdx.math.GridPoint2','geometry.c'), ('com.badlogic.gdx.math.Vector2','gdx.c'),
            ('com.badlogic.gdx.math.Intersector.SplitTriangle','geometry.c'),
            (UTIL+'reflect.ClassReflection','contracts.c')]
FACTORY = 'new PointSupplier()'
NEW = 'var p=new DefaultPool<GridPoint2>('+FACTORY+',0,2); '
START = 'var m=new PoolManager(); '
REGISTER = START+NEW+'m.addPool(GridPoint2.class,p); '


def raises(statement):
    return 'try { '+statement+' return false; } catch(RuntimeException e) { return true; }'


def fixtures():
    for owner, name, arg, argtype in [(DEFAULT,'DefaultPool',FACTORY,SUPPLIER),
                                      (REFLECT,'ReflectionPool','GridPoint2.class',CLASS)]:
        for extra,count in [('',0),(',1',1),(',1,2',2)]:
            setup=f'var p=new {name}<GridPoint2>({arg}{extra}); '
            signature='<init>('+argtype+',int'*count+')'
            for expr in ('p.max','p.peak','p.getFree()','p.obtain().x','p.obtain()!=p.obtain()',
                         'p.obtain().y'):
                yield owner,signature,setup+'return '+expr+';'
            yield owner,signature,setup+'p.fill(3); return p.getFree();'
            if count:
                yield owner,signature,raises(f'new {name}<GridPoint2>({arg},-2'+(',4' if count==2 else '')+');')
    yield REFLECT,'<init>(java.lang.Class)',raises('new ReflectionPool<SplitTriangle>(SplitTriangle.class);')
    for limit in (-1,0,1,3):
        setup=f'var p=new DefaultPool<GridPoint2>({FACTORY},0,{limit}); '
        yield POOL,'max',setup+'return p.max;'
        for count in (-1,0,1,4):
            fill=setup+f'p.fill({count}); p.fill(1); '
            yield POOL,'fill(int)',fill+'return p.getFree();'
            yield POOL,'peak',fill+'p.obtain(); p.clear(); return p.peak;'
            yield POOL,'getFree()',fill+'p.obtain(); return p.getFree();'
        two=setup+'var a=p.obtain(); a.x=20; var b=p.obtain(); b.x=30; p.free(a); p.free(b); '
        for expr in ('p.getFree()','p.peak','p.obtain()==a','p.obtain()==b','p.obtain().x'):
            yield POOL,'free(java.lang.Object)',two+'return '+expr+';'
        for expr in ('p.obtain().x','p.obtain()==a','p.obtain()==b','p.getFree()'):
            yield POOL,'obtain()',two+'p.obtain(); return '+expr+';'
        for expr in ('p.getFree()','p.peak','p.obtain()!=a','p.obtain()!=b'):
            yield POOL,'clear()',two+'p.clear(); return '+expr+';'
        batch=(setup+'var list=new Array<GridPoint2>(); var a=new GridPoint2(4,6); var b=new GridPoint2(7,3); '
               'list.add(a); list.add(null); list.add(b); p.freeAll(list); ')
        for expr in ('p.getFree()','p.peak','list.size','list.get(2)==b','p.obtain()==a','p.obtain()==b'):
            yield POOL,'freeAll('+UTIL+'Array)',batch+'return '+expr+';'
    for method,sig in [('free','java.lang.Object'),('freeAll',UTIL+'Array')]:
        yield POOL,f'{method}({sig})',NEW+raises('p.'+method+'(null);')
    run='var p=new ReflectionPool<GlyphRun>(GlyphRun.class,0,1); var a=p.obtain(); a.xAdvances.add(4); '
    for expr in ('a.xAdvances.size','b.xAdvances.size','p.obtain()==a','p.getFree()'):
        yield POOL,'free(java.lang.Object)',run+'var b=p.obtain(); b.xAdvances.add(2); p.free(a); p.free(b); return '+expr+';'
    yield POOL,'clear()',run+'p.free(a); a.xAdvances.add(3); p.clear(); return a.xAdvances.size;'
    yield RESET,'reset()','var a=new GlyphRun(); a.xAdvances.add(4); Poolable b=a; b.reset(); return a.xAdvances.size;'
    yield RESET,'reset()','var a=new GlyphLayout(); a.width=21; Poolable b=a; b.reset(); return a.width;'
    for expr in ('f.get().x','f.get().y','f.get()!=f.get()'):
        yield SUPPLIER,'get()',f'PoolSupplier<GridPoint2> f={FACTORY}; return {expr};'
    yield MANAGER,'<init>()',START+'return m.hasPool(GridPoint2.class);'
    yield MANAGER,'<init>()',REGISTER+'return new PoolManager().hasPool(GridPoint2.class);'
    for kind,setup in [(POOL,REGISTER),(SUPPLIER,START+f'm.addPool(GridPoint2.class,{FACTORY}); ')]:
        method=f'addPool({CLASS},{kind})'
        for expr in ('m.hasPool(GridPoint2.class)','m.hasPool(Vector2.class)','((GridPoint2)m.obtain(GridPoint2.class)).x'):
            yield MANAGER,method,setup+'return '+expr+';'
        yield MANAGER,method,REGISTER+'var next=new ReflectionPool<GridPoint2>(GridPoint2.class); try { m.addPool(GridPoint2.class,'+('next' if kind==POOL else FACTORY)+'); return false; } catch(RuntimeException e) { return m.getPool(GridPoint2.class)!=p; }'
    for method in ('getPool','getPoolOrNull','hasPool','obtain','obtainOrNull'):
        call='m.'+method+'(GridPoint2.class)'
        signature=method+'('+CLASS+')'
        if method in ('getPool','obtain'):
            yield MANAGER,signature,START+raises(call+';')
        else:
            yield MANAGER,signature,START+'return '+call+(';' if method=='hasPool' else '==null;')
        yield MANAGER,signature,REGISTER+'var a=p.obtain(); p.free(a); return '+call+(';' if method=='hasPool' else '==p;' if method.startswith('get') else '==a;')
    both=REGISTER+'var q=new ReflectionPool<Vector2>(Vector2.class); m.addPool(Vector2.class,q); var a=new GridPoint2(); var b=new Vector2(); m.free(a); m.free(b); '
    for expr in ('p.getFree()','q.getFree()','m.obtain(Vector2.class)==b','m.obtain(GridPoint2.class)==a'):
        yield MANAGER,'free(java.lang.Object)',both+'return '+expr+';'
    for expr in ('p.getFree()','q.getFree()','m.hasPool(GridPoint2.class)','m.getPool(Vector2.class)==q','m.obtain(Vector2.class)!=b'):
        yield MANAGER,'clear()',both+'m.clear(); return '+expr+';'
    for value in ('new Vector2()','null'):
        yield MANAGER,'free(java.lang.Object)',REGISTER+raises('m.free('+value+');')


def type_checks():
    for owner in (POOL,DEFAULT,REFLECT,MANAGER,RESET):
        yield owner,'@type','pooled'+owner.split('.')[-1].split('$')[-1]+'Alias()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'poolCase{i}()'


def helpers(language):
    java=language=='java'
    if java:
        yield 'static class PointSupplier implements PoolSupplier<GridPoint2> { public GridPoint2 get() {return new GridPoint2(8,5);} }\n'
    else:
        yield 'class PointSupplier implements PoolSupplier<GridPoint2> { get() {return new GridPoint2(8,5);} }\n'
    for owner,_,expr in type_checks():
        name=owner.split('.')[-1].split('$')[-1]
        ctor={RESET:'new GlyphRun()',MANAGER:'new PoolManager()',REFLECT:'new ReflectionPool<GridPoint2>(GridPoint2.class)'}.get(owner,NEW[6:-2])
        action={RESET:'x.xAdvances.add(3); alias.reset(); return x.xAdvances.size;',MANAGER:'alias.addPool(GridPoint2.class,new ReflectionPool<GridPoint2>(GridPoint2.class)); return x.hasPool(GridPoint2.class);'}.get(owner,'alias.fill(2); return x.getFree();')
        typed=name+('<GridPoint2>' if owner in (POOL,DEFAULT,REFLECT) else '')
        if java:
            yield f'static Object {expr} {{var x={ctor}; Object a=x; Object b=new Vector2(); if(!(a instanceof {name}) || b instanceof {name})return -1; {typed} alias=({typed})a; {action}}}\n'
        else:
            ctor=ctor.replace('.class','')
            yield f'function {expr} {{const x={ctor}; const a:unknown=x; if(!ClassReflection.isInstance({name},a) || ClassReflection.isInstance({name},new Vector2()))return -1; const alias=a as {typed}; {action.replace(".class","")}}}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if java:
            yield f'static Object poolCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('.class','').replace('RuntimeException e','e')
            body=body.replace('((GridPoint2)m.obtain(GridPoint2))','m.obtain<GridPoint2>(GridPoint2)')
            body=body.replace('Poolable b=a','const b:Poolable=a').replace('new Array<','new GdxArray<')
            body=body.replace('PoolSupplier<GridPoint2> f=', 'const f:PoolSupplier<GridPoint2>=')
            yield f'function poolCase{i}() {{ {body} }}\n'
