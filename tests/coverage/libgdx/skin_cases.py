"""Compare typed skin resources and widget style selection with libGDX 1.14.2."""
import atlas_cases
import drawable_cases
import re
from button_cases import SCENE, DRAWABLE

UI = SCENE + 'ui.'
OWNER = UI + 'Skin'
TILE = SCENE+'utils.TiledDrawable'
ACTOR = SCENE + 'Actor'
NAMED = 'java.lang.String,java.lang.Class'
START = 'var s=new Skin(); var c=new Color(1,0,0,1); var d=new BaseDrawable(); '
COLORS = START + 's.add("default",c); s.add("red",d,Drawable.class); '


def resources():
    yield '<init>()', START + 'return s.getAll(Color.class)==null;'
    for name in ('default','red','unknown'):
        for cls in ('Color','Drawable','BaseDrawable'):
            for method, result in [('has',''),('optional','!=null')]:
                yield f'{method}({NAMED})', COLORS + f'return s.{method}("{name}",{cls}.class){result};'
    yield 'add(java.lang.String,java.lang.Object)', COLORS + 'return s.getColor("default")==c;'
    yield 'add(java.lang.String,java.lang.Object)', START + 'var st=new TextButtonStyle(); s.add("a",st); return s.has("a",TextButtonStyle.class) && !s.has("a",ButtonStyle.class);'
    yield 'add(java.lang.String,java.lang.Object,java.lang.Class)', COLORS + 'return s.getDrawable("red")==d && !s.has("red",BaseDrawable.class);'
    yield 'get(java.lang.Class)', COLORS + 'return s.get(Color.class)==c;'
    yield 'getColor(java.lang.String)', COLORS + 's.add("red",c); return s.getColor("red")==c;'
    yield 'getDrawable(java.lang.String)', COLORS + 's.add("red",c); return s.getDrawable("red")==d;'
    yield 'getAll(java.lang.Class)', COLORS + 'var items=s.getAll(Color.class); s.add("red",c); return items.size;'
    yield 'getAll(java.lang.Class)', COLORS + 'var items=s.getAll(Color.class); items.remove("default"); return s.has("default",Color.class);'
    yield f'remove({NAMED})', COLORS + 's.add("red",c); s.remove("red",Drawable.class); return s.has("red",Color.class) && !s.has("red",Drawable.class);'
    yield f'get({NAMED})', COLORS + 's.add("default",new Color()); return s.get("default",Color.class)==c;'
    yield f'get({NAMED})', START + 'try { s.get("missing",Color.class); } catch (Exception e) { return e.getMessage(); } return "accepted";'
    for value in ('c','new Color(1,0,0,1)','d'):
        yield 'find(java.lang.Object)', COLORS + f'return s.find({value});'
    for scale in ('0','0.5f','2','-1'):
        run = START + f'd.setMinSize(8,9); d.setPadding(1,2,3,4); s.setScale({scale}); s.scale(d); '
        yield 'setScale(float)', run + 'return d.getMinWidth();'
        for field in ('MinHeight','LeftWidth','RightWidth','TopHeight','BottomHeight'):
            yield f'scale({DRAWABLE})', run + f'return d.get{field}();'
    styles = (START + 'var on=new ButtonStyle(); var off=new ButtonStyle(); s.add("on",on); '
              's.add("on-disabled",off); var b=new Button(on); ')
    for method,kind in [('setEnabled',UI+'Styleable'),('setEnabledReflection',ACTOR)]:
        for edit in ('',f's.{method}(b,true);'):
            yield f'{method}({kind},boolean)', styles + f's.{method}(b,false); '+ edit + 'return b.getStyle()==off;'


def widgets():
    for name, types, values, init in [
            ('Button','','','new ButtonStyle()'), ('Button',ACTOR+',','new Actor(),','new ButtonStyle()'),
            ('Touchpad','float,','3,','new TouchpadStyle()'), ('ScrollPane',ACTOR+',','new Actor(),','new ScrollPaneStyle()'),
            ('SplitPane',ACTOR+','+ACTOR+',boolean,','new Actor(),new Actor(),VERT,','new SplitPaneStyle(d)'),
            ('ProgressBar','float,float,float,boolean,','0,10,1,VERT,','new ProgressBarStyle(d,d)')]:
        for vertical in (['true','false'] if 'VERT' in values else ['false']):
            default = 'default'
            if 'VERT' in values:
                default += '-vertical' if vertical=='true' else '-horizontal'
            for extra, arg, key in [('', '', default), (',java.lang.String', ',"accent"', 'accent')]:
                run = START + f'var primary={init}; var alt={init}; s.add("{default}",primary); s.add("accent",alt); '
                run += f'var w=new {name}({values.replace("VERT",vertical)}s{arg}); '
                signature = f'<init>({types}{OWNER}{extra})'
                yield UI+name, signature, run + f'return w.getStyle()==s.get("{key}",{name}Style.class);'
                if name=='Button':
                    yield UI+name, signature, run + 'return w.getSkin()==s;'


