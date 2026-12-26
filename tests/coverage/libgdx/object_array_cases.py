"""Generic libGDX arrays: backing storage, ordering, equality and mutations."""
import re
OWNER='com.badlogic.gdx.utils.Array'


def fixtures():
    base='var a=new Array<Object>(true,2); a.add("one","two","one"); '
    observe='return a.size*100+(a.size>0 && a.get(0)=="one"?10:0)+(a.size>1 && a.get(1)=="two"?1:0);'
    rows=[('<init>()','var a=new Array<Object>(); return a.size*100+a.items.length;'),('<init>(int)','var a=new Array<Object>(3); return a.items.length;'),('<init>(boolean,int)','var a=new Array<Object>(false,3); a.add("one","two","three"); a.removeIndex(0); return a.ordered?0:(a.first()=="three"?1:0);'),('<init>(com.badlogic.gdx.utils.Array)',base+'var b=new Array<Object>(a); a.set(0,"changed"); return b.get(0)=="one"?1:0;'),('<init>(java.lang.Object[])','var source=new String[]{"one","two"}; var a=new Array<Object>(source); source[0]="changed"; return a.first()=="one"?a.size:0;'),('<init>(boolean,java.lang.Object[],int,int)','var a=new Array<Object>(false,new String[]{"zero","one","two"},1,2); '+observe),('with(java.lang.Object[])','var a=Array.with(new String[]{"one","two"}); '+observe),('items',base+'a.items[0]="changed"; return a.get(0)=="changed"?1:0;'),('size',base+'a.size=1; a.add("two"); '+observe),('ordered',base+'a.ordered=false; a.removeIndex(0); '+observe)]
    for n in range(1,5):rows.append(('add('+','.join(['java.lang.Object']*n)+')',base+'a.add('+','.join(['"four"']*n)+'); return a.size;'))
    for signature,args in [('com.badlogic.gdx.utils.Array','new Array<Object>(new String[]{"a","b"})'),('com.badlogic.gdx.utils.Array,int,int','new Array<Object>(new String[]{"a","b","c"}),1,2'),('java.lang.Object[]','new String[]{"a","b"}'),('java.lang.Object[],int,int','new String[]{"a","b","c"},1,2')]:
        rows.append(('addAll('+signature+')',base+'a.addAll('+args+'); return a.size;'))
    rows += [('get(int)',base+'return a.get(1);'),('set(int,java.lang.Object)',base+'a.set(1,"one"); '+observe),('insert(int,java.lang.Object)',base+'a.insert(1,"one"); '+observe),('insertRange(int,int)',base+'a.insertRange(1,2); '+observe),('swap(int,int)',base+'a.swap(0,1); '+observe),('clear()',base+'a.clear(); return a.items[0]==null?a.size:-1;'),('reverse()',base+'a.add("four"); a.reverse(); return a.get(0);'),('truncate(int)',base+'a.truncate(1); return a.size*10+(a.items[1]==null?1:0);'),('removeRange(int,int)',base+'a.removeRange(0,1); '+observe),('removeIndex(int)',base+'return a.removeIndex(0)+":"+a.size;'),('pop()',base+'return a.pop()+":"+a.size;'),('peek()',base+'return a.peek()+":"+a.size;'),('first()',base+'return a.first()+":"+a.size;'),('shrink()',base+'a.shrink(); return a.items.length;'),('ensureCapacity(int)',base+'var items=a.ensureCapacity(9); return items==a.items?items.length:-1;'),('setSize(int)',base+'var items=a.setSize(9); return items==a.items?a.size*100+items.length:-1;'),('toArray()',base+'Object[] items=a.toArray(); a.set(0,"changed"); return items[0]=="one"?items.length:-1;'),('hashCode()',base+'return a.hashCode();'),('sort()','var a=new Array<Object>(); a.add("c","a","b"); a.sort(); return ""+a.get(0)+a.get(1)+a.get(2);')]
    for method in ['contains','indexOf','lastIndexOf','removeValue']:
        for value in ['"one"','null','"missing"']:
            signature=method+'(java.lang.Object,boolean)'
            call=f'a.{method}({value},false)'
            rows.append((signature,base+'return '+(f'({call}?1:0)' if method in ['contains','removeValue'] else call)+';'))
    for method in ['isEmpty','notEmpty']:
        rows.append((method+'()',base+f'return a.{method}()?1:0;'))
        rows.append((method+'()',f'var a=new Array<Object>(); return a.{method}()?1:0;'))
    for method in ['equals','equalsIdentity']:
        for arg in ['new Array<Object>(a)','null','new Array<Object>()']:
            rows.append((method+'(java.lang.Object)',base+f'return a.{method}({arg})?1:0;'))
    for method in ['containsAll','containsAny','removeAll']:
        for arg in ['new Array<Object>(new String[]{"one"})','new Array<Object>(new String[]{"absent"})']:
            rows.append((method+'(com.badlogic.gdx.utils.Array,boolean)',base+f'return a.{method}({arg},false)?a.size:-1;'))
    rows += [('replaceFirst(java.lang.Object,boolean,java.lang.Object)',base+'return a.replaceFirst("one",false,"new")?a.indexOf("one",false):-1;'),('replaceAll(java.lang.Object,boolean,java.lang.Object)',base+'return a.replaceAll("one",false,"new")*10+a.indexOf("one",false);')]
    # Value equality differs from identity for separate portable mutable objects.
    for method in ['contains','indexOf','lastIndexOf','removeValue']:
        for identity in ['false','true']:
            call=f'a.{method}(new GridPoint2(2,3),{identity})'
            rows.append((method+'(java.lang.Object,boolean)','var a=new Array<GridPoint2>(); a.add(new GridPoint2(2,3)); return '+(f'({call}?1:0)' if method in ['contains','removeValue'] else call)+';'))
    for method,args in [('get','-1'),('set','9,"bad"'),('insert','-1,"bad"'),('removeIndex','9')]:
        signature=method+('(int,java.lang.Object)' if method in ['set','insert'] else '(int)')
        rows.append((signature,base+f'try {{ a.{method}({args}); return -1; }} catch(Exception e) {{ return a.size; }}'))
    rows.append(('get(int)', 'Array<String> words = new Array<String>(); words.add("typed"); return words.get(0);'))
    for sig,body in rows:yield OWNER,sig,body


def cases():
    for i,(o,s,_) in enumerate(fixtures()):yield o,s,f'objectArrayCase{i}()'


def helpers(language):
    output=[]
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':output.append(f'static Object objectArrayCase{i}() {{ {body} }}')
        else:
            body=body.replace('Array<String> words =', 'const words: GdxArray<string> =')
            body=re.sub(r'new String\[\]\{([^}]*)\}',r'[\1]',body)
            body=re.sub(r'new Array<[^>]+>\(', 'new GdxArray(',body)
            body=body.replace('Array.with(', 'GdxArray.with(').replace('Object[] items=', 'let items=').replace('var ','let ').replace('catch(Exception e)','catch(e)')
            output.append(f'function objectArrayCase{i}(): any {{ {body} }}')
    return '\n'.join(output)+'\n'
