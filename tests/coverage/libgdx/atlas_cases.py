"""In-memory atlas pages, trimmed sprite coordinates and split metadata."""
import re

import texture_cases as textures

PACKAGE = textures.G+'g2d.'
ATLAS = PACKAGE+'TextureAtlas'
DATA = ATLAS+'$TextureAtlasData'
REGION = ATLAS+'$AtlasRegion'
SPRITE = ATLAS+'$AtlasSprite'
BASE = PACKAGE+'TextureRegion'
IMPORTS = [(name.replace('$','.'),'contracts.c') for name in (ATLAS,DATA,REGION,SPRITE)] + textures.IMPORTS
IMPORTS += [(DATA.replace('$','.')+'.'+name, 'records.c') for name in ('Page','Region')]
IMPORTS += [(name,'records.c') for name in (PACKAGE+'BitmapFont.BitmapFontData',PACKAGE+'BitmapFont.Glyph')]
imports = textures.imports
REG = textures.START+'var r=new AtlasRegion(t,3,2,8,6); '
TRIM = REG+('r.name="chip"; r.index=2; r.offsetX=3; r.offsetY=1.5f; r.originalWidth=14; r.originalHeight=11; '
            'r.degrees=90; r.names=new String[]{"split","pad"}; r.values=new int[][]{{1,2,3,1},{4,5,6,7}}; ')
SPR = TRIM+'var s=new AtlasSprite(r); '
BOOK = textures.START+'var atlas=new TextureAtlas(); '
ITEMS = BOOK+('var a=atlas.addRegion("box",t,1,2,8,6); a.index=3; var b=atlas.addRegion("box",new TextureRegion(t,2,1,10,5)); '
              'b.index=5; b.originalWidth=14; b.offsetX=3; var c=atlas.addRegion("other",t,4,2,3,2); c.rotate=true; ')
PAGE = textures.START+('var data=new TextureAtlasData(); var page=new Page(); page.texture=t; page.minFilter=TextureFilter.Linear; '
                       'page.uWrap=TextureWrap.Repeat; data.getPages().add(page); var e=new Region(); e.page=page; e.name="tile"; '
                       'e.width=8; e.height=5; e.originalWidth=12; e.originalHeight=11; e.offsetX=2; e.offsetY=1; e.rotate=true; '
                       'e.flip=true; e.index=7; e.degrees=90; data.getRegions().add(e); ')


def regions():
    for kind,setup in [(textures.TEX+',int,int,int,int', REG), (BASE,textures.START+'var r=new AtlasRegion(new TextureRegion(t,3,2,8,6)); ')]:
        for expr in ('r.packedWidth','r.originalHeight','r.index','r.getU()','r.getTexture()==t','r.rotate'):
            yield f'<init>({kind})',setup+'return '+expr+';'
    for field in ('name','degrees','rotate','index','packedWidth','packedHeight','originalWidth','originalHeight','offsetX','offsetY','names','values'):
        setup=TRIM+'r.rotate=true; '
        yield f'<init>({REGION})',setup+f'var other=new AtlasRegion(r); return other.{field}==r.{field};'
        expr={'names':'names[1]','values':'values[0][2]'}.get(field,field)
        yield field,setup+f'return r.{expr};'
    for key in ('split','pad','missing'):
        yield 'findValue(java.lang.String)',TRIM+f'var match=r.findValue("{key}"); return match==null ? -1 : match[2];'
    yield 'toString()',TRIM+'return r.toString();'
    for rotate in ('true','false'):
        setup=TRIM+f'r.rotate={rotate}; '
        for axis in ('Height','Width'):
            method='getRotatedPacked'+axis+'()'
            yield method,setup+f'return r.{method};'
        for flags in ('true,false','false,true','true,true'):
            for expr in ('offsetX','offsetY','getU()','getV()'):
                yield 'flip(boolean,boolean)',setup+f'r.flip({flags}); return r.{expr};'