def regions():
    book = ('var trace=new TextureTrace(); trace.prepare(); ' + atlas_cases.BOOK +
            'var a=atlas.addRegion("icon",t,1,2,8,6); a.index=0; '
            'var b=atlas.addRegion("icon",t,2,3,9,5); b.index=1; '
            'var c=atlas.addRegion("icon",t,3,4,10,4); c.index=3; '
            'var d=atlas.addRegion("plain",t,0,0,1,1); d.index=-1; ')
    with_atlas = book + 'var s=new Skin(atlas); '
    added = book + 'var s=new Skin(); s.addRegions(atlas); '
    yield f'<init>({atlas_cases.ATLAS})', with_atlas + 'return s.getRegion("icon_0")==a;'
    for setup in (with_atlas, added):
        yield 'getAtlas()', setup + 'return s.getAtlas()==atlas;'
        for expr in ['items==null ? -1 : items.size','items!=null && items.get(1)==b',
                     's.getRegions("plain")==null','s.getRegions("missing")==null']:
            yield 'getRegions(java.lang.String)', setup + f'var items=s.getRegions("icon"); return {expr};'
    for name, obj in [('icon_0','a'),('icon_1','b'),('icon_3','c'),('plain','d')]:
        yield f'addRegions({atlas_cases.ATLAS})', added + f'return s.get("{name}",TextureRegion.class)=={obj};'
    texture = book + 'var s=new Skin(); s.add("page",t,Texture.class); '
    for expr in ['s.getRegion("page").getRegionWidth()', 's.getRegion("page").getTexture()==t',
                 's.getRegion("page")==s.optional("page",TextureRegion.class)']:
        yield 'getRegion(java.lang.String)', texture + f'return {expr};'
    yield f'get({NAMED})', texture + 'return s.get("page",TextureRegion.class).getRegionHeight();'
    yield 'getRegion(java.lang.String)', START + 'try { s.getRegion("missing"); } catch (Exception e) { return e.getMessage(); } return "accepted";'


def drawables():
    start = 'var trace=new TextureTrace(); trace.prepare(); ' + drawable_cases.START + 'var skin=new Skin(); '
    for cls, _, obj, kind in drawable_cases.SETUP:
        setup = start + f'var d=new {cls}({obj}); d.setName("card"); d.setPadding(7); skin.add("x",d,Drawable.class); '
        for target, value in [('java.lang.String','"x"'), (DRAWABLE,'d')]:
            for suffix, arg in [('', ''), (',com.badlogic.gdx.graphics.Color', ',c'),
                                (',float,float,float,float', ',1,0.5f,0,1')]:
                call = setup + f'var copy=skin.newDrawable({value}{arg}); d.setPadding(99); '
                for expr in ('copy!=d && skin.getDrawable("x")==d','copy.getLeftWidth()','copy.toString()'):
                    yield f'newDrawable({target}{suffix})', call + f'return {expr};'
        direct = start + f'skin.add("item",{obj},{kind.split(".")[-1]}.class); skin.setScale(2); '
        for expr in ('getMinWidth()', 'getMinHeight()', 'getLeftWidth()', 'toString()'):
            yield 'getDrawable(java.lang.String)', direct + f'return skin.getDrawable("item").{expr};'
    for method, kind, dims in [('getPatch','NinePatch',['TotalWidth','TotalHeight']),('getSprite','Sprite',['Width','Height'])]:
        for scale in ('0.5f','1','2'):
            setup = start + f'skin.add("icon",r,TextureRegion.class); skin.setScale({scale}); var item=skin.{method}("icon"); '
            for dim in dims:
                yield method+'(java.lang.String)', setup + f'return item.get{dim}();'
            yield method+'(java.lang.String)', setup + f'return item==skin.get("icon",{kind}.class);'
    for region in (atlas_cases.TRIM, atlas_cases.REG + 'r.originalWidth=13; r.originalHeight=9; '):
        setup = ('var trace=new TextureTrace(); trace.prepare(); ' + region +
                 'var skin=new Skin(); skin.setScale(2); skin.add("trim",r,TextureRegion.class); ')
        for expr in ('getMinWidth()', 'getMinHeight()', 'getLeftWidth()', 'getBottomHeight()'):
            yield 'getDrawable(java.lang.String)', setup + f'return skin.getDrawable("trim").{expr};'
    for method in ['getDrawable','getPatch','getSprite']:
        yield method+'(java.lang.String)', START + 'try { s.'+method+'("missing"); } catch (Exception e) { return e.getMessage(); } return "accepted";'


def backgrounds():
    setup = COLORS + 'd.setMinSize(9,5); d.setPadding(2,4,6,8); '
    table = setup + 'var t=new Table(s); '
    yield UI+'Table',f'<init>({OWNER})',table+'return t.getSkin()==s;'
    yield UI+'Table',f'setSkin({OWNER})',setup+'var t=new Table(); t.setSkin(s); t.setBackground("red"); return t.getBackground()==d;'
    for method in ('background','setBackground'):
        for expr in ['t.getBackground()==d','t.getPadLeft()','t.getPadTop()']:
            yield UI+'Table',method+'(java.lang.String)',table+f't.{method}("red"); return {expr};'
    for expr in ['w.getDrawable()==d','w.getPrefWidth()','w.getHeight()']:
        yield UI+'Image',f'<init>({OWNER},java.lang.String)',setup+f'var w=new Image(s,"red"); return {expr};'


