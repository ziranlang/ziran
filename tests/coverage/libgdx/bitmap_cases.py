"""Submit real bitmap-font cache vertices to the headless Batch recorder."""
import re

import font_cases as fonts
import texture_cases as textures

FONT = fonts.PACKAGE+'BitmapFont'
CACHE = FONT+'Cache'
REGION = fonts.PACKAGE+'TextureRegion'
BATCH = fonts.PACKAGE+'Batch'
ARRAY = 'com.badlogic.gdx.utils.Array'
COLOR = textures.G+'Color'
COLORS = textures.G+'Colors'
IMPORTS = [(FONT, 'records.c'), (CACHE, 'records.c'), (COLORS, 'records.c')] + textures.IMPORTS + fonts.IMPORTS[:4]
IMPORTS += [(ARRAY, 'collections.c'), (COLOR, 'color.c'), ('com.badlogic.gdx.utils.Justify','contracts.c')]
imports = textures.imports
START = textures.START+'var region=new TextureRegion(t,2,3,16,8); '+fonts.FONT+fonts.LETTER+fonts.LETTER_B+(
    'a.srcX=1; a.srcY=1; a.yoffset=-3; a.setKerning(66,-1); b.srcX=7; b.srcY=2; '
    'd.setGlyph(65,a); d.setGlyph(66,b); d.ascent=-1.5f; d.setScale(1.5f,0.75f); ')
SINGLE = START+'var font=new BitmapFont(d,region,true); '
MULTI = START+('var pages=new Array<TextureRegion>(); pages.add(region); var second=new TextureRegion(t,3,1,10,8); '
               'pages.add(second); b.page=1; var font=new BitmapFont(d,pages,false); ')
CACHE_INIT = 'var cache=font.getCache(); '
LAYOUT = CACHE_INIT+fonts.LINE+fonts.PAGE+(
    'd.getGlyphs(r,"ABA",0,3,null); r.x=0.25f; r.y=-1.75f; l.runs.add(r); l.glyphCount=3; '
    'l.colors.add(0); l.colors.add(Color.RED.toIntBits()); l.colors.add(1); l.colors.add(Color.BLUE.toIntBits()); ')
ADD = 'cache.addText(l,-4.5f,10.25f); '
BATCH_INIT = 'var batch=trace.batch(Color.WHITE); '


def construction():
    for flipped in ('true', 'false'):
        for attr in ('u','u2','v','v2'):
            yield fonts.DATA, f'setGlyphRegion({fonts.GLYPH},{REGION})', START+f'd.flipped={flipped}; d.setGlyphRegion(a,region); return a.{attr};'
    for kind, init, extra in [(REGION, SINGLE, 'font.getRegion()==region'), (ARRAY, MULTI, 'font.getRegions()==pages')]:
        sig = f'<init>({fonts.DATA},{kind},boolean)'
        for expr in (extra,'font.ownsTexture()','font.usesIntegerPositions()','b.u','b.v2','font.getCache().getPageCount()'):
            yield FONT, sig, init+'return '+expr+';'
    yield FONT,f'<init>({fonts.DATA},{ARRAY},boolean)',START+'try {new BitmapFont(d,new Array<TextureRegion>(),true); return "returned";} catch(Exception e){return e.getMessage();}'
    yield FONT,f'<init>({fonts.DATA},{REGION},boolean)',START+'d.missingGlyph=new Glyph(); d.missingGlyph.srcX=7; var f=new BitmapFont(d,region,true); return d.missingGlyph.u;'
    for extra in ('',',false'):
        sig = f'<init>({FONT}'+(',boolean' if extra else '')+')'
        for expr in ('cache.getFont()==font','cache.usesIntegerPositions()','cache.getVertices()==null','cache.getColor()!=font.getColor()'):
            yield CACHE,sig,SINGLE+f'var cache=new BitmapFontCache(font{extra}); return {expr};'
    for method,expr in [('getData()', 'font.getData()==d'), ('getRegion()', 'font.getRegion()==region'),
                        ('getRegions()', 'font.getRegions()==pages'), ('getRegion(int)', 'font.getRegion(1)==second'),
                        ('getCache()', 'font.getCache()==font.getCache()'), ('newFontCache()', 'font.newFontCache()!=font.getCache()'),
                        ('usesIntegerPositions()', 'font.usesIntegerPositions()'), ('ownsTexture()', 'font.ownsTexture()')]:
        yield FONT,method,MULTI+'return '+expr+';'
    for attr in ('scaleX','scaleY','lineHeight','spaceXadvance','xHeight','capHeight','ascent','descent'):
        getter='get'+attr[0].upper()+attr[1:]+'()'
        yield FONT,getter,SINGLE+f'd.{attr}=-2.25f; return font.{getter};'
    yield FONT,'isFlipped()',START+'d.flipped=true; var f=new BitmapFont(d,region,true); d.flipped=false; return f.isFlipped();'
    yield FONT,'toString()',SINGLE+'d.name="Serif"; return font.toString();'
    yield FONT,'toString()',SINGLE+f'return font.toString().startsWith("{FONT}@");'
    yield FONT,'setOwnsTexture(boolean)',SINGLE+'font.setOwnsTexture(true); return font.ownsTexture();'
    for owns in ('true','false'):
        yield FONT,'dispose()',SINGLE+f'font.setOwnsTexture({owns}); font.dispose(); return trace.log;'
    for expr in ('b.xoffset','b.xadvance','a.kerning==null','a.getKerning((char)66)','b.fixedWidth'):
        yield FONT,'setFixedWidthGlyphs(java.lang.CharSequence)',SINGLE+'font.setFixedWidthGlyphs("A?B"); return '+expr+';'
    for owner,obj in [(FONT,'font'),(CACHE,'cache')]:
        setup = SINGLE+CACHE_INIT
        yield owner,'getColor()',setup+f'var c={obj}.getColor(); c.set(Color.BLUE); return font.getColor().toString();'
        yield owner,f'setColor({COLOR})',setup+f'var c=Color.GREEN.cpy(); {obj}.setColor(c); c.set(Color.RED); return cache.getColor().toString();'
        yield owner,'setColor(float,float,float,float)',setup+f'{obj}.setColor(0.2f,0.8f,0.5f,1); return cache.getColor().toString();'
        for alias in ('font','cache'):
            yield owner,'setUseIntegerPositions(boolean)',setup+f'{obj}.setUseIntegerPositions(false); return {alias}.usesIntegerPositions();'
    for getter in ('getPageCount()', 'usesIntegerPositions()', 'getFont()'):
        yield CACHE,getter,MULTI+CACHE_INIT+'return cache.'+getter+('==font;' if getter=='getFont()' else ';')


