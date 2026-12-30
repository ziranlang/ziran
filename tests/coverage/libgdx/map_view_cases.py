"""The iterator classes inside each map, made on their own: Entries, Keys, Values, Entry."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
UTIL = 'com.badlogic.gdx.utils.'
# Class, key type and value type.
MAPS = {'IntFloatMap': ('int', 'float'), 'IntIntMap': ('int', 'int'), 'IntMap': ('int', 'String'), 'LongMap': ('long', 'String'), 'ObjectFloatMap': ('String', 'float'), 'ObjectIntMap': ('String', 'int'), 'ObjectLongMap': ('String', 'long'), 'ObjectMap': ('String', 'String')}
VIEWS = ('Entries', 'Keys', 'Values')
STEPS = ('all', 'remove', 'reset', 'twice', 'end', 'removed', 'fresh', 'none')


def cases():
    yield from type_checks()
    for i, name in enumerate(MAPS):
        for k, view in enumerate(VIEWS):
            for step in range(len(STEPS)):
                for size in (0, 1, 3):
                    yield f'{UTIL}{name}${view}', f'<init>({UTIL}{name})', f'MapViewProbe.walk({i},{k},{size},{step})'
        yield f'{UTIL}{name}$Entry', '<init>()', f'MapViewProbe.entry({i})'
    yield UTIL + 'IntFloatMap$Entries', 'remove()', 'MapViewProbe.walk(0,0,3,1)'
    yield UTIL + 'IntFloatMap$Entries', 'remove()', 'MapViewProbe.walk(0,0,3,5)'


def type_checks():
    for i, name in enumerate(MAPS):
        for k, view in enumerate((*VIEWS, 'Entry')):
            yield f'{UTIL}{name}${view}', '@type', f'MapViewProbe.type({i},{k})'


def helpers(language):
    return ()


JAVA = r'''package probes;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.reflect.ClassReflection;
import java.lang.reflect.*;
import java.util.*;
@SuppressWarnings({"rawtypes", "unchecked"})
public class MapViewProbe {
    static final Class[][] TYPES = {@TYPES@};
    static Object[] made;
    static Object map(int which, int size) {
        switch (which) {
@MAKE@        }
        return null;
    }
    static Object view(int which, int kind, Object map) {
        switch (which * 3 + kind) {
@VIEWS@        }
        return null;
    }
    static Object entry(int which, boolean raw) { switch (which) { @ENTRY@ } return null; }
    static Object call(Object on, String name) {
        try { Method method = on.getClass().getMethod(name); method.setAccessible(true); return method.invoke(on); }
        catch (InvocationTargetException e) { throw (RuntimeException)e.getCause(); }
        catch (ReflectiveOperationException e) { throw new IllegalArgumentException(e); }
    }
    static boolean more(Object view) {
        try { var flag = view.getClass().getField("hasNext"); flag.setAccessible(true); return flag.getBoolean(view); }
        catch (ReflectiveOperationException e) { return (Boolean)call(view, "hasNext"); }
    }
    // A hash map has no order, so the text is sorted.
    static String rest(Object view) {
        List<String> all = new ArrayList<>();
        while (more(view)) all.add(call(view, "next").toString());
        java.util.Collections.sort(all); return all.toString();
    }
    static int size(Object map) { try { return map.getClass().getField("size").getInt(map); } catch (ReflectiveOperationException e) { return -1; } }
    public static String walk(int which, int kind, int count, int step) {
        try {
            Object map = map(which, count), view = view(which, kind, step == 7 ? null : map);
            if (step == 1) { while (more(view)) { call(view, "next"); call(view, "remove"); } return size(map) + rest(view); }
            if (step == 2) { String first = rest(view); call(view, "reset"); return first + rest(view); }
            if (step == 3) { Object other = view(which, kind, map); return rest(view) + rest(other); }
            if (step == 4) { rest(view); call(view, "next"); }
            if (step == 5) { call(view, "remove"); }
            if (step == 6) { Object a = call(map, @NAMES@[kind]), b = call(map, @NAMES@[kind]); return (a != view) + "" + (b != view) + rest(view); }
            return rest(view);
        } catch (Exception e) { return "!" + e.getClass().getSimpleName(); }
    }
    public static String entry(int which) { return entry(which, true).toString(); }
    public static String type(int which, int kind) {
        if (made == null) {
            made = new Object[33];
            for (int i = 0; i < 8; i++) { for (int k = 0; k < 3; k++) made[i * 4 + k] = view(i, k, map(i, 1)); made[i * 4 + 3] = entry(i, true); }
            made[32] = ((ObjectMap)map(7, 1)).entries().next();
        }
        Class type = TYPES[which][kind];
        String text = ClassReflection.getSimpleName(type) + ClassReflection.isMemberClass(type) + ClassReflection.isStaticClass(type) + ":";
        for (int i = 0; i < 33; i++) if (ClassReflection.isInstance(type, made[i])) text += i + ",";
        return text;
    }
}
'''

TS = r'''
const MAPS:any[]=[@MAPS@];
const LETTERS=["one","two","three"];
const VIEWS=["Entries","Keys","Values","Entry"];
let made:any[]=[];
function build(which:number,size:number):any {
    const map=new MAPS[which](), words=which>3, texts=which===2||which===3||which===7;
    for(let i=0;i<size;i++) map.put(words ? LETTERS[i] : i*7, texts ? "v"+i : i+1, 0);
    return map;
}
function view(which:number,kind:number,map:any):any { return new MAPS[which][VIEWS[kind]](map); }
function more(cursor:any):boolean { return typeof cursor.hasNext==="boolean" ? cursor.hasNext : cursor.hasNext(); }
function text(which:number,kind:number,value:any):string {
    if(kind===0) return value.toString();
    return (which===0||which===4)&&kind===2 ? value+".0" : ""+value;
}
function rest(which:number,kind:number,cursor:any):string {
    const all:string[]=[];
    while(more(cursor)) all.push(text(which,kind,cursor.next()));
    all.sort(); return "["+all.join(", ")+"]";
}
export class MapViewProbe {
    static walk(which:number,kind:number,count:number,step:number):string {
        try {
            const map=build(which,count), cursor=view(which,kind,step===7 ? null : map);
            if(step===1) { while(more(cursor)) { cursor.next(); cursor.remove(); } return map.size+rest(which,kind,cursor); }
            if(step===2) { const first=rest(which,kind,cursor); cursor.reset(); return first+rest(which,kind,cursor); }
            if(step===3) { const other=view(which,kind,map); return rest(which,kind,cursor)+rest(which,kind,other); }
            if(step===4) { rest(which,kind,cursor); cursor.next(); }
            if(step===5) cursor.remove();
            if(step===6) { const name=["entries","keys","values"][kind], a=map[name](), b=map[name](); return ""+(a!==cursor)+(b!==cursor)+rest(which,kind,cursor); }
            return rest(which,kind,cursor);
        } catch(e:any) { return "!"+e.name; }
    }
    static entry(which:number):string { return new MAPS[which].Entry().toString(); }
    static type(which:number,kind:number):string {
        if(made.length===0) {
            for(let i=0;i<8;i++) { for(let k=0;k<3;k++) made.push(view(i,k,build(i,1))); made.push(new MAPS[i].Entry()); }
            made.push(build(7,1).entries().next());
        }
        const type=MAPS[which][VIEWS[kind]];
        let out=ClassReflection.getSimpleName(type)+ClassReflection.isMemberClass(type)+ClassReflection.isStaticClass(type)+":";
        for(let i=0;i<33;i++) if(ClassReflection.isInstance(type,made[i])) out+=i+",";
        return out;
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    make = views = entry = ''
    for i, (name, (key, value)) in enumerate(MAPS.items()):
        k = '(new String[] {"one", "two", "three"})[i]' if key == 'String' else f'({key})(i * 7)'
        v = '"v" + i' if value == 'String' else f'({value})(i + 1)'
        make += f'            case {i}: {{ {name} map = new {name}(); for (int i = 0; i < size; i++) map.put({k}, {v}); return map; }}\n'
        for j, view in enumerate(VIEWS):
            views += f'            case {i * 3 + j}: return new {name}.{view}(({name})map);\n'
        entry += f'case {i}: return new {name}.Entry(); '
    java = JAVA.replace('@MAKE@', make).replace('@VIEWS@', views).replace('@ENTRY@', entry).replace('@NAMES@', '(new String[] {"entries", "keys", "values"})')
    java = java.replace('@TYPES@', ', '.join('{' + ', '.join(f'{name}.{view}.class' for view in (*VIEWS, 'Entry')) + '}' for name in MAPS))
    (directory/'fixture/MapViewProbe.java').write_text(java)
    module = f'{ROOT}/modules/gdx/'
    (directory/'mapviewprobe.ts').write_text(f'import {{{", ".join(MAPS)}}} from "{module}collections.c";\nimport {{ClassReflection}} from "{module}contracts.c";\n' + TS.replace('@MAPS@', ','.join(MAPS)))
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.MapViewProbe mapviewprobe.ts\n')
    return 'import probes.MapViewProbe;\n', 'import {MapViewProbe} from "./mapviewprobe.ts";\n'
