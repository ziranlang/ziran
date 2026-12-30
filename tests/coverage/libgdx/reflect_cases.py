"""What a program can ask about a class by its token or its name, constructors without parameters, and arrays."""
import re
import member_cases
from pathlib import Path

from skin_file_cases import ts
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
U = 'com.badlogic.gdx.utils.'
CLASS, MAKER, ARRAY = (U+'reflect.'+n for n in ('ClassReflection', 'Constructor', 'ArrayReflection'))
C, O = 'java.lang.Class', 'java.lang.Object'
CLASSES = 'Vector2 Color Intersector Disposable AbstractInput Camera ApplicationType Null Array Batch ArrayReflection'.split()
NAMED = ('com.badlogic.gdx.math.Vector2', 'com.badlogic.gdx.Application$ApplicationType', 'com.badlogic.gdx.utils.Null', 'com.badlogic.gdx.utils.Disposable', '[I', '[[F', '[Z', '[Ljava.lang.String;', '[[Lcom.badlogic.gdx.math.Vector2;',
         'java.lang.String', 'java.lang.Object', 'java.lang.Integer', 'int', 'no.such.Type', '', '[', '[Lno.Type;', '[Q', 'com.badlogic.gdx.math.vector2')
BEGIN, END = 'var g=new ReflectTrace(); ', ' return g.log;'
KINDS = tuple(f'{name}({C})' for name in 'isArray isPrimitive isAnnotation isInterface isAbstract getComponentType'.split())


def fixtures():
    yield from member_cases.fixtures()
    for i in range(len(CLASSES)):
        for member in KINDS:
            yield CLASS, member, BEGIN+f'g.kinds(g.type({i}));'+END
    for name in NAMED:
        body = BEGIN+f'g.named("{name}");'+END
        for member in ('forName(java.lang.String)', *KINDS):
            yield CLASS, member, body
    for i in range(len(CLASSES)):
        # The private constructor of Intersector is not recorded on ZX.
        for declared in ('false',) if CLASSES[i] == 'Intersector' else ('false', 'true'):
            body = BEGIN+f'g.maker({i},{declared});'+END
            yield CLASS, ('getDeclaredConstructor' if declared == 'true' else 'getConstructor')+f'({C},{C}[])', body
            if i in (0, 1, 5, 8):
                for member in ('getDeclaringClass()', 'getParameterTypes()', 'isAccessible()', 'setAccessible(boolean)', f'newInstance({O}[])'):
                    yield MAKER, member, body
    for kind in ('[I', '[F', '[Z', '[J', '[Ljava.lang.String;', '[Lcom.badlogic.gdx.math.Vector2;', '[[I'):
        for size in (0, 3):
            body = BEGIN+f'g.elements("{kind}",{size});'+END
            for member in (f'newInstance({C},int)', f'getLength({O})', f'get({O},int)', f'set({O},int,{O})'):
                yield ARRAY, member, body
    for way, member in enumerate((f'newInstance({C},int)', f'newInstance({C},int)', f'getLength({O})', f'getLength({O})', f'get({O},int)', f'get({O},int)', f'set({O},int,{O})', f'set({O},int,{O})')):
        yield ARRAY, member, BEGIN+f'g.wrong({way});'+END
    yield CLASS, '<init>()', BEGIN+'g.made(0);'+END
    yield ARRAY, '<init>()', BEGIN+'g.made(1);'+END


TYPES = MAKER, ARRAY, U+'Null', *(U+'reflect.'+n for n in member_cases.TYPES)


def type_checks():
    for i, owner in enumerate(TYPES):
        yield owner, TYPE, f'new ReflectTrace().family({i})'


def cases():
    yield from type_checks()
    seen = {}
    for owner, member, body in fixtures():
        yield owner, member, f'reflectionCase{seen.setdefault(body, len(seen))}()'


def helpers(language):
    for i, body in enumerate(dict.fromkeys(body for _, _, body in fixtures())):
        yield f'static Object reflectionCase{i}() {{ {body} }}\n' if language == 'java' else f'function reflectionCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import java.lang.annotation.Documented;
