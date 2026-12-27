"""Font metric scaling, sparse glyph lookup and per-run advance generation."""
import re

PACKAGE = 'com.badlogic.gdx.graphics.g2d.'
DATA = PACKAGE + 'BitmapFont$BitmapFontData'
GLYPH = PACKAGE + 'BitmapFont$Glyph'
LAYOUT = PACKAGE + 'GlyphLayout'
RUN = LAYOUT + '$GlyphRun'
IMPORTS = [(name.replace('$', '.'), 'records.c') for name in (DATA, LAYOUT, RUN, GLYPH)]
IMPORTS += [(LAYOUT + '.WrapState', 'contracts.c'),
            ('com.badlogic.gdx.utils.reflect.ClassReflection', 'contracts.c')]
FONT = 'var d=new BitmapFontData(); '
LINE = 'var r=new GlyphRun(); '
PAGE = 'var l=new GlyphLayout(); '
LETTER = 'var a=new Glyph(); a.id=65; a.width=5; a.height=7; a.xoffset=2; a.xadvance=8; '
LETTER_B = 'var b=new Glyph(); b.id=66; b.width=3; b.height=4; b.xoffset=-1; b.xadvance=6; '
METRICS = ('padTop', 'padRight', 'padLeft', 'padBottom', 'lineHeight', 'capHeight',
           'spaceXadvance', 'xHeight', 'ascent', 'descent', 'down', 'scaleX', 'scaleY',
           'cursorX', 'blankLineScale')


def data_cases():
    yield '<init>()', FONT+'var b=new BitmapFontData(); return d.glyphs!=b.glyphs && d.capChars!=b.capChars;'
    for name in METRICS:
        yield name, FONT+f'return d.{name};'
        yield name, FONT+f'd.{name}=-2.75f; return d.{name};'
    for name in ('markupEnabled', 'flipped'):
        yield name, FONT+f'return d.{name};'
        yield name, FONT+f'd.{name}=true; return d.{name};'
    yield 'name', FONT+'return d.name==null;'
    yield 'name', FONT+'d.name="Face"; return d.name;'
    yield 'toString()', FONT+'d.name="Face"; return d.toString();'
    yield 'toString()', FONT+f'return d.toString().startsWith("{DATA}@");'
    paths = FONT+'var pages=new String[]{"one.png","two.png"}; d.imagePaths=pages; '
    yield 'imagePaths', paths+'return d.imagePaths==pages;'
    yield 'getImagePath(int)', paths+'return d.getImagePath(1);'
    yield 'getImagePaths()', paths+'return d.getImagePaths()==pages;'
    for name, size in [('xChars', 13), ('capChars', 26)]:
        yield name, FONT+f'return d.{name}.length;'
        for i in range(size):
            yield name, FONT+f'return (int)d.{name}[{i}];'
    init = FONT+''.join(f'd.{key}={i+1}; ' for i, key in enumerate(METRICS[:11]))
    for signature, call in [('setScale(float)', 'd.setScale(3);'),
                            ('setScale(float,float)', 'd.setScale(-2,4);'),
                            ('scale(float)', 'd.setScale(2,4); d.scale(-0.5f);')]:
        for name in METRICS:
            yield signature, init+call+f' return d.{name};'
    for args in ('0', '0,2', '1,0'):
        signature = 'setScale(float,float)' if ',' in args else 'setScale(float)'
        yield signature, FONT+f'try {{ d.setScale({args}); return 0; }} catch(Exception e) {{ return 1; }}'
    for flip in ('true', 'false'):
        for key in ('lineHeight', 'down'):
            yield 'setLineHeight(float)', FONT+f'd.flipped={flip}; d.setScale(3,2); d.setLineHeight(13); return d.{key};'
    yield 'getFirstGlyph()', FONT+'try { d.getFirstGlyph(); return 0; } catch(Exception e) { return 1; }'
    yield 'getFirstGlyph()', FONT+LETTER+LETTER_B+'d.setGlyph(1,new Glyph()); d.setGlyph(64000,a); d.setGlyph(520,b); return d.getFirstGlyph()==b;'
    for ch in (0, 65, 511, 512, 65535):
        setup = FONT+LETTER+f'd.setGlyph({ch},a); '
        yield 'glyphs', setup+f'var page=d.glyphs[{ch//512}]; if(page==null)return false; return page[{ch%512}]==a;'
        yield f'setGlyph(int,{GLYPH})', setup+f'return d.getGlyph((char){ch})==a;'
        yield 'getGlyph(char)', setup+f'return d.getGlyph((char){ch})==a;'
        yield 'hasGlyph(char)', setup+f'return d.hasGlyph((char){ch});'
    for value in ('null', 'a'):
        setup = FONT+LETTER+f'd.missingGlyph={value}; '
        yield 'missingGlyph', setup+'return d.missingGlyph==a;'
        yield 'hasGlyph(char)', setup+'return d.hasGlyph((char)66);'
        yield 'getGlyph(char)', setup+'return d.getGlyph((char)66)==null;'
    breaks = 'd.breakChars=new char[]{45,47}; '
    yield 'breakChars', FONT+breaks+'return d.isBreakChar((char)45);'
    for ch in (9, 10, 12, 13, 32, 45, 47, 65, 160):
        yield 'isWhitespace(char)', FONT+f'return d.isWhitespace((char){ch});'
        yield 'isBreakChar(char)', FONT+breaks+f'return d.isBreakChar((char){ch});'
    for line in ((65, 32, 66, 45, 67), (65, 65, 65), (45, 65, 47, 32)):
        setup = FONT+LINE+breaks+''.join(f'var g{i}=new Glyph(); g{i}.id={ch}; r.glyphs.add(g{i}); ' for i, ch in enumerate(line))
        for i in range(1, len(line)+1):
            yield 'getWrapIndex(com.badlogic.gdx.utils.Array,int)', setup+f'return d.getWrapIndex(r.glyphs,{i});'
    advances = (FONT+LINE+LETTER+LETTER_B+'a.setKerning(66,-2); d.setGlyph(65,a); d.setGlyph(66,b); '
                'd.setGlyph(91,b); d.padLeft=1; d.padRight=2; d.setScale(2,3); ')
    for text, end, options, last in [('AB', 2, '', 'null'), ('BA', 2, 'a.fixedWidth=true;', 'a'),
                                     ('ZA', 2, '', 'null'), ('ZA', 2, 'd.missingGlyph=b;', 'null'),
                                     ('[[B', 3, 'd.markupEnabled=true;', 'null'), ('[[B', 3, '', 'null'),
                                     ('A\\rB', 3, '', 'null'), ('B', 1, '', 'a'), ('A', 0, '', 'a')]:
        prefix = advances+options+f'd.getGlyphs(r,"x{text}y",1,{end+1},{last}); '
        signature = f'getGlyphs({RUN},java.lang.CharSequence,int,int,{GLYPH})'
        for expr in ['r.glyphs.size', 'r.xAdvances.size',
                     *(f'r.glyphs.size>{i}?r.glyphs.get({i}).id:-1' for i in range(3)),
                     *(f'r.xAdvances.size>{i}?r.xAdvances.get({i}):-999' for i in range(4))]:
            yield signature, prefix+'return '+expr+';'