def tiles():
    patch = drawable_cases.patch
    start = 'var trace=new TextureTrace(); trace.prepare(); ' + patch.BASE
    tile = start + 'var d=new TiledDrawable(r); '
    yield TILE,'<init>()','var d=new TiledDrawable(); return d.getRegion()==null;'
    yield TILE,f'<init>({patch.REGION})',tile+'return d.getRegion()==r && d.getMinWidth()==16;'
    yield TILE,f'<init>({SCENE}utils.TextureRegionDrawable)',start+'var src=new TextureRegionDrawable(r); src.setPadding(5); var d=new TiledDrawable(src); src.setPadding(1); return d.getLeftWidth();'
    for field, typ, value in [('Align','int','18'),('Scale','float','0.5f')]:
        yield TILE,f'get{field}()',tile+f'return d.get{field}();'
        yield TILE,f'set{field}({typ})',tile+f'd.set{field}({value}); return d.get{field}();'
    yield TILE,'getColor()',tile+'d.getColor().set(c); return d.getColor().toString();'
    for expr in ['q.getColor().toString()', 'q.getLeftWidth()', 'q.getScale()', 'q.getAlign()', 'q.getRegion()==r']:
        yield TILE,f'tint({patch.COLOR})',tile+'d.setPadding(7); d.setScale(2); d.setAlign(1); var q=d.tint(c); c.set(0,0,0,0); '+f'return {expr};'
    for expr in ['item.getName()', 'item.getScale()', 'item.getMinWidth()', 'item==s.getTiledDrawable("tile")']:
        yield OWNER,'getTiledDrawable(java.lang.String)',start+'var s=new Skin(); s.add("tile",r,TextureRegion.class); s.setScale(2); var item=s.getTiledDrawable("tile"); '+f'return {expr};'
    setup = tile + drawable_cases.BATCH + 'trace.log=""; '
    for align in (1,12,18,10,20,8,2):
        for w,h,scale in [(37,19,'1'),(7,5,'1'),(25,12,'0.5f')]:
            call = setup + f'd.setAlign({align}); d.setScale({scale}); d.getColor().set(c); d.draw(b,3,4,{w},{h}); '
            yield TILE,f'draw({patch.BATCH},float,float,float,float)',call+'return trace.log+"/"+b.getColor().toString();'
            static = setup + f'TiledDrawable.draw(b,r,3,4,{w},{h},{scale},{align}); '
            yield TILE,f'draw({patch.BATCH},{patch.REGION},float,float,float,float,float,int)',static+'return trace.log;'
    yield TILE,'draw('+patch.BATCH+',float'*9+')',setup+'try { d.draw(b,1,2,3,4,5,6,7,8,9); } catch (Exception e) { return true; } return false;'


def fixtures():
    for method,body in resources():
        yield OWNER, method, body
    yield from widgets()
    yield from backgrounds()
    yield from tiles()
    for method,body in drawables():
        yield OWNER,method,body
    for method,body in regions():
        yield OWNER, method, body


def type_checks():
    yield OWNER, '@type', 'skinIdentity()'
    yield TILE, '@type', 'tileIdentity()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'skinCase{i}()'


def helpers(language):
    if language=='java':
        yield (f'static Object skinIdentity() {{ {START} Object wide=s; Object other=d; '
               'if (!(wide instanceof Skin) || other instanceof Skin) return false; '
               'var alias=(Skin)wide; alias.add("r",c); return s.getColor("r")==c; }\n')
    else:
        yield (f'function skinIdentity() {{ {START} const wide:unknown=s; '
               'if (!ClassReflection.isInstance(Skin,wide) || ClassReflection.isInstance(Skin,d)) return false; '
               'const alias=wide as Skin; alias.add("r",c); return s.getColor("r")==c; }\n')
    if language=='java':
        yield 'static Object tileIdentity() { var d=new TiledDrawable(); Object wide=d; Object other=new TextureRegionDrawable(); if (!(wide instanceof TiledDrawable) || other instanceof TiledDrawable) return false; var alias=(TiledDrawable)wide; alias.setScale(3); return d.getScale()==3; }\n'
    else:
        yield 'function tileIdentity() { var d=new TiledDrawable(); const wide:unknown=d; const other=new TextureRegionDrawable(); if (!ClassReflection.isInstance(TiledDrawable,wide) || ClassReflection.isInstance(TiledDrawable,other)) return false; const alias=wide as TiledDrawable; alias.setScale(3); return d.getScale()==3; }\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object skinCase{i}() {{ {body} }}\n'
        else:
            body=re.sub(r'(?<=\d)f\b','',body).replace('.class','').replace('catch (Exception e)','catch (e)').replace('e.getMessage()', '(e as Error).message')
            body=body.replace('new String[]{"split","pad"}', '["split","pad"]').replace('new int[][]{{','[[').replace('},{','],[').replace('}};',']];')
            yield f'function skinCase{i}() {{ {body} }}\n'
