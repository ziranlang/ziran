"""Min and max heaps, reprioritization, removal direction and index updates."""
import re

OWNER='com.badlogic.gdx.utils.BinaryHeap'
NODE=OWNER+'$Node'
IMPORTS=[(OWNER,'arrays.c')]
NODES='var a=HeapNodes.create(5); var b=HeapNodes.create(2); var c=HeapNodes.create(8); var d=HeapNodes.create(3); '
ADD='q.add(a); q.add(b); q.add(c); q.add(d); '


def fixtures():
    for val in ('-5.25f','0','0.00001f','3.75f','90'):
        for call in ('getValue()', 'toString()'):
            yield NODE,'<init>(float)',f'return HeapNodes.create({val}).{call};'
            yield NODE,call,f'return HeapNodes.create({val}).{call};'
    for args in ('','1,false','2,true','4,false','8,true'):
        new=f'var q=new BinaryHeap({args}); '
        signature='<init>(int,boolean)' if args else '<init>()'
        start=new+NODES+ADD
        for result in ('size','isEmpty()','notEmpty()','toString()','hashCode()'):
            yield OWNER,signature,new+'return q.'+result+';'
            yield OWNER,result,start+'return q.'+result+';'
            yield OWNER,'clear()',start+'q.clear(); return q.'+result+';'
        yield OWNER,'peek()',new+'try { q.peek(); } catch (Exception e) { return e.getMessage(); } return "accepted";'
        yield OWNER,'peek()',start+'return q.peek().getValue();'
        yield OWNER,'add('+NODE+')',new+NODES+'return q.add(a)==a ? 1 : 0;'
        yield OWNER,'add('+NODE+')',start+'return q.toString();'
        for field in ('e.getValue()','q.size','q.toString()','q.peek().getValue()'):
            yield OWNER,f'add({NODE},float)',start+'var e=q.add(HeapNodes.create(2),-13); return '+field+';'
        for item in 'abcd':
            for identity in ('true','false'):
                yield OWNER,f'contains({NODE},boolean)',start+f'return q.contains({item},{identity});'
            yield OWNER,f'remove({NODE})',start+f'return q.remove({item})=={item} ? 1 : 0;'
            yield OWNER,f'remove({NODE})',start+f'q.remove({item}); return q.toString();'
            for value in ('-1','3','10'):
                for result in ('q.toString()',item+'.getValue()'):
                    yield OWNER,f'setValue({NODE},float)',start+f'q.setValue({item},{value}); return '+result+';'
        yield OWNER,f'contains({NODE},boolean)',start+'return q.contains(HeapNodes.create(5),true);'
        yield OWNER,f'contains({NODE},boolean)',start+'try { q.contains(null,false); } catch (Exception e) { return e.getMessage(); } return "accepted";'
        for i in range(4):
            yield OWNER,'pop()',start+'q.pop(); '*i+'return q.pop().getValue();'
        yield OWNER,'pop()',start+'q.pop(); q.pop(); q.pop(); q.pop(); return q.size;'
        for value in ('5','6'):
            other='var r=new BinaryHeap('+args+'); r.add(HeapNodes.create('+value+')); r.add(HeapNodes.create(2)); r.add(HeapNodes.create(8)); r.add(HeapNodes.create(3)); '
            yield OWNER,'equals(java.lang.Object)',start+other+'return q.equals(r);'
        yield OWNER,'equals(java.lang.Object)',start+'return q.equals(null);'
        yield OWNER,'toString()',start+'q.setValue(b,9); q.remove(d); q.setValue(a,3); q.add(d); return q.toString();'
        yield OWNER,'size',start+'q.remove(c); q.pop(); return q.size;'


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'heapCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object heapCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('catch (Exception e)','catch (e)').replace('e.getMessage()','(e as Error).message')
            body=body.replace('HeapNodes.create(', 'new HeapNode(')
            body=re.sub(r'(?<=\d)f\b','',body)
            yield f'function heapCase{i}() {{ {body} }}\n'


def java_import(directory):
    # Node is already used by the model hierarchy in the shared client.
    path=directory/'probes/HeapNodes.java'
    path.parent.mkdir(exist_ok=True)
    path.write_text('''package probes;
import com.badlogic.gdx.utils.BinaryHeap.Node;
public final class HeapNodes {
    public static Node create(float priority) { return new Node(priority); }
}
''')
    return 'import probes.HeapNodes;\n'
