"""Inspect and use reflected libGDX members on portable objects."""

U = 'com.badlogic.gdx.utils.'
R = U + 'reflect.'
C, S, O = 'java.lang.Class', 'java.lang.String', 'java.lang.Object'
CLASS = R + 'ClassReflection'
TYPES = ['Field', 'Method', 'Annotation']


def observations():
    for kind, sources in [('Field', [('GridPoint2', 'x'), ('GridPoint3', 'z'), ('GridPoint2', 'serialVersionUID'), ('Color', 'WHITE')]),
                          ('Method', [('GridPoint2', 'cpy'), ('Vector2', 'angle'), ('Disposable', 'dispose')])]:
        owner = R + kind
        for cls, name in sources:
            start = f'var m=ClassReflection.getDeclared{kind}({cls}.class,"{name}"); '
            yield CLASS, f'getDeclared{kind}({C},{S}' + (f',{C}[]' if kind == 'Method' else '') + ')', start+'return m.getName();'
            for call in ['getName', 'isAccessible', 'isDefaultAccess', 'isPublic', 'isPrivate', 'isProtected', 'isStatic', 'isFinal', *(['isSynthetic', 'isTransient', 'isVolatile'] if kind == 'Field' else ['isAbstract', 'isNative', 'isVarArgs'])]:
                yield owner, call+'()', start+f'return m.{call}();'
            yield owner, 'setAccessible(boolean)', start+'m.setAccessible(true); return m.isAccessible();'
            for call in ['getDeclaringClass', 'getType' if kind == 'Field' else 'getReturnType']:
                yield owner, call+'()', start+f'return ClassReflection.getSimpleName(m.{call}());'
            yield owner, 'getDeclaredAnnotations()', start+'return m.getDeclaredAnnotations().length;'
            yield owner, f'isAnnotationPresent({C})', start+'return m.isAnnotationPresent(Deprecated.class);'
            yield owner, f'getDeclaredAnnotation({C})', start+'return m.getDeclaredAnnotation(Deprecated.class)!=null;'
    for cls in ('GridPoint2','GridPoint3','Disposable','Shape2D'):
        for method in ('getFields','getDeclaredFields','getConstructors','getInterfaces','getDeclaredMethods'):
            yield CLASS, f'{method}({C})', f'return ClassReflection.{method}({cls}.class).length;'
    for cls in ('GridPoint2','GridPoint3','Disposable','Shape2D'):
        yield CLASS, f'getMethods({C})', f'return ClassReflection.getMethods({cls}.class).length;'
    field = 'var v=new GridPoint2(7,9); var f=ClassReflection.getField(GridPoint2.class,"x"); '
    yield CLASS, f'getField({C},{S})', field+'return f.getName();'
    yield R+'Field', f'get({O})', field+'return f.get(v);'
    yield R+'Field', f'set({O},{O})', field+'f.set(v,42); return v.x;'
    yield R+'Field', 'getElementType(int)', field+'return f.getElementType(0)==null;'
    call = 'var v=new GridPoint2(2,3); var m=ClassReflection.getMethod(GridPoint2.class,"add",GridPoint2.class); '
    yield CLASS, f'getMethod({C},{S},{C}[])', call+'return m.getName();'
    yield R+'Method', 'getParameterTypes()', call+'return ClassReflection.getSimpleName(m.getParameterTypes()[0]);'
    yield R+'Method', f'invoke({O},{O}[])', call+'m.invoke(v,new GridPoint2(8,10)); return v.x+"/"+v.y;'
    for cls in ('Null','Vector2'):
        for prefix in ('get','getDeclared'):
            yield CLASS, prefix+f'Annotations({C})', f'return ClassReflection.{prefix}Annotations({cls}.class).length;'
            yield CLASS, prefix+f'Annotation({C},{C})', f'return ClassReflection.{prefix}Annotation({cls}.class,Documented.class)!=null;'
        yield CLASS, f'isAnnotationPresent({C},{C})', f'return ClassReflection.isAnnotationPresent({cls}.class,Documented.class);'
    a = 'var a=ClassReflection.getAnnotation(Null.class,Documented.class); if(a==null) return "missing"; '
    yield R+'Annotation','getAnnotationType()',a+'return ClassReflection.getSimpleName(a.getAnnotationType());'
    for cls in ('Documented','Deprecated'):
        yield R+'Annotation',f'getAnnotation({C})',a+f'return a.getAnnotation({cls}.class)!=null;'
    yield U+'Json', f'readField({O},{R}Field,{S},{C},{U}JsonValue)', 'var v=new Vector2(3,4); var f=ClassReflection.getField(Vector2.class,"x"); var j=new Json(); j.readField(v,f,"left",null,new JsonReader().parse("{left:12}")); return v.x;'


def fixtures():
    for i,(owner, method, body) in enumerate(observations()):
        yield owner, method, f'var g=new ReflectTrace(); return g.member{i}();'


def members(java):
    for i, (_, _, body) in enumerate(observations()):
        if java:
            yield f'public Object member{i}() {{ try {{ {body} }} catch(Exception e) {{ return "!"+e.getClass().getSimpleName(); }} }}\n'
        else:
            body = body.replace('var ', 'const ').replace('Deprecated.class','ClassReflection.forName("java.lang.Deprecated")').replace('Documented.class','ClassReflection.forName("java.lang.annotation.Documented")').replace('.class','')
            yield f'member{i}():any {{ try {{ {body} }} catch(e:any) {{ return "!"+e.name; }} }}\n'