def sprites():
    for rotate in ('true','false'):
        setup=TRIM+f'r.rotate={rotate}; var s=new AtlasSprite(r); '
        for expr in ('s.getAtlasRegion()!=r','s.getTexture()==t','s.getWidth()','s.getOriginY()','s.getVertices()[3]'):
            yield f'<init>({REGION})',setup+'return '+expr+';'
        for expr in ('other.getAtlasRegion()==s.getAtlasRegion()','other.getVertices()!=s.getVertices()','other.getWidth()','other.getOriginX()'):
            yield f'<init>({SPRITE})',setup+'s.setBounds(2,3,28,33); var other=new AtlasSprite(s); return '+expr+';'
        for method in ('getX','getY','getWidth','getHeight','getOriginX','getOriginY','getWidthRatio','getHeightRatio','toString'):
            yield method+'()',setup+f's.setBounds(2,3,28,33); return s.{method}();'
        yield 'getAtlasRegion()',setup+'s.setSize(28,33); return s.getAtlasRegion().offsetY;'
        for name,args in [('setBounds','-6,5,28,33'),('setSize','21,22'),('setPosition','-3,5'),('setX','7'),('setY','9'),('setOrigin','4,7'),('setOriginCenter','')]:
            signature=name+'('+','.join(['float']*len(args.split(',')) if args else [])+')'
            for expr in ('getX()','getY()','getOriginX()','getOriginY()','getVertices()[10]','getVertices()[11]'):
                yield signature,setup+f's.setPosition(2,3); s.{name}({args}); return s.{expr};'
        for method,args in [('flip','true,false'), ('flip','false,true'), ('rotate90','true'), ('rotate90','false')]:
            signature=method+('(boolean)' if method=='rotate90' else '(boolean,boolean)')
            for expr in ('getX()','getY()','getAtlasRegion().offsetX','getAtlasRegion().offsetY','getOriginX()','getOriginY()','getVertices()[3]','getVertices()[4]'):
                yield signature,setup+f's.setBounds(2,3,28,22); s.{method}({args}); return s.{expr};'


def books():
    yield '<init>()','var atlas=new TextureAtlas(); return atlas.getRegions()!=new TextureAtlas().getRegions();'
    for signature,init in [(f'<init>({DATA})','var atlas=new TextureAtlas(data); '),(f'load({DATA})','var atlas=new TextureAtlas(); atlas.load(data); ')]:
        for expr in ('atlas.getTextures().contains(t)','atlas.getRegions().size','t.getMinFilter().name()','t.getUWrap().name()',
                     'a.index','a.name','a.offsetY','a.rotate','a.degrees','a.packedWidth','a.packedHeight','a.isFlipY()','trace.log'):
            yield signature,PAGE+init+'var a=atlas.getRegions().first(); return '+expr+';'
    for kind,args in [(textures.TEX+',int,int,int,int','t,1,2,8,6'),(BASE,'new TextureRegion(t,1,2,8,6)')]:
        for expr in ('atlas.getRegions().first()==a','atlas.getTextures().contains(t)','a.packedHeight','a.name'):
            yield f'addRegion(java.lang.String,{kind})',BOOK+f'var a=atlas.addRegion("chip",{args}); return {expr};'
    yield 'getRegions()',ITEMS+'return atlas.getRegions().get(1)==b;'
    yield 'getTextures()',ITEMS+'return atlas.getTextures().size;'
    for args,ref in [('"box"','a'),('"box",5','b'),('"box",0','null'),('"missing"','null'),('"other"','c')]:
        sig='(java.lang.String'+(',int' if ',' in args else '')+')'
        yield 'findRegion'+sig,ITEMS+f'return atlas.findRegion({args})=={ref};'
        for key in ('getWidth()','getHeight()','getVertices()[3]'):
            yield 'createSprite'+sig,ITEMS+f'var result=atlas.createSprite({args}); return result==null ? -1 : result.{key};'
    for key in ('size','get(0)!=a','get(1).offsetX','get(1).index'):
        yield 'findRegions(java.lang.String)',ITEMS+f'return atlas.findRegions("box").{key};'
    for args in ('','"box"'):
        for key in ('size','get(0).getWidth()','get(1).getWidth()','peek().getHeight()'):
            yield 'createSprites('+('java.lang.String' if args else '')+')',ITEMS+f'return atlas.createSprites({args}).{key};'
    setup=ITEMS+'a.names=new String[]{"split","pad"}; a.values=new int[][]{{1,2,3,1},{4,5,6,7}}; '
    for key in ('getLeftWidth()','getRightWidth()','getTopHeight()','getBottomHeight()','getPadLeft()','getPadRight()','getPadTop()','getPadBottom()'):
        yield 'createPatch(java.lang.String)',setup+f'var patch=atlas.createPatch("box"); return patch==null ? -1 : patch.{key};'
    yield 'createPatch(java.lang.String)',ITEMS+'return atlas.createPatch("missing")==null;'
    yield 'createPatch(java.lang.String)',ITEMS+'try {atlas.createPatch("box"); return "returned";} catch(Exception e){return e.getMessage();}'
    for expr in ('trace.log','atlas.getTextures().size','atlas.getRegions().size','t.getTextureObjectHandle()'):
        yield 'dispose()',ITEMS+'atlas.dispose(); atlas.dispose(); return '+expr+';'


