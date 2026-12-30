"""Pixel-oriented TextureRegion and Sprite calls backed by real Texture data."""
import re
import texture_cases as textures

REGION = textures.G+'g2d.TextureRegion'
SPRITE = textures.G+'g2d.Sprite'
TEX = textures.TEX
IMPORTS = textures.IMPORTS + [(SPRITE,'contracts.c')]
imports = textures.imports
START = textures.START
SOURCE = 'var source=new TextureRegion(t,2,4,15,9); '
GETTERS = ('getU()', 'getU2()', 'getV()', 'getV2()', 'getRegionX()', 'getRegionY()',
           'getRegionWidth()', 'getRegionHeight()', 'isFlipX()', 'isFlipY()')


def constructors():
    for owner, name in [(REGION,'TextureRegion'), (SPRITE,'Sprite')]:
        for params,args in [(TEX,'t'), (TEX+',int,int','t,11,8'), (TEX+',int,int,int,int','t,19,10,-16,-7'),
                            (TEX+',int,int,int,int','t,5,3,1,1'), (REGION,'source'),
                            (REGION+',int,int,int,int','source,2,3,8,4')]:
            start = START+SOURCE+f'var r=new {name}({args}); source.flip(true,true); '
            for getter in GETTERS+('getTexture()==t',):
                yield owner,f'<init>({params})',start+f'return r.{getter};'
            if owner==SPRITE:
                for getter in ('getOriginX()','getOriginY()','getWidth()','getHeight()',
                               'getVertices()[3]','getVertices()[4]','getVertices()[13]','getVertices()[14]'):
                    yield owner,f'<init>({params})',start+f'return r.{getter};'


def edits():
    for w,h in [(12,7),(-6,-3),(1,1)]:
        start=START+f'var r=new TextureRegion(t,8,4,{w},{h}); '
        for key in ('X','Y'):
            yield REGION,f'getRegion{key}()',start+f'return r.getRegion{key}();'
        for prop,value in [('X',-3),('Y',8),('Width',5),('Height',-4)]:
            for getter in GETTERS:
                yield REGION,f'setRegion{prop}(int)',start+f'r.setRegion{prop}({value}); return r.{getter};'
    for types,args in [(TEX,'t'),(REGION,'source'),(REGION+',int,int,int,int','source,-4,3,10,5'),
                       ('int,int,int,int','6,1,11,-7'),('int,int,int,int','4,3,1,1')]:
        start = START+SOURCE+f'var r=new TextureRegion(t,3,5); r.setRegion({args}); '
        for getter in GETTERS:
            yield REGION, f'setRegion({types})', start+f'return r.{getter};'
    for args in ('0.125f,0.25f,0.75f,0.875f', '0.75f,0.875f,0.125f,0.25f'):
        start = START + f'var r=new Sprite(t); r.rotate90(true); r.setRegion({args}); '
        for getter in (*GETTERS, *(f'getVertices()[{i}]' for i in (3,4,8,9,13,14,18,19))):
            yield SPRITE, 'setRegion(float,float,float,float)', start + f'return r.{getter};'
    for axis,value in [('U','0.75f'),('U2','0.125f'),('V','0.25f'),('V2','0.875f')]:
        start=START+f'var r=new Sprite(t,2,3,6,4); r.set{axis}({value}); '
        for getter in ('getRegionWidth()','getRegionHeight()',*(f'getVertices()[{i}]' for i in (3,4,8,9,13,14,18,19))):
            yield SPRITE,f'set{axis}(float)',start+'return r.'+getter+';'


def scroll():
    for owner,name,edit in [(REGION,'TextureRegion',''),(SPRITE,'Sprite','r.setSize(33,28); r.rotate90(true); ')]:
        for amounts in ('0,0','-0.75f,0','0,1.25f','2.375f,-1.125f'):
            start=START+f'var r=new {name}(t,3,5,8,4); r.flip(true,false); '+edit+f'r.scroll({amounts}); '
            for getter in GETTERS:
                yield owner,'scroll(float,float)',start+f'return r.{getter};'
            if owner==SPRITE:
                for i in (3,4,8,9,13,14,18,19):
                    yield owner,'scroll(float,float)',start+f'return r.getVertices()[{i}];'


def split():
    for types,call in [('int,int','source.split('),(TEX+',int,int','TextureRegion.split(t,')]:
        signature=f'split({types})'
        for tw,th in [(6,4),(4,3),(10,8)]:
            start=START+SOURCE+f'var grid={call}{tw},{th}); var row=grid[grid.length-1]; var last=row[row.length-1]; '
            for expr in ('grid.length','row.length','last.getTexture()==t','last.getRegionX()',
                         'last.getRegionY()', 'last.getRegionWidth()', 'last.getRegionHeight()'):
                yield REGION,signature,start+f'return {expr};'
        for params in ('5,30','0,2','-2,3'):
            yield REGION,signature,START+SOURCE+f'try {{ return {call}{params}).length; }} catch (Exception e) {{ return -1; }}'


def fixtures():
    yield from constructors()
    yield from edits()
    yield from scroll()
    yield from split()


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'regionCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object regionCase{i}() {{ var trace=new TextureTrace(); trace.prepare(); {body} }}\n'
        else:
            body=re.sub(r'(?<=\d)f\b','',body).replace('var ','const ').replace('catch (Exception e)','catch (e)')
            yield f'function regionCase{i}() {{ const trace=new TextureTrace(); trace.prepare(); {body} }}\n'
