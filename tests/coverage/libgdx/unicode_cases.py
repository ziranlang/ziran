"""libGDX CharArray code point traversal and content-preserving appends."""
import re

OWNER = 'com.badlogic.gdx.utils.CharArray'


def fixtures():
    base = 'var a = new CharArray("x😀a𝄞"); '
    # Unpaired surrogates are legal code units, including at a range boundary.
    broken = 'char[] source = new char[]{55296,65,56320,55357,56832}; var a = new CharArray(source); '
    for data in (base, broken):
        for pos in range(-1, 8):
            for method in ('codePointAt', 'codePointBefore'):
                yield method + '(int)', data, f'a.{method}({pos})', False
            for end in (0, 2, 3, 5, 6, 7):
                yield 'codePointCount(int,int)', data, f'a.codePointCount({pos},{end})', False
            for delta in (-5, -2, -1, 0, 1, 2, 5):
                yield 'offsetByCodePoints(int,int)', data, f'a.offsetByCodePoints({pos},{delta})', False
    small = 'var a = new CharArray(1); '
    for value in (-1, 0, 10, 97, 55296, 56320, 65535, 65536, 128512, 1114111, 1114112):
        yield 'appendCodePoint(int)', small, f'a.appendCodePoint({value})', True
    for width in (-1, 0, 1, 2, 4, 8):
        yield 'appendPadding(int,char)', base, f'a.appendPadding({width},(char)43)', True
        for side in ('Left', 'Right'):
            name = 'appendFixedWidthPad' + side
            for kind, value in (('int', '-42'), ('java.lang.Object', '"a😀b"'), ('java.lang.Object', 'null')):
                yield f'{name}({kind},int,char)', base, f'a.{name}({value},{width},(char)46)', True
    for data in (small, base):
        for method, kind, args in [
            ('appendNull', '', ''), ('appendLine', '', ''), ('appendLine', 'java.lang.String', '"z"'),
            ('appendLine', 'java.lang.String', 'null'), ('appendln', '', ''), ('appendln', 'char', '(char)97'),
            ('appendln', 'boolean', 'false'), ('appendln', 'java.lang.String', '"😀"'),
            ('appendln', 'java.lang.String,int,int', '"abcd",1,3'),
            ('appendln', 'char[]', 'new char[]{65,66}'),
            ('appendln', 'char[],int,int', 'new char[]{65,66,67},1,1'),
            ('appendln', OWNER, 'new CharArray("xy")'),
            ('appendln', OWNER + ',int,int', 'new CharArray("abcd"),1,3'),
            ('appendSeparator', 'char', '(char)42'), ('appendSeparator', 'java.lang.String', '" / "'),
            ('appendSeparator', 'java.lang.String,java.lang.String', '"|","first"'),
            ('appendSeparator', 'java.lang.String,java.lang.String', 'null,"first"'),
            ('appendSeparator', 'java.lang.String,int', '"|",0'),
            ('appendSeparator', 'java.lang.String,int', '"|",2'),
            ('appendSeparator', 'char,int', '(char)42,-1'),
            ('appendSeparator', 'char,int', '(char)42,1')]:
            yield f'{method}({kind})', data, f'a.{method}({args})', True


def cases():
    for i, (signature, _, _, _) in enumerate(fixtures()):
        yield OWNER, signature, f'unicodeCase{i}()'


def helpers(language):
    java = language == 'java'
    # Encode every returned unit separately, including line feeds and lone surrogates.
    if java:
        yield ('static String unicodeUnits(CharArray a) { String r = "x"; '
               'for (int i=0; i<a.size; i++) r = r + ":" + (int)a.get(i); return r; }\n')
    else:
        yield ('function unicodeUnits(a: CharArray): string { let r = "x"; '
               'for (let i=0; i<a.size; i++) r = r + ":" + a.get(i); return r; }\n')
    for i, (_, setup, expr, append) in enumerate(fixtures()):
        if append:
            expr = f'unicodeUnits({expr})'
        body = setup + f'try {{ return {expr}; }} catch (Exception e) {{ return "error"; }}'
        if java:
            yield f'static Object unicodeCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new char\[\]\{([^}]*)\}', r'[\1]', body).replace('(char)', '')
            body = body.replace('char[] source', 'const source').replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            yield f'function unicodeCase{i}(): any {{ {body} }}\n'