def vertices():
    for multi,base in [(False,SINGLE),(True,MULTI)]:
        setup = base+LAYOUT+ADD
        yield 'getVertices()',setup+'return cache.getVertices()==cache.getVertices(0);'
        yield 'getLayouts()',setup+'return cache.getLayouts().first()==l;'
        for page in range(1+multi):
            yield 'getVertexCount(int)',setup+f'return cache.getVertexCount({page});'
            yield 'getVertices(int)',setup+f'return cache.getVertices({page}).length;'
            for i in range(3 if not multi else 2-page):
                for k in (0,1,3,4,10,11,13,14):
                    yield f'addText({fonts.LAYOUT},float,float)',setup+f'return cache.getVertices({page})[{i*20+k}];'
        for method in ('addText','setText'):
            for expr in ('cache.getVertices()==old','cache.getVertexCount(0)','cache.getLayouts().size','cache.getVertices()[0]'):
                yield f'{method}({fonts.LAYOUT},float,float)',setup+f'var old=cache.getVertices(); cache.{method}(l,8,9); return {expr};'
        for expr in ('cache.getLayouts().size','cache.getVertexCount(0)','cache.getVertices()==old','l.glyphCount','cache.getX()','cache.getY()'):
            yield 'clear()',setup+f'var old=cache.getVertices(); cache.translate(1,2); cache.clear(); return {expr};'
        for method in ('setPosition','translate'):
            for expr in ('getX()','getY()','getVertices()[0]','getVertices()[1]','getVertices()[30]'):
                yield method+'(float,float)',setup+f'cache.translate(-2,4); cache.{method}(2.5f,-1.5f); return cache.{expr};'
        for getter in ('getX()','getY()'):
            yield getter,setup+'cache.translate(-4.5f,3.25f); return cache.'+getter+';'
    yield 'getPageCount()',SINGLE+LAYOUT+ADD+'font.getRegions().add(region); b.page=1; '+ADD+'return cache.getPageCount();'
    yield f'addText({fonts.LAYOUT},float,float)',SINGLE+CACHE_INIT+'cache.addText(new GlyphLayout(),0,0); return cache.getLayouts().size;'


