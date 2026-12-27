"""Stateful maps and their live entries/iterators, measured against libGDX."""
import re

MAPS = [('ObjectMap','String,String','java.lang.Object','java.lang.Object'),
        ('ObjectIntMap','String','java.lang.Object','int'),
        ('ObjectFloatMap','String','java.lang.Object','float'),
        ('IntMap','String','int','java.lang.Object'),
        ('IntIntMap','','int','int'),('IntFloatMap','','int','float'),
        ('LongMap','String','long','java.lang.Object'),
        ('ObjectLongMap','String','java.lang.Object','long')]
PACKAGE = 'com.badlogic.gdx.utils.'


def fixtures():
    for name, generic, keytype, valtype in MAPS:
        owner=PACKAGE+name
        typ=name+('<'+generic+'>' if generic else '')
        numeric=valtype!='java.lang.Object'
        key='"one"' if keytype=='java.lang.Object' else '0'
        other='"two"' if keytype=='java.lang.Object' else '-7'
        missing='"missing"' if keytype=='java.lang.Object' else '42'
        value='1.25f' if valtype=='float' else '3' if numeric else '"red"'
        nextvalue='7.5f' if valtype=='float' else '7' if numeric else '"blue"'
        default='-4' if numeric else '"absent"'
        base=f'var m=new {typ}(); m.put({key},{value}); m.put({other},{nextvalue}); '
        observe=lambda expr:expr if numeric else f'({expr}=="red" ? 1 : {expr}=="blue" ? 2 : {expr}==null ? 3 : 4)'
        get=lambda k:f'm.get({k}'+(', -4)' if numeric else ')')
        yield owner,'<init>()',f'var m=new {typ}(); return m.size*10+(m.isEmpty()?1:0);'
        yield owner,f'<init>({owner})',base+f'var copy=new {typ}(m); m.remove({key}'+(', -4); ' if numeric else '); ')+f'return copy.size*10+{observe("copy.get("+key+(", -4)" if numeric else ")"))};'
        yield owner,'size',base+'return m.size;'
        yield owner,f'put({keytype},{valtype})',base+f'm.put({key},{nextvalue}); return m.size*10+{observe(get(key))};'
        yield owner,f'putMissing({keytype},{valtype})',base+f'm.putMissing({key},{nextvalue}); return m.size*10+{observe(get(key))};'
        yield owner,f'putMissing({keytype},{valtype})',base+f'm.putMissing({missing},{value}); return m.size;'
        if numeric:
            for method in ['put','putMissing']:
                for k in [key,missing]:
                    yield owner,f'{method}({keytype},{valtype},{valtype})',base+f'return m.{method}({k},{nextvalue},-4);'
            for k in [key,missing]:
                yield owner,f'getAndIncrement({keytype},{valtype},{valtype})',base+f'double before=m.getAndIncrement({k},2,5); return before*10+{get(k)};'
        for k in [key,missing]:
            signature=f'get({keytype},{valtype})' if numeric else f'get({keytype})'
            yield owner,signature,base+f'return {observe(get(k))};'
            if not numeric:
                yield owner,f'get({keytype},java.lang.Object)',base+f'return m.get({k},"absent")=="absent" ? 1 : 0;'
            yield owner,f'containsKey({keytype})',base+f'return m.containsKey({k}) ? 1 : 0;'
            signature=f'remove({keytype},{valtype})' if numeric else f'remove({keytype})'
            call=f'm.remove({k}'+(', -4)' if numeric else ')')
            yield owner,signature,base+f'return {observe(call)};'
        for v in [value,('-50' if numeric else 'null')]:
            sig=f'containsValue({valtype})' if numeric else 'containsValue(java.lang.Object,boolean)'
            arg=v if numeric else v+',false'
            yield owner,sig,base+f'return m.containsValue({arg}) ? 1 : 0;'
            sig=f'findKey({valtype}'+(',int)' if numeric and keytype!='java.lang.Object' else ')' if numeric else f',boolean,{keytype})' if keytype!='java.lang.Object' else ',boolean)')
            arg=v+(',42' if numeric and keytype!='java.lang.Object' else '' if numeric else ',false,42' if keytype!='java.lang.Object' else ',false')
            yield owner,sig,base+(f'return m.findKey({arg});' if keytype!='java.lang.Object' else f'return m.findKey({arg})=="one" ? 1 : m.findKey({arg})==null ? 2 : 3;')
        if valtype=='float':
            for v,epsilon in [('1.3f','0.1f'),('1.5f','0.1f'),('1.25f','-0.1f')]:
                yield owner,'containsValue(float,float)',base+f'return m.containsValue({v},{epsilon}) ? 1 : 0;'
                signature='findKey(float,float,int)' if keytype!='java.lang.Object' else 'findKey(float,float)'
                call=f'm.findKey({v},{epsilon}'+(',42)' if keytype!='java.lang.Object' else ')')
                yield owner,signature,base+(f'return {call};' if keytype!='java.lang.Object' else f'return {call}=="one" ? 1 : {call}==null ? 2 : 3;')
        for method in ['isEmpty','notEmpty']:
            yield owner,method+'()',base+f'return m.{method}()?1:0;'
            yield owner,method+'()',f'var m=new {typ}(); return m.{method}()?1:0;'
        yield owner,'clear()',base+'m.clear(); return m.size*10+(m.isEmpty()?1:0);'
        yield owner,f'putAll({owner})',base+f'var b=new {typ}(); b.put({key},{nextvalue}); b.putAll(m); return b.size*10+{observe("b.get("+key+(", -4)" if numeric else ")"))};'
        for method in ['equals']+([] if numeric else ['equalsIdentity']):
            yield owner,method+'(java.lang.Object)',base+f'return m.{method}(new {typ}(m))?1:0;'
            yield owner,method+'(java.lang.Object)',base+f'return m.{method}(null)?1:0;'
            yield owner,method+'(java.lang.Object)',base+f'var b=new {typ}(m); b.put({key},{nextvalue}); return m.{method}(b)?1:0;'
        yield owner,'hashCode()',base+'return m.hashCode();'
        # Contents are observed without depending on an unspecified hash order.
        for method in ['entries','iterator']:
            yield owner,method+'()',base+f'var it=m.{method}(); double count=0; while(it.hasNext()) {{ var entry=it.next(); if(m.containsKey(entry.key)) count++; }} return count;'
        for method,projection in [('keys','key'),('values','value')]:
            check='it.hasNext' if method=='keys' and keytype!='java.lang.Object' else 'it.hasNext()'
            yield owner,method+'()',base+f'var it=m.{method}(); double count=0; while({check}) {{ it.next(); count++; }} return count;'
        for group,method in [('Entries','entries'),('Keys','keys'),('Values','values')]:
            nested=owner+'$'+group
            intkeys=group=='Keys' and keytype!='java.lang.Object'
            if not intkeys:
                yield nested,'hasNext()',base+f'var it=m.{method}(); it.next(); it.next(); return it.hasNext()?1:0;'
            yield nested,'next()',base+f'var it=m.{method}(); it.next(); it.next(); try {{ it.next(); return -1; }} catch(Exception e) {{ return m.size; }}'
            if not intkeys: yield nested,'iterator()',base+f'var it=m.{method}(); return it.iterator()==it ? 1:0;'
            if not intkeys: yield nested,'hasNext()',base+f'var first=m.{method}(); var second=m.{method}(); try {{ first.hasNext(); return -1; }} catch(Exception e) {{ return second.hasNext()?7:0; }}'
            if group!='Entries':
                yield nested,'toArray()',base+f'var it=m.{method}(); it.next(); var result=it.toArray(); return result.size;'
                target={'int':'IntArray','float':'FloatArray','long':'LongArray','java.lang.Object':'Array'}[keytype if group=='Keys' else valtype]
                params='<String>' if target=='Array' else ''
                if not (name in ('IntMap','LongMap') and group=='Values'): yield nested,f'toArray({PACKAGE+target})',base+f'var it=m.{method}(); var target=new {target}{params}(); return it.toArray(target)==target ? target.size : -1;'
            # remove() is inherited from a non-public helper and has no row here.
        for field in ['key','value']:
            yield owner+'$Entry',field,base+f'var it=m.entries(); var e=it.next(); return '+('m.containsKey(e.key)' if field=='key' else 'm.containsValue(e.value'+(')' if numeric else ',true)'))+' ? 1:0;'
        if keytype=='java.lang.Object':
            # Equal independent mutable value objects must address one map slot.
            t=name+('<GridPoint2,String>' if name=='ObjectMap' else '<GridPoint2>')
            ret='m.get(new GridPoint2(2,3),-4)' if numeric else '(m.get(new GridPoint2(2,3))=="three" ? 3:-1)'
            put='3' if numeric else '"three"'
            yield owner,f'containsKey({keytype})',f'var m=new {t}(); m.put(new GridPoint2(2,3),{put}); return m.containsKey(new GridPoint2(2,3)) ? {ret} : -1;'

    # Keep keys and values distinct even when their low 32 bits are identical.
    obj = PACKAGE + 'ObjectLongMap'
    longs = PACKAGE + 'LongMap'
    for number in (4294967297, -4294967295, 9007199254740991, -9007199254740991):
        keys = f'var m=new LongMap<String>(); m.put(1L,"low"); m.put({number}L,"high"); '
        values = f'var m=new ObjectLongMap<String>(); m.put("low",1L); m.put("high",{number}L); '
        for owner, start in ((longs, keys), (obj, values)):
            yield owner, 'size', start + 'return m.size;'
            yield owner, 'hashCode()', start + 'return m.hashCode();'
        yield longs, 'get(long)', keys + f'return m.get({number}L)=="high" && m.get(1L)=="low" ? 1 : 0;'
        yield longs, 'findKey(java.lang.Object,boolean,long)', keys + 'return m.findKey("high",false,0L);'
        yield longs, 'remove(long)', keys + f'm.remove({number}L); return m.containsKey(1L) ? m.size : -1;'
        yield longs, 'containsKey(long)', keys + f'return m.containsKey({number}L) ? 1 : 0;'
        yield obj, 'get(java.lang.Object,long)', values + 'return m.get("high",0L);'
        yield obj, 'remove(java.lang.Object,long)', values + 'return m.remove("high",0L);'
        yield obj, 'putMissing(java.lang.Object,long,long)', values + 'return m.putMissing("high",42L,0L);'
        yield obj, 'findKey(long)', values + f'return m.findKey({number}L)=="high" ? 1 : 0;'
        yield obj, 'containsValue(long)', values + f'return m.containsValue({number}L) ? 1 : 0;'
        step = -1 if number > 0 else 1
        yield obj, 'getAndIncrement(java.lang.Object,long,long)', values + f'm.getAndIncrement("high",0L,{step}L); return m.get("high",0L);'
        for owner, start, view, group in ((obj, values, 'values', 'Values'), (longs, keys, 'keys', 'Keys')):
            yield owner+'$'+group, 'toArray()', start + f'var a=m.{view}().toArray(); a.sort(); return a.get({1 if number>0 else 0});'
            yield owner+'$'+group, 'toArray(com.badlogic.gdx.utils.LongArray)', start + (
                f'var a=new LongArray(); a.add(5L); m.{view}().toArray(a); return a.contains({number}L) ? a.size : -1;')


def cases():
    for index,(owner,signature,_) in enumerate(fixtures()):
        yield owner,signature,f'collectionCase{index}()'


def helpers(language):
    output=[]
    for index,(_,_,body) in enumerate(fixtures()):
        if language=='java':output.append(f'static double collectionCase{index}() {{ {body} }}')
        else:
            body=re.sub(r'new (\w+)<[^>]+>\(',r'new \1(',body)
            body=re.sub(r'\bvar\b','let',body)
            body=re.sub(r'\bdouble\b','let',body)
            body=re.sub(r'(?<=\d)[fL]\b','',body)
            body=body.replace('(int)', '').replace('catch(Exception e)','catch(e)').replace('new Array(', 'new GdxArray(')
            output.append(f'function collectionCase{index}(): any {{ {body} }}')
    return '\n'.join(output)+'\n'
