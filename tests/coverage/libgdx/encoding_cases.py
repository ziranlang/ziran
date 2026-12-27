"""Base64 string, alphabet, byte slice and line wrapping probes."""
import re

OWNER = 'com.badlogic.gdx.utils.Base64Coder'
MAP = OWNER+'$CharMap'
IMPORTS = [(OWNER,'records.c'),(OWNER+'.CharMap','records.c')]
S = 'java.lang.String'
BYTES = 'var b = new byte[]{-5,-1,0,1,2,3,4}; '
ABC = 'var map = new CharMap((char)45,(char)95); '


def array(owner,method,start,operation):
    body = start+f'var a = {operation}; '
    for expr in ('a.length','0+a[0]', '0+a[1]', '0+a[a.length-1]'):
        yield owner, method, body+'return '+expr+';'
    yield owner,method,body+'var text = "bytes"; for (int i = 0; i < a.length; i++) { text += ":" + (0+a[i]); } return text;'


def fixtures():
    for field in ('regularMap','urlsafeMap'):
        for i in (62,63):
            yield OWNER,field,f'return 0+Base64Coder.{field}.getEncodingMap()[{i}];'
    for c in [33,45,63]:
        yield MAP,'<init>(char,char)', f'var m = new CharMap((char){c},(char)95); return m.getDecodingMap()[{c}];'
    for method, indexes in [('getEncodingMap()', [0,25,26,51,52,61,62,63]),('getDecodingMap()', [0,43,45,47,48,61,95,127])]:
        for i in indexes:
            yield MAP,method,ABC+f'return 0+map.{method}[{i}];'
        yield MAP,method,ABC+f'return map.{method} == map.{method} ? 1 : 0;'
    for sig,flag in [('', ''),(',boolean',',false'),(',boolean',',true')]:
        for text in ('','a','ab','abc','abcde','π世界','🦋!?'):
            encoded=f'Base64Coder.encodeString("{text}"{flag})'
            yield OWNER,'encodeString('+S+sig+')', 'return "output:" + '+encoded+';'
            yield OWNER,'decodeString('+S+sig+')',f'return "output:" + Base64Coder.decodeString({encoded}{flag});'
    for sig,args in [('', ''),(',int',',4'),(','+MAP,',map'),(',char[]',',map.getEncodingMap()'),
                     (',int,int,'+MAP,',1,5,map'),(',int,int,char[]',',1,4,map.getEncodingMap()')]:
        yield from array(OWNER,'encode(byte[]'+sig+')',BYTES+ABC,'Base64Coder.encode(b'+args+')')
    yield OWNER, 'encodeLines(byte[])', BYTES+'String lines = Base64Coder.encodeLines(b); return lines.length();'
    for sig,arg in [(MAP,'map'),('char[]','map.getEncodingMap()')]:
        for n in (4,6,8,76):
            yield OWNER,f'encodeLines(byte[],int,int,int,{S},{sig})',BYTES+ABC+f'return Base64Coder.encodeLines(b,0,7,{n},"|",{arg});'
    for sig,params in [(S,'"+/8A"'),(S+','+MAP,'"-_8A",map'),('char[]','new char[]{43,47,56,65}'),
                       ('char[],'+MAP,'ch,map'),('char[],byte[]','ch,map.getDecodingMap()'),
                       ('char[],int,int,'+MAP,'part,1,4,map'),('char[],int,int,byte[]','part,1,4,map.getDecodingMap()')]:
        start = ABC+'var ch = new char[]{45,95,56,65}; var part = new char[]{43,45,95,56,61,43}; '
        yield from array(OWNER,'decode('+sig+')',start,'Base64Coder.decode('+params+')')
    for sig,params in [('',r'"+ /8\nA"'),(','+MAP,r'"-\t_8A",map'),(',byte[]',r'"-\r\n_8A",map.getDecodingMap()')]:
        yield from array(OWNER,'decodeLines('+S+sig+')',ABC,'Base64Coder.decodeLines('+params+')')

    for value in ('/w==','4oI=','7aCA','4iih','8J+miw=='):
        yield OWNER, 'decodeString('+S+')', f'return "decoded:" + Base64Coder.decodeString("{value}");'
    for value in ('abc','A?AA','____'):
        yield OWNER, 'decode('+S+')', 'try { Base64Coder.decode("'+value+'"); } catch (IllegalArgumentException e) { return e.getMessage(); } return "accepted";'


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'encodingCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object encodingCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new (?:byte|char)\[\]\{([^}]*)\}',r'[\1]',body)
            body = body.replace('String lines','const lines').replace('(char)','').replace('var ', 'let ').replace('int i =','let i =').replace('.length();','.length;')
            body = body.replace('catch (IllegalArgumentException e)','catch (e)').replace('e.getMessage()', '(e as Error).message')
            yield f'function encodingCase{i}() {{ {body} }}\n'