def colors():
    for base in (SINGLE,MULTI):
        setup=base+LAYOUT+ADD
        for params,args in ((COLOR,'Color.GREEN'), ('float','Color.GREEN.toFloatBits()'), ('float,float,float,float','0,1,0,1'),
                            (COLOR+',int,int','Color.GREEN,1,2'), ('float,int,int','Color.GREEN.toFloatBits(),1,2')):
            for i,(page,slot) in enumerate([(0,0),(0,20),(0,40)] if base==SINGLE else [(0,0),(1,0),(0,20)]):
                expected = 'GREEN' if not params.endswith('int') or i==1 else ('RED' if not i else 'BLUE')
                for vertex in (2,17):
                    yield f'setColors({params})',setup+f'cache.setColors({args}); return cache.getVertices({page})[{slot+vertex}]==Color.{expected}.toFloatBits();'
        for p in range(1+(base==MULTI)):
            expected='BLUE' if p else 'RED'
            yield 'setAlphas(float)',setup+f'cache.setAlphas(0.5f); var c=Color.{expected}.cpy(); c.a=0.5f; return cache.getVertices({p})[2]==c.toFloatBits();'
            yield f'tint({COLOR})',setup+ADD+f'var tint=new Color(0.25f,0.5f,0.75f,1); cache.tint(tint); cache.tint(tint); return cache.getVertices({p})[2]==Color.{expected}.cpy().mul(tint).toFloatBits();'
            yield f'tint({COLOR})',setup+ADD+f'cache.tint(Color.BLACK); cache.tint(Color.WHITE); return cache.getVertices({p})[cache.getVertexCount({p})-3]==Color.BLUE.toFloatBits();'


def submissions():
    for base in (SINGLE,MULTI):
        setup=base+LAYOUT+ADD+BATCH_INIT
        for params,args in [('', ''), (',int,int', ',1,2'), (',int,int', ',2,3'), (',float', ',0.5f')]:
            for expr in ('trace.drawn==t','trace.count','trace.offset','trace.vertices[trace.offset]'):
                yield CACHE,f'draw({BATCH}{params})',setup+f'cache.draw(batch{args}); return {expr};'
        for expr in ('trace.count','trace.drawn==t','trace.vertices[1]','cache.getLayouts().size'):
            yield FONT,f'draw({BATCH},{fonts.LAYOUT},float,float)',setup+f'font.draw(batch,l,2,3); return {expr};'
        for expr in ('cache.getColor().a','cache.getVertices()[2]==Color.WHITE.toFloatBits()',
                     'trace.vertices[2]==new Color(1,1,1,0.5f).toFloatBits()'):
            yield CACHE,f'draw({BATCH},float)',setup+f'cache.draw(batch,0.5f); return {expr};'


TEXT = SINGLE+('var space=new Glyph(); space.id=32; space.xadvance=3; d.setGlyph(32,space); '
               'var dot=new Glyph(); dot.id=46; dot.width=1; dot.xadvance=2; d.setGlyph(46,dot); '
               'd.down=-9; d.capHeight=7; d.spaceXadvance=3; d.blankLineScale=0.5f; d.markupEnabled=true; ')
TEXT_SIG = FONT+',java.lang.CharSequence'
LONG_SIG = TEXT_SIG+',int,int,'+COLOR+',float,int,boolean'


def text_layouts():
    for sig,args in [(TEXT_SIG,'font,"ABA"'),(TEXT_SIG+','+COLOR+',float,int,boolean','font,"AB AB",Color.RED,20,1,true'),
                     (LONG_SIG+',java.lang.String','font,"BAABBA",1,5,Color.BLUE,18,16,false,"."')]:
        for method in ('<init>','setText'):
            call = f'var line=new GlyphLayout({args}); ' if method=='<init>' else f'var line=new GlyphLayout(font,"B"); line.setText({args}); '
            for expr in ('width','height','runs.size','glyphCount','runs.first().x','runs.first().width','colors.get(1)'):
                yield fonts.LAYOUT,f'{method}({sig})',TEXT+call+f'return line.{expr};'
    for sample in ('','A\\n\\nB\\n','ABA\\rB','AB  ABA B','   AB A','AB   ','A[RED]B[]A',
                   '[BLUE][RED]A[]B[]A','A[#33cc55]B[#afff0040]A','A[#q]B','A[other]B','A[RED]  []AB'):
        call=f'var line=new GlyphLayout(); line.setText(font,"{sample}",Color.WHITE,20,1,true); '
        for expr in ('width','height','runs.size','glyphCount','colors.size','colors.get(line.colors.size-1)' if sample else 'colors.size==0'):
            yield fonts.LAYOUT,f'setText({TEXT_SIG},{COLOR},float,int,boolean)',TEXT+call+f'return line.{expr};'
    for mode in ('None','ParagraphByGlyph','WrappedLinesByGlyph','AllLinesByGlyph',
                 'ParagraphBySpace','WrappedLinesBySpace','AllLinesBySpace'):
        call=f'var line=new GlyphLayout(); line.setText(font,"A B A B",0,7,Color.BLUE,26,16,true,Justify.{mode},null); '
        for expr in ('width','runs.first().x','runs.first().width','runs.first().xAdvances.get(1)',
                     'runs.first().xAdvances.get(2)','runs.peek().width','runs.peek().x'):
            yield fonts.LAYOUT,f'setText({LONG_SIG},com.badlogic.gdx.utils.Justify,java.lang.String)',TEXT+call+f'return line.{expr};'
    for width in (2,17,27,80):
        setup=TEXT+f'var line=new GlyphLayout(); line.setText(font,"AB[RED]ABA",0,10,Color.BLUE,{width},8,false,".."); '
        for expr in ('width','glyphCount','colors.size','runs.first().glyphs.peek().id','runs.first().xAdvances.size'):
            yield fonts.LAYOUT,f'setText({LONG_SIG},java.lang.String)',setup+f'return line.{expr};'
    for owner,method in ((FONT,'draw'),(CACHE,'setText'),(CACHE,'addText')):
        for sig,args in [('', ''), (',float,int,boolean',',20,1,true'), (',int,int,float,int,boolean',',1,5,20,16,true'),
                         (',int,int,float,int,boolean,java.lang.String',',0,5,20,8,false,"."')]:
            prefix = BATCH+',' if owner==FONT else ''
            call = 'font.draw(batch,' if owner==FONT else f'cache.{method}('
            setup = TEXT+CACHE_INIT+BATCH_INIT+'cache.addText("A",2,1); var line='+call+'"AB AB",3,4'+args+'); '
            for expr in ('line.width','line.height','line.glyphCount','cache.getLayouts().size','cache.getVertexCount(0)',
                         'trace.count' if owner==FONT else 'cache.getLayouts().peek()==line'):
                yield owner,f'{method}({prefix}java.lang.CharSequence,float,float{sig})',setup+'return '+expr+';'
    yield CACHE,'clear()',TEXT+CACHE_INIT+'var line=cache.addText("AB",0,0); cache.clear(); return line.glyphCount;'
    yield CACHE,'setText(java.lang.CharSequence,float,float)',TEXT+CACHE_INIT+'var line=cache.setText("AB",0,0); return cache.setText("A",0,0)==line;'


