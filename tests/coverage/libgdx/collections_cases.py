"""Stateful maps and their live entries/iterators, measured against libGDX."""
import re

MAPS = [('ObjectMap','String,String','java.lang.Object','java.lang.Object'),
        ('ObjectIntMap','String','java.lang.Object','int'),
        ('ObjectFloatMap','String','java.lang.Object','float'),
        ('IntMap','String','int','java.lang.Object'),
        ('IntIntMap','','int','int'),('IntFloatMap','','int','float')]
PACKAGE = 'com.badlogic.gdx.utils.'


def fixtures():
    for name, generic, keytype, valtype in MAPS:
        owner=PACKAGE+name
        typ=name+('<'+generic+'>' if generic else '')
        numeric=valtype!='java.lang.Object'
        key='"one"' if keytype!='int' else '0'
        other='"two"' if keytype!='int' else '-7'
        missing='"missing"' if keytype!='int' else '42'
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
            sig=f'findKey({valtype}'+(',int)' if numeric and keytype=='int' else ')' if numeric else ',boolean,int)' if keytype=='int' else ',boolean)')
            arg=v+(',42' if numeric and keytype=='int' else '' if numeric else ',false,42' if keytype=='int' else ',false')
            yield owner,sig,base+(f'return m.findKey({arg});' if keytype=='int' else f'return m.findKey({arg})=="one" ? 1 : m.findKey({arg})==null ? 2 : 3;')
        if valtype=='float':
            for v,epsilon in [('1.3f','0.1f'),('1.5f','0.1f'),('1.25f','-0.1f')]:
                yield owner,'containsValue(float,float)',base+f'return m.containsValue({v},{epsilon}) ? 1 : 0;'
                signature='findKey(float,float,int)' if keytype=='int' else 'findKey(float,float)'
                call=f'm.findKey({v},{epsilon}'+(',42)' if keytype=='int' else ')')
                yield owner,signature,base+(f'return {call};' if keytype=='int' else f'return {call}=="one" ? 1 : {call}==null ? 2 : 3;')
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
            check='it.hasNext' if method=='keys' and keytype=='int' else 'it.hasNext()'
            yield owner,method+'()',base+f'var it=m.{method}(); double count=0; while({check}) {{ it.next(); count++; }} return count;'
        for group,method in [('Entries','entries'),('Keys','keys'),('Values','values')]:
            nested=owner+'$'+group
            intkeys=group=='Keys' and keytype=='int'
            if not intkeys:
                yield nested,'hasNext()',base+f'var it=m.{method}(); it.next(); it.next(); return it.hasNext()?1:0;'
            yield nested,'next()',base+f'var it=m.{method}(); it.next(); it.next(); try {{ it.next(); return -1; }} catch(Exception e) {{ return m.size; }}'
            if not intkeys: yield nested,'iterator()',base+f'var it=m.{method}(); return it.iterator()==it ? 1:0;'
            if not intkeys: yield nested,'hasNext()',base+f'var first=m.{method}(); var second=m.{method}(); try {{ first.hasNext(); return -1; }} catch(Exception e) {{ return second.hasNext()?7:0; }}'
            if group!='Entries':
                yield nested,'toArray()',base+f'var it=m.{method}(); it.next(); var result=it.toArray(); return result.size;'
                target='IntArray' if group=='Keys' and keytype=='int' or group=='Values' and valtype=='int' else 'FloatArray' if group=='Values' and valtype=='float' else 'Array'
                params='<String>' if target=='Array' else ''
                if not (name=='IntMap' and group=='Values'): yield nested,f'toArray({PACKAGE+target})',base+f'var it=m.{method}(); var target=new {target}{params}(); return it.toArray(target)==target ? target.size : -1;'
            # remove() is inherited from a non-public helper and has no row here.
        for field in ['key','value']:
            yield owner+'$Entry',field,base+f'var it=m.entries(); var e=it.next(); return '+('m.containsKey(e.key)' if field=='key' else 'm.containsValue(e.value'+(')' if numeric else ',true)'))+' ? 1:0;'
        if keytype=='java.lang.Object':
            # Equal independent mutable value objects must address one map slot.
            t=name+('<GridPoint2,String>' if name=='ObjectMap' else '<GridPoint2>')
            ret='m.get(new GridPoint2(2,3),-4)' if numeric else '(m.get(new GridPoint2(2,3))=="three" ? 3:-1)'
            put='3' if numeric else '"three"'
            yield owner,f'containsKey({keytype})',f'var m=new {t}(); m.put(new GridPoint2(2,3),{put}); return m.containsKey(new GridPoint2(2,3)) ? {ret} : -1;'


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
            body=re.sub(r'(?<=\d)f\b','',body)
            body=body.replace('(int)', '').replace('catch(Exception e)','catch(e)').replace('new Array(', 'new GdxArray(')
            output.append(f'function collectionCase{index}(): any {{ {body} }}')
    return '\n'.join(output)+'\n'
