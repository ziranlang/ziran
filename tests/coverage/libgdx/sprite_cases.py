"""Sprite vertices, texture-coordinate permutations, colors and cached bounds."""
import re

OWNER = 'com.badlogic.gdx.graphics.g2d.Sprite'
COLOR = 'com.badlogic.gdx.graphics.Color'
IMPORTS = [(OWNER,'contracts.c'), (COLOR,'color.c')]
NEW = 'var s = new Sprite(); '
START = NEW+'s.setBounds(-3,8,12,9); s.setOrigin(2,3); '
POINTS = (0,1,5,6,10,11,15,16)


def transforms():
    for field in ('X','Y','Width','Height','OriginX','OriginY','ScaleX','ScaleY','Rotation','PackedColor'):
        method = 'get'+field+'()'
        yield '<init>()',NEW+'return s.'+method+';'
        yield method,START+'s.setRotation(25); s.setScale(-2,0.75f); s.setColor(0.25f,1,0,1); return s.'+method+';'
    edits = [('setBounds','2,-6,9,8'),('setSize','13,11'),('setPosition','8,3'),('setOriginBasedPosition','9,-4'),
             ('setCenter','-4,11'),('setCenterX','-5'),('setCenterY','3'),('setX','-7'),('setY','6'),
             ('translate','2,5'),('translateX','7'),('translateY','-3'),('setOrigin','2,8'),('setOriginCenter',''),
             ('setRotation','-30'),('rotate','15'),('setScale','3'),('setScale','-2,0.5f'),('scale','0.75f')]
    for name,args in edits:
        signature = name+'('+','.join(['float']*(1+args.count(',') if args else 0))+')'
        for initial in ('','s.setRotation(45); s.setScale(1.5f,-2); '):
            change=START+initial+f'var v=s.getVertices(); s.{name}({args}); '
            for index in (0,1,10,11):
                yield signature,change+f'return s.getVertices()[{index}];'
            for index in (0,11):
                yield signature,change+f'return v[{index}];'
            if name.startswith('setOrigin'):
                for axis in 'XY':
                    yield signature,change+f'return s.getOrigin{axis}();'
    for rotation in (0,30,-90,180,411):
        start = START+f's.rotate({rotation}); s.setScale(2,-0.25f); '
        for index in POINTS:
            yield 'getVertices()',start+f'return s.getVertices()[{index}];'
        for field in ('x','y','width','height'):
            yield 'getBoundingRectangle()',start+f'return s.getBoundingRectangle().{field};'
    yield 'getBoundingRectangle()',START+'var b=s.getBoundingRectangle(); s.translate(2,4); return b==s.getBoundingRectangle() ? b.x : -100;'
    yield 'getVertices()',START+'var v=s.getVertices(); v[0]=-91; return s.getVertices()[0];'


def colors_and_copy():
    tint='new Color(0.25f,0.75f,0.125f,1)'
    for signature,edit in [('setAlpha(float)','setAlpha(0.5f)'),('setColor('+COLOR+')',f'setColor({tint})'),
                           ('setColor(float,float,float,float)','setColor(0.75f,1,0,0.9f)'),('setPackedColor(float)',f'setPackedColor({tint}.toFloatBits())'),
                           ('setPackedColor(float)','setPackedColor(0)')]:
        setup = START+'s.'+edit+'; '
        for expr in ('getColor().toString()', 'getColor().a', 'getPackedColor()', 'getVertices()[2]', 'getVertices()[17]'):
            yield signature,setup+'return s.'+expr+';'
    yield 'getColor()',START+'s.getColor().set(1,0,0,1); return s.getColor().toString();'
    yield 'getPackedColor()',START+'s.setAlpha(0.75f); return s.getPackedColor()==s.getVertices()[7] ? 1 : 0;'
    for sig,edit in [('<init>('+OWNER+')','var b=new Sprite(s); '),('set('+OWNER+')','var b=new Sprite(); b.setAlpha(0.3f); b.set(s); ')]:
        setup=START+'s.rotate(32); s.setScale(1.5f,2); s.setColor(0,0.5f,1,1); s.getVertices(); '+edit+'s.setAlpha(0); s.setX(99); '
        for expr in ('getX()', 'getWidth()', 'getScaleX()', 'getOriginY()', 'getRotation()', 'getColor().toString()', 'getVertices()[6]', 'getVertices()[7]', 'getPackedColor()'):
            yield sig,setup+'return b.'+expr+';'
    yield 'set('+OWNER+')',START+'try { s.set(null); } catch (Exception e) { return e.getMessage(); } return "accepted";'


def uv():
    # Give each corner distinct coordinates on the live array. No GPU needed.
    setup=START+'var v=s.getVertices(); '+''.join(f'v[{i}]={i}; ' for i in (3,4,8,9,13,14,18,19))
    for name in ('rotate90','flip','setFlip'):
        for args in (('true','false') if name=='rotate90' else ('true,false','false,true','true,true')):
            sig=name+'('+('boolean' if name=='rotate90' else 'boolean,boolean')+')'
            for i in (3,4,8,9,13,14,18,19):
                yield sig,setup+f's.{name}({args}); return s.getVertices()[{i}];'


def fixtures():
    for group in (transforms,colors_and_copy,uv):
        for method,body in group():
            yield OWNER,method,body


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'spriteCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object spriteCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('catch (Exception e)','catch (e)').replace('e.getMessage()','(e as Error).message')
            body=re.sub(r'(?<=\d)f\b','',body)
            yield f'function spriteCase{i}() {{ {body} }}\n'