def palette():
    yield COLORS,'getColors()','Colors.reset(); return Colors.getColors().size;'
    for key in ('CLEAR_WHITE','LIGHT_GRAY','GOLDENROD','MAROON','red','missing'):
        yield COLORS,'get(java.lang.String)',f'var c=Colors.get("{key}"); return c==null ? "missing" : c.toString();'
    for expr in ('old==Color.RED','Colors.get("RED")==Color.BLUE','map.get("RED")==Color.BLUE'):
        yield COLORS,f'put(java.lang.String,{COLOR})','var map=Colors.getColors(); var old=Colors.put("RED",Color.BLUE); var result='+expr+'; Colors.reset(); return result;'
    for expr in ('map==Colors.getColors()','map.size','Colors.get("RED")==Color.RED','Colors.get("custom")==null'):
        yield COLORS,'reset()','var map=Colors.getColors(); map.clear(); Colors.put("custom",Color.RED); Colors.reset(); return '+expr+';'
    yield COLORS,'getColors()',TEXT+'Colors.getColors().put("custom",Color.RED); var line=new GlyphLayout(font,"[custom]AB"); Colors.reset(); return line.colors.get(1);'


def fixtures():
    yield from construction()
    for group in (vertices,colors):
        for method,body in group():
            yield CACHE,method,body
    yield from submissions()
    yield from text_layouts()
    yield from palette()


def type_checks():
    yield FONT,'@type','bitmapFontIdentity()'
    yield CACHE,'@type','bitmapCacheIdentity()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'bitmapCase{i}()'


def helpers(language):
    def helper(expr,body):
        body='var trace=new TextureTrace(); trace.prepare(); '+body
        # An unused cache page has no backing array. Keep the same guard in both clients.
        body=re.sub(r'return (cache\.getVertices\(\d?\))(?=[.\[])',
                    r'var pageVertices=\1; if(pageVertices==null) return "missing vertices"; return pageVertices',body)
        if language=='java':
            return f'static Object {expr} {{ {body} }}\n'
        body=re.sub(r'(?<=\d)f\b','',body).replace('var ','const ').replace('new Array<','new GdxArray<')
        body=body.replace('(char)','').replace('catch(Exception e)','catch(e)').replace('e.getMessage()','(e as Error).message')
        return f'function {expr} {{ {body} }}\n'
    for owner,_,expr in type_checks():
        name=owner.rsplit('.',1)[1]
        obj='font' if owner==FONT else 'cache'
        if language=='java':
            check=f'Object item={obj}; Object other=d; if(!(item instanceof {name}) || other instanceof {name})return -1; {name} alias=({name})item; '
        else:
            check=f'const item:unknown={obj}; if(!ClassReflection.isInstance({name},item) || ClassReflection.isInstance({name},d))return -1; const alias=item as {name}; '
        yield helper(expr,SINGLE+CACHE_INIT+check+f'alias.setColor(Color.BLUE); return {obj}.getColor().toString();')
    for i,(_,_,body) in enumerate(fixtures()):
        yield helper(f'bitmapCase{i}()',body)
