"""Scene2D Selection mutation, live order, last selection and notifications."""
S = 'com.badlogic.gdx.scenes.scene2d.'
OWNER = S+'utils.Selection'
ARRAY = 'com.badlogic.gdx.utils.Array'
IMPORTS = [(OWNER,'scene.c'),(S+'Actor','scene.c'),(S+'Event','scene.c'),(ARRAY,'collections.c')]
EMPTY = 'var s = new Selection<String>(); '
START = EMPTY+'s.add("a"); s.add("b"); '
VALUES = 'var v = new Array<String>(); v.add("b"); v.add("x"); v.add("b"); '


def fixtures():
    for name in ('Toggle','Multiple','Required','ProgrammaticChangeEvents','Disabled'):
        getter = ('is' if name=='Disabled' else 'get')+name+'()'
        yield OWNER,'<init>()',EMPTY+'return s.'+getter+';'
        for value in ('true','false'):
            setup=START+f's.set{name}({value}); '
            yield OWNER,getter,setup+'return s.'+getter+';'
            yield OWNER,'set'+name+'(boolean)',setup+'return s.'+getter+';'
    for setup in (EMPTY,START,START+'s.remove("b"); ',START+'s.clear(); '):
        for method in ('first()', 'getLastSelected()', 'hasItems()', 'isEmpty()', 'notEmpty()', 'size()', 'toString()'):
            yield OWNER,method,setup+'return s.'+method+';'
        for item in ('null','"a"','"missing"'):
            yield OWNER,'contains(java.lang.Object)',setup+'return s.contains('+item+');'
        for op in ('add','set','remove'):
            sig = op+'(java.lang.Object)'
            for item in ('a','c'):
                for result in ('toString()', 'getLastSelected()'):
                    yield OWNER,sig,setup+f's.{op}("{item}"); return s.{result};'
            yield OWNER,sig,setup+f'try {{ s.{op}(null); }} catch (Exception e) {{ return e.getMessage(); }} return "accepted";'
        for op in ('addAll','setAll','removeAll'):
            for result in ('toString()', 'getLastSelected()', 'size()'):
                yield OWNER,op+'('+ARRAY+')',setup+VALUES+f's.{op}(v); return s.{result};'
        yield OWNER,'clear()',setup+'s.clear(); return s.getLastSelected();'
        yield OWNER,'toArray()',setup+'return s.toArray().toString();'
        yield OWNER,'toArray('+ARRAY+')',setup+VALUES+'s.toArray(v); return v.toString();'
    yield OWNER,'items()',START+'var live=s.items(); s.add("c"); return live.size;'
    yield OWNER,'items()',START+'s.items().remove("a"); return s.first();'
    yield OWNER,'iterator()',START+'var i=s.iterator(); i.next(); i.remove(); return s.toString();'
    yield OWNER,'iterator()',START+'var i=s.iterator(); i.next(); return i.next();'
    for multiple in ('true','false'):
        for required in ('true','false'):
            for disabled in ('true','false'):
                for value in ('a','b'):
                    setup=EMPTY+f's.set("a"); s.setToggle(true); s.setMultiple({multiple}); s.setRequired({required}); s.setDisabled({disabled}); s.choose("{value}"); '
                    for result in ('toString()', 'getLastSelected()'):
                        yield OWNER,'choose(java.lang.Object)',setup+'return s.'+result+';'
    yield OWNER,'fireChangeEvent()',START+'return s.fireChangeEvent();'
    event=START+'var a=new Actor(); a.addListener(e -> { e.cancel(); return true; }); s.setActor(a); '
    yield OWNER,'setActor('+S+'Actor)',event+'s.clear(); return s.toString();'
    yield OWNER,'fireChangeEvent()',event+'return s.fireChangeEvent();'
    yield OWNER,'setActor('+S+'Actor)',event+'s.setActor(null); s.clear(); return s.isEmpty();'
    yield OWNER,'choose(java.lang.Object)',event+'s.setToggle(true); s.choose("c"); return s.getLastSelected();'
    for op in ('clear()', 'set("c")','remove("a")','add("c")','removeAll(v)','addAll(v)','setAll(v)','choose("c")'):
        for enabled in ('true','false'):
            yield OWNER,'setProgrammaticChangeEvents(boolean)',event+VALUES+f's.setToggle(true); s.setProgrammaticChangeEvents({enabled}); s.{op}; return s.toString();'


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'selectionCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            body=body.replace('e -> { e.cancel(); return true; }','new CancelChanges()')
            yield f'static Object selectionCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('catch (Exception e)','catch (e)').replace('e.getMessage()','(e as Error).message')
            body=body.replace('e -> { e.cancel(); return true; }','{handle: (e: Event) => { e.cancel(); return true; }}')
            body=body.replace('new Array<','new GdxArray<').replace('<String>','<string>')
            yield f'function selectionCase{i}() {{ {body} }}\n'


def java_import(directory):
    path=directory/'probes/CancelChanges.java'
    path.parent.mkdir(exist_ok=True)
    path.write_text('''package probes;
import com.badlogic.gdx.scenes.scene2d.Event;
import com.badlogic.gdx.scenes.scene2d.InputListener;
public class CancelChanges extends InputListener {
    public boolean handle(Event e) { e.cancel(); return true; }
}
''')
    return 'import probes.CancelChanges;\n'