def fixtures():
    for owner,group in [(ATLAS,books),(REGION,regions),(SPRITE,sprites)]:
        for method,body in group():
            yield owner,method,body
    yield DATA,'<init>()','var data=new TextureAtlasData(); return data.getPages()!=new TextureAtlasData().getPages();'
    yield DATA+'$Page','texture',PAGE+'return data.getPages().first().texture==t;'
    yield DATA+'$Page','texture',PAGE+'page.texture=null; return e.page.texture==null;'
    yield DATA,'getPages()',PAGE+'return data.getPages().first()==page;'
    yield DATA,'getRegions()',PAGE+'return data.getRegions().first()==e;'
    for key in ('width','height','xoffset','yoffset','u','v','u2','v2'):
        yield PACKAGE+'BitmapFont$BitmapFontData',f'setGlyphRegion({PACKAGE}BitmapFont$Glyph,{BASE})',TRIM+('var d=new BitmapFontData(); var g=new Glyph(); g.width=15; g.height=12; d.setGlyphRegion(g,r); return g.'+key+';')


def type_checks():
    for owner in (ATLAS,REGION,SPRITE,DATA,DATA+'$Page',DATA+'$Region'):
        yield owner,'@type','atlasIdentity'+owner.split('$')[-1].split('.')[-1]+'()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'atlasCase{i}()'


def helpers(language):
    def helper(expr,body):
        body='var trace=new TextureTrace(); trace.prepare(); '+body
        if language=='java':
            return f'static Object {expr} {{ {body} }}\n'
        body=re.sub(r'(?<=\d)f\b','',body).replace('var ','const ')
        body=re.sub(r'new String\[\]\{([^}]+)\}',r'[\1]',body).replace('new int[][]{{','[[').replace('},{','],[').replace('}};',']];')
        body=body.replace('catch(Exception e)','catch(e)').replace('e.getMessage()','(e as Error).message')
        return f'function {expr} {{ {body} }}\n'
    for (owner,_,expr),(setup,obj,action) in zip(type_checks(),[(BOOK,'atlas','alias.addRegion("x",t,1,2,3,4); return atlas.getRegions().size;'),
            (REG,'r','alias.index=6; return r.index;'),(SPR,'s','alias.setX(4); return s.getX();'),
            (PAGE,'data','alias.getPages().clear(); return data.getPages().size;'),
            (PAGE,'page','alias.width=38; return page.width;'),(PAGE,'e','alias.left=13; return e.left;')],strict=True):
        name=owner.split('$')[-1].split('.')[-1]
        if language=='java':
            check=f'Object item={obj}; Object other=t; if(!(item instanceof {name}) || other instanceof {name})return -1; {name} alias=({name})item; '
        else:
            check=f'const item:unknown={obj}; if(!ClassReflection.isInstance({name},item) || ClassReflection.isInstance({name},t))return -1; const alias=item as {name}; '
        yield helper(expr,setup+check+action)
    for i,(_,_,body) in enumerate(fixtures()):
        yield helper(f'atlasCase{i}()',body)