def fixtures():
    for key, body in data_cases():
        yield DATA, key, body
    yield RUN, '<init>()', LINE+'return r.glyphs!=new GlyphRun().glyphs;'
    yield LAYOUT, '<init>()', PAGE+'return l.runs!=new GlyphLayout().runs;'
    for owner, base, var, fields in [(RUN, LINE, 'r', ('width', 'x', 'y')),
                                      (LAYOUT, PAGE, 'l', ('width', 'height', 'glyphCount'))]:
        for field in fields:
            yield owner, field, base+f'return {var}.{field};'
            yield owner, field, base+f'{var}.{field}=21; return {var}.{field};'
    line = LINE+LETTER+'r.glyphs.add(a); r.xAdvances.add(5); r.x=2.5f; r.y=-3; r.width=5; '
    yield RUN, 'glyphs', line+'return r.glyphs.get(0)==a;'
    yield RUN, 'xAdvances', line+'return r.xAdvances.get(0);'
    yield RUN, 'wrapState', line+'return r.wrapState==null;'
    yield RUN, 'toString()', line+'return r.toString();'
    line += 'r.wrapState=WrapState.wrapped; '
    yield RUN, 'wrapState', line+'return r.wrapState==WrapState.wrapped;'
    yield RUN, 'toString()', line+'return r.toString();'
    for expr in ['r.x', 'r.y', 'r.width', 'r.glyphs.size', 'r.xAdvances.size', 'r.wrapState==WrapState.notWrapped']:
        yield RUN, 'reset()', line+'r.reset(); return '+expr+';'
    page = PAGE+line+'l.colors.add(8); l.runs.add(r); l.glyphCount=1; l.width=5; l.height=9; '
    yield LAYOUT, 'colors', page+'return l.colors.get(0);'
    yield LAYOUT, 'runs', page+'return l.runs.get(0)==r;'
    yield LAYOUT, 'toString()', PAGE+'return "empty="+l.toString();'
    yield LAYOUT, 'toString()', page+'return l.toString().replace("\\n","|");'
    for expr in ['l.colors.size', 'l.runs.size', 'l.glyphCount', 'l.width', 'l.height', 'r.glyphs.size']:
        yield LAYOUT, 'reset()', page+'l.reset(); return '+expr+';'


def type_checks():
    for owner in (DATA, RUN, LAYOUT):
        yield owner, '@type', 'fontType'+owner.split('.')[-1].split('$')[-1]+'()'


def cases():
    yield from type_checks()
    for i, (owner, key, _) in enumerate(fixtures()):
        yield owner, key, f'fontCase{i}()'


def helpers(language):
    java = language == 'java'
    for (owner, _, expr), operation in zip(type_checks(), ['v.setLineHeight(6); return v.down;',
            'v.glyphs.add(new Glyph()); v.reset(); return v.glyphs.size;',
            'v.colors.add(3); v.reset(); return v.colors.size;'], strict=True):
        name = owner.split('.')[-1].split('$')[-1]
        if java:
            yield (f'static Object {expr} {{ Object item=new {name}(); Object other=new Glyph(); '
                   f'if(!(item instanceof {name})||other instanceof {name})return -7; {name} v=({name})item; {operation} }}\n')
        else:
            yield (f'function {expr} {{ const item:unknown=new {name}(); const other=new Glyph(); '
                   f'if(!ClassReflection.isInstance({name},item)||ClassReflection.isInstance({name},other))return -7; '
                   f'const v=item as {name}; {operation} }}\n')
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object fontCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new (?:char|String)\[\]\{([^}]+)\}', r'[\1]', body)
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('.length()', '.length')
            body = body.replace('(char)', '').replace('(int)', '').replace('catch(Exception e)', 'catch(e)')
            yield f'function fontCase{i}() {{ {body} }}\n'