import com.badlogic.gdx.*;
import com.badlogic.gdx.Application.ApplicationType;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.Batch;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.reflect.*;
public class ReflectTrace {
    public String log = "";
    private static final Class[] TYPES = {%CLASSES%};
    public Class type(int i) { return TYPES[i]; }
    public void kinds(Class c) { log += ClassReflection.getSimpleName(c) + ClassReflection.isArray(c) + ClassReflection.isPrimitive(c) + ClassReflection.isAnnotation(c) + ClassReflection.isInterface(c) + ClassReflection.isAbstract(c) + ClassReflection.isEnum(c) + (ClassReflection.getComponentType(c) == null) + ";"; }
    private void fail(Throwable e) { log += "!" + e.getClass().getSimpleName() + (e instanceof ReflectionException ? e.getMessage() + "/" + e.getCause().getClass().getSimpleName() : "") + ";"; }
    public void named(String name) { try { Class c = ClassReflection.forName(name); for (; c != null; c = ClassReflection.getComponentType(c)) kinds(c); log += ClassReflection.forName(name) == ClassReflection.forName(name); } catch (Exception e) { fail(e); } }
    public void maker(int i, boolean declared) {
        Class c = TYPES[i];
        try {
            Constructor m = declared ? ClassReflection.getDeclaredConstructor(c) : ClassReflection.getConstructor(c); log += ClassReflection.getSimpleName(m.getDeclaringClass()) + (m.getDeclaringClass() == c) + m.getParameterTypes().length + m.isAccessible(); m.setAccessible(true); log += m.isAccessible();
            Object a = m.newInstance(), b = m.newInstance(); log += ClassReflection.isInstance(c, a) + "" + (a == b) + ";"; m.newInstance(3);
        } catch (Exception e) { fail(e); }
    }
    public void elements(String name, int size) {
        try { Class c = ClassReflection.getComponentType(ClassReflection.forName(name)); Object a = ArrayReflection.newInstance(c, size), one = size == 0 ? null : ArrayReflection.get(a, 1); log += ArrayReflection.getLength(a) + (one == null ? "null" : one instanceof Float ? "" + ((Float)one).intValue() : one.toString()); if (size > 0) { ArrayReflection.set(a, 2, name.equals("[Z") ? (Object)true : name.equals("[I") ? (Object)7 : name.equals("[F") ? (Object)2.5f : name.equals("[J") ? (Object)9L : name.startsWith("[Ljava") ? "s" : null); log += ArrayReflection.get(a, 2) + "" + ArrayReflection.get(a, 0); } } catch (Exception e) { fail(e); }
    }
    public void wrong(int way) {
        int[] a = {4, 5};
        try {
            if (way == 0) ArrayReflection.newInstance(Vector2.class, -1); if (way == 1) ArrayReflection.newInstance(null, 1); if (way == 2) ArrayReflection.getLength("text"); if (way == 3) ArrayReflection.getLength(null);
            if (way == 4) { log += ArrayReflection.get(a, 1); ArrayReflection.get(a, 2); } if (way == 5) ArrayReflection.get(a, -1); if (way == 6) ArrayReflection.set(a, 2, 1); if (way == 7) { ArrayReflection.set(a, 0, 9); log += a[0]; ArrayReflection.set(null, 0, 1); }
        } catch (Exception e) { fail(e); }
    }
    public void made(int way) { Object o = way == 0 ? new ClassReflection() : new ArrayReflection(); log += ClassReflection.isInstance(way == 0 ? ClassReflection.class : ArrayReflection.class, o) + "" + ClassReflection.isInstance(way == 1 ? ClassReflection.class : ArrayReflection.class, o); }
    public String family(int i) { return new Class[] {Constructor.class, ArrayReflection.class, Null.class, Field.class, Method.class, Annotation.class}[i].getSimpleName(); }
}
"""

TS = r'''
import {AbstractInput} from "%M%devices.c";
import {ApplicationType, ArrayReflection, Batch, ClassReflection, Constructor, Null, Field, Method, Annotation} from "%M%contracts.c";
import {Disposable,JsonReader} from "%M%records.c";
import {Array as GdxArray} from "%M%collections.c";
import {Color} from "%M%color.c";
import {Vector2} from "%M%gdx.c";
import {Camera} from "%M%vector3.c";
import {Json} from "%M%json.c";
import {Shape2D} from "%M%gdx.c";
import {GridPoint2,GridPoint3,Intersector} from "%M%geometry.c";
const TYPES:any[]=[%CLASSES%];
export class ReflectTrace {
    log="";
    type(i:number):any { return TYPES[i]; }
    kinds(c:any):void { this.log+=ClassReflection.getSimpleName(c)+ClassReflection.isArray(c)+ClassReflection.isPrimitive(c)+ClassReflection.isAnnotation(c)+ClassReflection.isInterface(c)+ClassReflection.isAbstract(c)+ClassReflection.isEnum(c)+(ClassReflection.getComponentType(c)===null)+";"; }
    fail(e:any):void { this.log+="!"+e.name+(e.name==="ReflectionException" ? e.message+"/"+e.cause.name : "")+";"; }
    named(name:string):void { try { for(let c=ClassReflection.forName(name);c!==null;c=ClassReflection.getComponentType(c)) this.kinds(c); this.log+=ClassReflection.forName(name)===ClassReflection.forName(name); } catch(e:any) { this.fail(e); } }
    maker(i:number,declared:boolean):void {
        const c=TYPES[i];
        try {
            const m:any=declared ? ClassReflection.getDeclaredConstructor(c) : ClassReflection.getConstructor(c); this.log+=ClassReflection.getSimpleName(m.getDeclaringClass())+(m.getDeclaringClass()===c)+m.getParameterTypes().length+m.isAccessible(); m.setAccessible(true); this.log+=m.isAccessible();
            const a=m.newInstance(), b=m.newInstance(); this.log+=ClassReflection.isInstance(c,a)+""+(a===b)+";"; m.newInstance(3);
        } catch(e:any) { this.fail(e); }
    }
    elements(name:string,size:number):void {
        try { const c=ClassReflection.getComponentType(ClassReflection.forName(name)), a=ArrayReflection.newInstance(c,size), one:any=size===0 ? null : ArrayReflection.get(a,1); this.log+=ArrayReflection.getLength(a)+(one===null ? "null" : one.toString()); if(size>0) { ArrayReflection.set(a,2,name==="[Z" ? true : name==="[I" ? 7 : name==="[F" ? 2.5 : name==="[J" ? 9 : name.startsWith("[Ljava") ? "s" : null); this.log+=ArrayReflection.get(a,2)+(name==="[F" ? "0.0" : ""+ArrayReflection.get(a,0)); } } catch(e:any) { this.fail(e); }
    }
    wrong(way:number):void {
        const a=[4,5];
        try {
            if(way===0) ArrayReflection.newInstance(Vector2,-1); if(way===1) ArrayReflection.newInstance(null,1); if(way===2) ArrayReflection.getLength("text"); if(way===3) ArrayReflection.getLength(null);
            if(way===4) { this.log+=ArrayReflection.get(a,1); ArrayReflection.get(a,2); } if(way===5) ArrayReflection.get(a,-1); if(way===6) ArrayReflection.set(a,2,1); if(way===7) { ArrayReflection.set(a,0,9); this.log+=a[0]; ArrayReflection.set(null,0,1); }
        } catch(e:any) { this.fail(e); }
    }
    made(way:number):void { const o:any=way===0 ? new ClassReflection() : new ArrayReflection(); this.log+=ClassReflection.isInstance(way===0 ? ClassReflection : ArrayReflection,o)+""+ClassReflection.isInstance(way===1 ? ClassReflection : ArrayReflection,o); }
    family(i:number):string { return ClassReflection.getSimpleName(([Constructor,ArrayReflection,Null,Field,Method,Annotation] as any[])[i]); }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/ReflectTrace.java').write_text(JAVA.replace('public String log', ''.join(member_cases.members(True))+'public String log').replace('%CLASSES%', ', '.join(n+'.class' for n in CLASSES)))
    (directory/'reflect-trace.ts').write_text(TS.replace('    log="";', ''.join(member_cases.members(False))+'    log="";').replace('%M%', f'{ROOT}/modules/gdx/').replace('%CLASSES%', ','.join('GdxArray' if n == 'Array' else n for n in CLASSES)))
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ReflectTrace reflect-trace.ts\n')
    return 'import probes.ReflectTrace;\n', 'import {ReflectTrace} from "./reflect-trace.ts";\n'
