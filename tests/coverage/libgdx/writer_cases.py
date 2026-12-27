"""JSON tree construction in the mutable buffer and streaming writer."""
import re
BASE = 'com.badlogic.gdx.utils.'
STRING, WRITER, OUTPUT = BASE+'JsonString', BASE+'JsonWriter', BASE+'JsonWriter$OutputType'
IMPORTS = [(STRING,'records.c'),(WRITER,'records.c'),(OUTPUT.replace('$','.'),'contracts.c')]
S, O = 'java.lang.String', 'java.lang.Object'


def fixtures():
    for owner in (STRING,WRITER):
        stream = owner == WRITER
        new = ('var sink = new java.io.StringWriter(); var w = new JsonWriter(sink); ' if stream else 'var w = new JsonString(); ')
        result = 'return "out="+'+('sink' if stream else 'w')+'.toString();'
        if stream:
            yield owner,'<init>(java.io.Writer)',new+'w.value(71); '+result
            yield owner,'getWriter()',new+'return w.getWriter() == sink ? 1 : 0;'
            yield owner,'setWriter(java.io.Writer)',new+'var other = new java.io.StringWriter(); w.value(13); w.setWriter(other); w.value(17); return sink.toString()+"/"+other.toString();'
            yield owner,'write(char[],int,int)',new+'w.write(new char[]{65,66,67,68},1,2); '+result
            yield owner,'flush()',new+'w.array().value(7); w.flush(); '+result
        else:
            yield owner,'<init>()',new+'w.value(31); '+result
            yield owner,'<init>(int)','var w = new JsonString(3); w.array().value(101).pop(); '+result
            yield owner,'getBuffer()',new+'var b = w.getBuffer(); w.value(true); b.append("!"); '+result
            yield owner,'getBuffer()',new+'var b = w.getBuffer(); w.reset(); return b == w.getBuffer() ? 1 : 0;'
            yield owner,'reset()',new+'w.object().array("a").value(0); w.reset(); w.array().value(17).pop(); '+result
            yield owner,'toString()',new+'w.array().value(true); '+result
        for method,call in [('object()', 'object().set("a",7).pop()'), ('array()', 'array().value(2).value(3).pop()'),
                            ('object('+S+')','object().object("nested").set("n",true).pop().pop()'),
                            ('array('+S+')','object().array("list").object().pop().pop().pop()'),
                            ('name('+S+')','object().name("x y").array().pop().name("ok").value(false).pop()'),
                            ('json('+S+')','array().json("[1,2]").json("null").pop()'),
                            (f'json({S},{S})','object().json("children","[1,2]").json("a","true").pop()'),
                            ('pop()','array().object().pop().array().pop().value(6).pop()'),
                            ('close()','array().object().array("a").value(1).close()')]:
            yield owner,method,new+'w.'+call+'; '+result
        for typ, value in [('boolean','true'),('int','-12'),('float','2.25f'),('double','-4.125'),('long','4294967312L'),(S,'"a\\\"b\\nc"'),(O,'(Object)null')]:
            yield owner,'value('+typ+')',new+f'w.array().value({value}).value({value}).pop(); '+result
            yield owner,'set('+S+','+typ+')',new+f'w.object().set("x",{value}).set("y",{value}).pop(); '+result
        for mode in ('json','javascript','minimal'):
            yield owner,'setOutputType('+OUTPUT+')',new+f'w.setOutputType(OutputType.{mode}); w.object().set("key","plain").set("a:b","true").pop(); '+result
        for method,call in [('name('+S+')','array().name("a")'),('value(int)','object().value(7)'),('pop()','object().name("x").pop()'),('close()','object().name("x").close()')]:
            yield owner,method,new+'try { w.'+call+'; } catch (RuntimeException ex) { return ex.getMessage(); } return "accepted";'


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'writerCase{i}()'


def helpers(language):
    if language!='java':
        yield '''class JsonTextSink { text = ""; write(s:string|number|number[],off=0,n=0){ if(typeof s==="string") this.text += s; else if(typeof s==="number") this.text+=String.fromCharCode(s); else for(let i=off;i<off+n;i++)this.text+=String.fromCharCode(s[i]); } flush(){} close(){} toString(){return this.text;} }\n'''
    for i,(owner,_,body) in enumerate(fixtures()):
        if language=='java':
            if owner==WRITER:
                body='try { '+body+' } catch (Exception e) { throw new RuntimeException(e.getMessage()); }' if any(x in body for x in ('.write(','.value(','.array(','.object(','.flush(')) else body
            yield f'static Object writerCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('(Object)null','null').replace('java.io.StringWriter','JsonTextSink').replace('catch (RuntimeException ex)','catch (ex)').replace('ex.getMessage()','(ex as Error).message')
            body=re.sub(r'new char\[\]\{([^}]*)\}',r'[\1]',body)
            body=re.sub(r'(?<=\d)[Lf]\b','',body)
            yield f'function writerCase{i}() {{ {body} }}\n'
