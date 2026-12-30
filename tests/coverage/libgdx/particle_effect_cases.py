"""2D particle simulation, effect files, pooled effects and ParticleEffectActor."""
from pathlib import Path
import re
import batch_cases
from label_cases import ts as convert
from particle_cases import EMITTER, VALUES, owner

ROOT = Path(__file__).resolve().parents[3]
G2 = 'com.badlogic.gdx.graphics.g2d.'
EFFECT, POOL, BATCH, ATLAS = (G2+name for name in ('ParticleEffect', 'ParticleEffectPool', 'Batch', 'TextureAtlas'))
POOLED, PARTICLE = POOL+'$PooledEffect', EMITTER+'$Particle'
ACTOR = 'com.badlogic.gdx.scenes.scene2d.ui.ParticleEffectActor'
ARRAY, READER, WRITER = 'com.badlogic.gdx.utils.Array', 'java.io.BufferedReader', 'java.io.Writer'
IMPORTS = [EFFECT, POOL, POOL+'.PooledEffect', EMITTER+'.Particle', ACTOR]
START, END = batch_cases.TRACE + batch_cases.IMAGES + 'MathUtils.random.setSeed(81); ', batch_cases.END
SPRITES = 'var s1=new Sprite(t); var s2=new Sprite(region); var s3=new Sprite(region2); s2.setOrigin(1,2); '
MAKE = ('var a=new ParticleEmitter(); a.setMaxParticleCount(4); a.getSprites().add(s1); a.getSprites().add(s2); a.getSprites().add(s3); '
        'a.setPosition(20,30); a.getDuration().setLow(600); a.getLife().setHigh(300,500); a.getEmission().setHigh(12); '
        'a.getXScale().setHigh(10,16); a.getTransparency().setHigh(1); ')
EMIT = START + SPRITES + MAKE
SPEED = 'a.getVelocity().setActive(true); a.getVelocity().setLow(20,40); a.getVelocity().setHigh(60,90); '
AIM = 'a.getAngle().setActive(true); a.getAngle().setLow(10,20); a.getAngle().setHigh(80,100); '
CURVE = '.setTimeline(new float[]{0,0.5f,1}); a.get%s().setScaling(new float[]{0,1,0.25f}); '


def curve(key):
    return f'a.get{key}()' + CURVE % key


def force(key, low='-9,4', high='30,70'):
    return f'a.get{key}().setActive(true); a.get{key}().setLow({low}); a.get{key}().setHigh({high}); '


def shape(name, more=''):
    return f'a.getSpawnShape().setShape(SpawnShape.{name}); a.getSpawnWidth().setHigh(30,40); a.getSpawnHeight().setHigh(10,24); ' + more


CONFIGS = {
    'plain': '',
    'speed': SPEED,
    'aim': SPEED + AIM,
    'curve': SPEED + AIM + curve('Velocity') + curve('Angle'),
    'forces': SPEED + force('Wind') + force('Gravity') + curve('Wind') + curve('Gravity'),
    'still': force('Wind') + AIM,
    'turn': force('Rotation') + curve('Rotation'),
    'steady': force('Rotation'),
    'aligned': SPEED + AIM + force('Rotation') + 'a.setAligned(true); ',
    'alignedCurve': SPEED + AIM + curve('Angle') + force('Rotation') + curve('Rotation') + 'a.setAligned(true); ',
    'alignedTurn': SPEED + AIM + force('Rotation') + curve('Rotation') + 'a.setAligned(true); ',
    'grow': curve('XScale'),
    'tall': force('YScale', '3,4', '20,30') + curve('YScale'),
    'tint': 'a.getTint().setTimeline(new float[]{0,0.4f,1}); a.getTint().setColors(new float[]{1,0,0,0,1,0.5f,0.25f,0.5f,1}); ' + curve('Transparency'),
    'premultiplied': 'a.setPremultipliedAlpha(true); a.setAdditive(false); a.getTransparency().setLow(0.25f,0.5f); ' + curve('Transparency'),
    'glow': 'a.setPremultipliedAlpha(true); a.getTransparency().setHigh(0.5f); ',
    'opaque': 'a.setAdditive(false); ',
    'untidy': 'a.setCleansUpBlendFunction(false); ',
    'line': shape('line'),
    'upright': shape('line', 'a.getSpawnWidth().setHigh(0); '),
    'square': shape('square', 'a.getSpawnWidth().setLow(4,5); ' + curve('SpawnWidth')),
    'ellipse': shape('ellipse'),
    'edges': SPEED + shape('ellipse', 'a.getSpawnShape().setEdges(true); '),
    'top': SPEED + shape('ellipse', 'a.getSpawnShape().setEdges(true); a.getSpawnShape().setSide(SpawnEllipseSide.top); '),
    'bottom': SPEED + AIM + curve('Angle') + shape('ellipse', 'a.getSpawnShape().setEdges(true); a.getSpawnShape().setSide(SpawnEllipseSide.bottom); '),
    'flat': shape('ellipse', 'a.getSpawnHeight().setHigh(0); '),
    'offset': 'a.getXOffsetValue().setActive(true); a.getXOffsetValue().setLow(-8,8); a.getYOffsetValue().setActive(true); a.getYOffsetValue().setLow(3); ',
    'late': SPEED + force('LifeOffset', '50,90', '100,200'),
    'lateOver': SPEED + force('LifeOffset', '900', '900'),
    'independent': 'a.getLife().setIndependent(true); a.getLifeOffset().setIndependent(true); ' .replace('a.getLife().', '((IndependentScaledNumericValue)a.getLife()).').replace('a.getLifeOffset().', '((IndependentScaledNumericValue)a.getLifeOffset()).') + force('LifeOffset', '5,9', '10,20'),
    'relative': SPEED + 'a.getVelocity().setRelative(true); a.getLife().setRelative(true); a.getLife().setLow(50); a.getXScale().setRelative(true); a.getEmission().setRelative(true); a.getEmission().setLow(3,6); ',
    'delay': 'a.getDelay().setActive(true); a.getDelay().setLow(120,180); ',
    'continuous': 'a.setContinuous(true); a.getDuration().setLow(150); a.getEmission().setHigh(30); ',
    'least': 'a.setMinParticleCount(3); a.getEmission().setHigh(0); ',
    'full': 'a.getEmission().setHigh(200); ',
    'random': 'a.setSpriteMode(SpriteMode.random); ',
    'animated': SPEED + 'a.setSpriteMode(SpriteMode.animated); ',
    'flipped': 'a.setFlip(true,false); ',
}


def motion():
    for name, setup in CONFIGS.items():
        start = EMIT + setup + 'a.start(); '
        yield EMITTER, 'update(float)', start + 'g.log=particleRun(a,9,0.075f); ' + END
        for method, call in ((f'draw({BATCH})', 'a.update(0.08f); b.begin(); a.draw(b); b.end();'), (f'draw({BATCH},float)', 'b.begin(); a.draw(b,0.08f); b.end();')):
            yield EMITTER, method, start + 'var b=new SpriteBatch(20); g.log=""; g.only=true; ' + (call + ' ')*4 + END
        yield EMITTER, 'getBoundingBox()', start + 'a.update(0.1f); a.update(0.1f); var box=a.getBoundingBox(); g.log=particleBox(box)+(box==a.getBoundingBox()); ' + END
    blend = 'var b=new SpriteBatch(20); g.log=""; '
    for name in ('plain', 'premultiplied', 'glow', 'opaque', 'untidy'):
        for call in ('a.draw(b);', 'a.draw(b,0.0004f);', 'a.draw(b,0.1f);'):
            show = 'b.begin(); a.update(0.1f); ' + call + ' g.log+="|"+b.getBlendSrcFunc()+","+b.getBlendDstFunc()+"|"; b.end(); '
            yield EMITTER, f'draw({BATCH},float)' if ',' in call else f'draw({BATCH})', EMIT + CONFIGS[name] + 'a.start(); ' + blend + show + END
    # Small steps accumulate, and an emitter can be used before start().
    yield EMITTER, 'update(float)', EMIT + SPEED + 'a.start(); g.log=particleRun(a,40,0.0015f); ' + END
    yield EMITTER, 'update(float)', EMIT + 'g.log=particleRun(a,3,0.1f); ' + END
    yield EMITTER, 'update(float)', EMIT + 'a.start(); a.update(5); g.log=particleRun(a,3,0.1f); ' + END
    for method, call in (('start()', 'a.start();'), ('reset()', 'a.reset();'), ('reset(boolean)', 'a.reset(true);'), ('reset(boolean)', 'a.reset(false);'), ('getActiveCount()', ''), ('getActiveCount()', 'a.setMaxParticleCount(2);')):
        for extra in ('', CONFIGS['continuous'], CONFIGS['delay']):
            yield EMITTER, method, EMIT + extra + f'a.start(); a.update(0.2f); a.allowCompletion(); {call} g.log=""+a.getActiveCount()+a.isComplete()+a.getAllowCompletion()+Math.round(a.getPercentComplete()*1000)+particleRun(a,8,0.1f); ' + END
    for method, call in (('addParticle()', 'a.addParticle();'), ('addParticles(int)', 'a.addParticles(3);'), ('addParticles(int)', 'a.addParticles(9);'), ('addParticles(int)', 'a.addParticles(0);')):
        for extra in ('', SPEED, CONFIGS['random'], CONFIGS['delay']):
            yield EMITTER, method, EMIT + extra + f'a.start(); {call} g.log=particleShow(a); {call} {call} g.log+=particleShow(a); a.update(0.2f); {call} g.log+=particleShow(a); ' + END
    moves = 'a.start(); a.addParticles(2); a.setPosition(50,10); g.log=particleShow(a); a.update(0.1f); a.setPosition(-5,0); g.log+=particleShow(a); '
    for attached in ('true', 'false'):
        yield EMITTER, 'setPosition(float,float)', EMIT + f'a.setAttached({attached}); ' + moves + END
    for flips in ('true,false', 'false,true', 'true,true'):
        for when in ('a.setFlip({}); a.start(); a.addParticles(2);', 'a.start(); a.addParticles(2); a.setFlip({});'):
            yield EMITTER, 'setFlip(boolean,boolean)', EMIT + when.format(flips) + ' var b=new SpriteBatch(20); g.log=""; g.only=true; b.begin(); a.draw(b); b.end(); ' + END
    yield EMITTER, 'setFlip(boolean,boolean)', START + 'new ParticleEmitter().setFlip(true,true); g.log="ok"; ' + END
    other = 'var other=new Array<Sprite>(); other.add(s3); other.add(s2); '
    for mode in ('single', 'random', 'animated'):
        for before in ('', 'a.start(); a.addParticles(3); a.update(0.15f); ', 'a.preAllocateParticles(); '):
            yield EMITTER, f'setSprites({ARRAY})', EMIT + f'a.setSpriteMode(SpriteMode.{mode}); ' + other + before + 'a.setSprites(other); var b=new SpriteBatch(20); g.log=""; g.only=true; b.begin(); a.draw(b); b.end(); g.log+=particleShow(a)+(a.getSprites()==other); ' + END
    yield EMITTER, f'setSprites({ARRAY})', EMIT + 'a.setSprites(new Array<Sprite>()); g.log=""+a.getSprites().size; ' + END
    yield EMITTER, 'getSprites()', EMIT + 'g.log=""+a.getSprites().size+(a.getSprites().get(1)==s2)+new ParticleEmitter().getSprites().size; ' + END
    yield EMITTER, 'getSprites()', EMIT + 'var c=new ParticleEmitter(a); g.log=""+c.getSprites().size+(c.getSprites()==a.getSprites())+(c.getSprites().get(0)==s1); ' + END
    yield EMITTER, 'preAllocateParticles()', EMIT + 'a.preAllocateParticles(); g.log=particleShow(a); a.start(); g.log+=particleRun(a,3,0.1f); ' + END
    yield EMITTER, 'preAllocateParticles()', START + 'try { new ParticleEmitter().preAllocateParticles(); } catch(Exception e) { g.log=e.getMessage(); } ' + END
    yield EMITTER, 'getActiveCount()', 'return new ParticleEmitter().getActiveCount();'
    yield PARTICLE, '<init>('+G2+'Sprite)', EMIT + 's2.setPosition(4,5); var p=new Particle(s2); var b=new SpriteBatch(20); g.log=""; g.only=true; b.begin(); p.draw(b); b.end(); g.log+=p.getX()+","+p.getWidth()+","+p.getOriginY(); ' + END


def files():
    values = {
        'ParticleValue': '', 'NumericValue': 'v.setValue(2.5f); ', 'RangedNumericValue': 'v.setLow(-1.25f,3000000000f); ',
        'ScaledNumericValue': 'v.setLow(1,2); v.setHigh(0.1f,1e-5f); v.setRelative(true); v.setTimeline(new float[]{0,0.3f}); v.setScaling(new float[]{1,0.5f}); ',
        'GradientColorValue': 'v.setTimeline(new float[]{0,0.3f}); v.setColors(new float[]{1,0,0.5f,0.25f,1,1}); ',
        'SpawnShapeValue': 'v.setShape(SpawnShape.ellipse); v.setEdges(true); v.setSide(SpawnEllipseSide.bottom); ',
    }
    values['IndependentScaledNumericValue'] = values['ScaledNumericValue'] + 'v.setIndependent(true); '
    for name, setup in values.items():
        for state in ('', 'v.setActive(true); ', 'v.setAlwaysActive(true); ', 'v.setAlwaysActive(false); v.setActive(false); '):
            new = f'var v=new {name}(); ' + setup + state
            sink = 'var w=particleSink(); v.save(w); '
            yield owner(name), f'save({WRITER})', new + sink + 'return particleLines(w)+v.isActive();'
            copy = new + sink + f'var c=new {name}(); c.setAlwaysActive(v.isAlwaysActive()); var lines=particleReader(particleLines(w)+"next|"); c.load(lines); var again=particleSink(); c.save(again); '
            yield owner(name), f'load({READER})', copy + 'return particleLines(again)+c.isActive()+lines.readLine();'
        yield owner(name), f'load({READER})', f'var v=new {name}(); v.setAlwaysActive(false); try {{ v.load(particleReader("")); }} catch(Exception e) {{ return e.getMessage(); }} return "loaded";'
    yield owner('SpawnShapeValue'), f'save({WRITER})', 'var v=new SpawnShapeValue(); v.setActive(true); v.setShape(SpawnShape.line); var w=particleSink(); v.save(w); return particleLines(w);'
    broken = [('NumericValue', text) for text in ('active: true|value: abc|', 'active: TRUE|value:  7.5 |', 'active: yes|', 'true|3|', 'active: true|value: |', 'active: true|value: 1e40|', 'active: true|value: NaN|', 'active: true|')]
    broken += [('ScaledNumericValue', 'active: true|lowMin: 1|lowMax: 2|highMin: 3|highMax: 4|relative: true|' + text) for text in ('scalingCount: x|', 'scalingCount: 99999999999|', 'scalingCount: |', 'scalingCount: +1|scaling0: 5|timelineCount: 1|timeline0: 0|', 'scalingCount: 2|scaling0: 5|')]
    for name, text in broken:
        yield owner(name), f'load({READER})', f'var v=new {name}(); try {{ v.load(particleReader("{text}")); }} catch(Exception e) {{ return e.getMessage(); }} var w=particleSink(); v.save(w); return particleLines(w);'
    for text in ('active: false|- X Offset -|', 'active: false|independent: TRUE|', 'active: false|xindependent|'):
        yield owner('IndependentScaledNumericValue'), f'load({READER})', f'var v=new IndependentScaledNumericValue(); var lines=particleReader("{text}"); v.load(lines); return ""+v.isIndependent()+lines.readLine();'
    save = 'var w=particleSink(); a.save(w); var text=particleLines(w); '
    paths = 'a.setName("burn"); a.getImagePaths().add("one.png"); a.getImagePaths().add("dir/two.png"); '
    for name in ('plain', 'curve', 'tall', 'tint', 'edges', 'premultiplied', 'independent', 'animated', 'delay'):
        setup = EMIT + CONFIGS[name] + paths + save
        yield EMITTER, f'save({WRITER})', setup + 'g.log=text; ' + END
        for method, make in ((f'load({READER})', 'var c=new ParticleEmitter(); c.load(particleReader(text)); '), (f'<init>({READER})', 'var c=new ParticleEmitter(particleReader(text)); ')):
            yield EMITTER, method, setup + make + 'var again=particleSink(); c.save(again); g.log=particleLines(again)+c.getImagePaths().size+c.getActiveCount(); ' + END
            yield EMITTER, method, setup + make + 'c.setSprites(a.getSprites()); MathUtils.random.setSeed(5); c.start(); g.log=particleRun(c,5,0.1f); ' + END
    yield EMITTER, f'save({WRITER})', EMIT + save + 'g.log=text; ' + END
    old = [('premultipliedAlpha: false|', ''), ('spriteMode: single|', ''), ('- X Scale - |', '- Scale -|'), ('continuous: false', 'continuous: maybe')]
    for removed, added in old:
        rest = '' if 'X Scale' not in removed else 'text=text.replace("- Y Scale - |active: false|",""); '
        yield EMITTER, f'load({READER})', EMIT + paths + save + f'text=text.replace("{removed}","{added}"); {rest}' + 'var c=new ParticleEmitter(); c.load(particleReader(text)); var again=particleSink(); c.save(again); g.log=particleLines(again); ' + END
    for removed, added in (('min: 0', 'min: many'), ('shape: point', 'shape: cube'), ('spriteMode: single', 'spriteMode: none'), ('relative: false', 'relative: false|extra')):
        caught = 'try { c.load(particleReader(text)); } catch(Exception e) { g.log=e.getMessage(); } '
        yield EMITTER, f'load({READER})', EMIT + paths + save + f'text=text.replace("{removed}","{added}"); var c=new ParticleEmitter(); ' + caught + END
    for text in ('', 'name|', 'name|- Delay -|active: false|- Duration - |lowMin: 1|'):
        yield EMITTER, f'<init>({READER})', START + f'try {{ new ParticleEmitter(particleReader("{text}")); }} catch(Exception e) {{ g.log=e.getMessage(); }} ' + END


PAIR = (EMIT + SPEED + 'a.setName("first"); var c=new ParticleEmitter(a); c.setName("second"); c.setPosition(5,6); c.getLife().setHigh(200); '
        'var fx=new ParticleEffect(); fx.getEmitters().add(a); fx.getEmitters().add(c); g.log=""; ')
SHOW = 'g.log+=particleShow(a)+particleShow(c); '


def effects():
    states = 'g.log=""+fx.isComplete(); fx.start(); g.log+=fx.isComplete(); fx.update(0.1f); ' + SHOW
    for method, body in {
        '<init>()': 'g.log=""+new ParticleEffect().getEmitters().size+new ParticleEffect().isComplete(); ',
        f'<init>({EFFECT})': 'var copy=new ParticleEffect(fx); g.log=""+copy.getEmitters().size+(copy.getEmitters().get(0)==a)+copy.findEmitter("second").getX(); ',
        'start()': states,
        'isComplete()': states + 'fx.update(0.7f); g.log+=fx.isComplete(); fx.update(0.7f); fx.update(0.7f); g.log+=fx.isComplete(); ',
        'update(float)': 'fx.start(); for (int i=0;i<4;i++) { fx.update(0.1f); ' + SHOW + '} ',
        'allowCompletion()': 'a.setContinuous(true); c.setContinuous(true); fx.start(); fx.update(0.1f); fx.allowCompletion(); fx.update(0.6f); fx.update(0.6f); g.log=""+fx.isComplete(); ' + SHOW,
        'setDuration(int)': 'a.setContinuous(true); fx.start(); fx.update(0.1f); fx.setDuration(250); g.log=""+a.duration+","+a.durationTimer+a.isContinuous(); fx.update(0.3f); fx.update(0.1f); ' + SHOW,
        'setPosition(float,float)': 'a.setAttached(true); fx.start(); fx.update(0.1f); fx.setPosition(9,-8); ' + SHOW + 'g.log+=a.getX()+","+c.getY(); ',
        'flipY()': 'a.getAngle().setLow(10,20); a.getAngle().setHigh(30); fx.flipY(); g.log=""+a.getAngle().getLowMax()+","+c.getAngle().getHighMin()+","+a.getAngle().getHighMin(); ',
        'getEmitters()': 'g.log=""+fx.getEmitters().size+(fx.getEmitters()==fx.getEmitters())+(fx.getEmitters().get(1)==c); ',
        'findEmitter(java.lang.String)': 'g.log=""+(fx.findEmitter("second")==c)+(fx.findEmitter("none")==null)+(fx.findEmitter(null)==null); ',
        'preAllocateParticles()': 'fx.preAllocateParticles(); fx.start(); fx.update(0.1f); ' + SHOW,
        f'save({WRITER})': 'var w=particleSink(); fx.save(w); g.log=particleLines(w); ',
        'getBoundingBox()': 'fx.start(); fx.update(0.1f); var box=fx.getBoundingBox(); g.log=particleBox(box)+(box==fx.getBoundingBox())+particleBox(new ParticleEffect().getBoundingBox()); ',
        'setEmittersCleanUpBlendFunction(boolean)': 'fx.setEmittersCleanUpBlendFunction(false); g.log=""+a.cleansUpBlendFunction()+c.cleansUpBlendFunction(); fx.setEmittersCleanUpBlendFunction(true); g.log+=a.cleansUpBlendFunction(); ',
        'dispose()': 'fx.dispose(); g.log+=fx.getEmitters().size; ',
    }.items():
        yield EFFECT, method, PAIR + body + END
    yield EFFECT, 'findEmitter(java.lang.String)', PAIR + 'a.setName(null); try { fx.findEmitter("second"); } catch(Exception e) { g.log="unnamed"; } ' + END
    for flips in ('true,false', 'false,true'):
        yield EFFECT, 'setFlip(boolean,boolean)', PAIR + f'fx.setFlip({flips}); fx.start(); fx.update(0.1f); var b=new SpriteBatch(20); g.log=""; g.only=true; b.begin(); fx.draw(b); b.end(); ' + END
    for method, call in ((f'draw({BATCH})', 'fx.update(0.1f); fx.draw(b);'), (f'draw({BATCH},float)', 'fx.draw(b,0.1f);')):
        yield EFFECT, method, PAIR + 'fx.start(); var b=new SpriteBatch(20); g.log=""; g.only=true; b.begin(); ' + (call + ' ')*3 + 'b.end(); ' + END
    sizes = 'g.log+=""+a.getXScale().getHighMax()+","+c.getVelocity().getHighMin()+","+a.getYScale().getLowMax()+","+c.getSpawnHeight().getHighMax()+";"; '
    grown = PAIR + 'a.getYScale().setLow(3); c.getSpawnHeight().setHigh(7); g.log=""; '
    for method, call in (('scaleEffect(float)', 'fx.scaleEffect(3);'), ('scaleEffect(float)', 'fx.scaleEffect(1);'), ('scaleEffect(float,float)', 'fx.scaleEffect(3,0.7f);'), ('scaleEffect(float,float,float)', 'fx.scaleEffect(3,0.5f,0.1f);')):
        yield EFFECT, method, grown + call + sizes + call + sizes + END
        for method, reset in (('reset()', 'fx.reset();'), ('reset(boolean)', 'fx.reset(true);'), ('reset(boolean)', 'fx.reset(false);'), ('reset(boolean,boolean)', 'fx.reset(true,false);'), ('reset(boolean,boolean)', 'fx.reset(false,true);')):
            yield EFFECT, method, grown + 'fx.start(); fx.update(0.2f); ' + call + reset + sizes + 'g.log+=fx.isComplete(); ' + SHOW + 'fx.update(0.1f); ' + SHOW + END
    atlas = PAIR + ('var atlas=new TextureAtlas(); atlas.addRegion("box",t,1,2,8,6); atlas.addRegion("pre-box",t2,0,1,4,3); a.getImagePaths().add("img/box.png"); a.getImagePaths().add("C:\\\\art\\\\box.v2.png"); '
                    'atlas.addRegion("box.v2",t,3,3,5,5); g.log=""; ')
    shown = 'for (int i=0;i<a.getSprites().size;i++) g.log+=a.getSprites().get(i).getWidth()+","+a.getSprites().get(i).getU()+";"; g.log+=c.getSprites().size; '
    yield EFFECT, f'loadEmitterImages({ATLAS})', atlas + 'fx.loadEmitterImages(atlas); ' + shown + END
    yield EFFECT, f'loadEmitterImages({ATLAS},java.lang.String)', atlas + 'fx.loadEmitterImages(atlas,null); ' + shown + END
    yield EFFECT, f'loadEmitterImages({ATLAS},java.lang.String)', atlas + 'a.getImagePaths().removeIndex(1); fx.loadEmitterImages(atlas,"pre-"); ' + shown + END
    for method, call in ((f'loadEmitterImages({ATLAS})', 'fx.loadEmitterImages(atlas);'), (f'loadEmitterImages({ATLAS},java.lang.String)', 'fx.loadEmitterImages(atlas,"x");')):
        yield EFFECT, method, atlas + 'a.getImagePaths().add("gone"); try { ' + call + ' } catch(Exception e) { g.log+=e.getMessage(); } ' + shown + END


def pooled():
    start = PAIR + 'var pool=new ParticleEffectPool(fx,2,2); var p=pool.obtain(); g.log=""; '
    sizes = 'g.log+=""+p.getEmitters().get(0).getXScale().getHighMax()+","+p.getEmitters().get(1).getVelocity().getHighMin()+","+pool.getFree()+";"; '
    yield POOL, f'<init>({EFFECT},int,int)', start + 'g.log+=pool.max+","+pool.getFree()+","+p.getEmitters().size+(p.getEmitters().get(0)==a)+p.isComplete(); p.update(0.1f); g.log+=particleShow(p.getEmitters().get(0)); ' + END
    for name, method, call in ((POOL, f'free({POOLED})', 'pool.free(p);'), (POOLED, 'free()', 'p.free();')):
        for change in ('', 'p.scaleEffect(3); ', 'p.scaleEffect(3,0.1f); ', 'fx.scaleEffect(0.7f); ', 'fx.scaleEffect(0.7f); p=pool.obtain(); '):
            yield name, method, start + change + 'p.update(0.1f); ' + call + sizes + 'g.log+=(pool.obtain()==p); g.log+=particleShow(p.getEmitters().get(1)); ' + END
        yield name, method, start + 'var q=pool.obtain(); var r=pool.obtain(); ' + call + ' q.free(); r.free(); g.log+=pool.getFree()+","+pool.peak; ' + END


def actors():
    start = PAIR + 'var actor=new ParticleEffectActor(fx,true); actor.setPosition(7,8); var b=new SpriteBatch(20); g.log=""; g.only=true; '
    draw = 'b.begin(); actor.draw(b,1); b.end(); g.log+=actor.isRunning(); '
    for method, body in (
        (f'<init>({EFFECT},boolean)', 'g.log+=actor.isRunning(); g.log+=actor.isResetOnStart(); g.log+=actor.isAutoRemove(); g.log+=(actor.getEffect()==fx); g.log+=new ParticleEffectActor(fx,false).isResetOnStart(); '),
        ('getEffect()', 'g.log+=(actor.getEffect()==fx); '),
        ('start()', 'actor.start(); g.log+=actor.isRunning(); actor.act(0.2f); ' + draw + 'actor.start(); actor.act(0.1f); ' + draw),
        ('start()', 'actor.setResetOnStart(false); actor.start(); actor.act(0.2f); ' + draw + 'actor.start(); actor.act(0.1f); ' + draw),
        ('isRunning()', draw + 'actor.start(); actor.act(0.1f); ' + draw + 'actor.act(1); ' + draw + 'actor.act(1); ' + draw + 'actor.act(1); ' + draw),
        (f'draw({BATCH},float)', 'actor.start(); actor.act(0.1f); actor.act(0.1f); ' + draw + draw + 'g.log+=a.getX()+","+a.getY(); '),
        (f'draw({BATCH},float)', 'actor.act(0.1f); ' + draw + SHOW),
        ('act(float)', 'actor.start(); actor.addAction(Actions.moveBy(10,20)); actor.act(0.1f); ' + draw + 'actor.act(0.05f); ' + draw + SHOW),
        ('cancel()', 'actor.cancel(); g.log+=actor.isRunning(); ' + draw),
        ('allowCompletion()', 'a.setContinuous(true); actor.start(); actor.act(0.1f); ' + draw + 'actor.allowCompletion(); g.log+=a.getAllowCompletion(); actor.act(1); ' + draw + 'actor.act(1); ' + draw),
        ('dispose()', 'actor.dispose(); g.log+="|"+fx.getEmitters().size; '),
        ('isResetOnStart()', 'g.log+=(actor.setResetOnStart(false)==actor); g.log+=actor.isResetOnStart(); '),
        ('setResetOnStart(boolean)', 'actor.setResetOnStart(false); g.log+=actor.isResetOnStart(); actor.setResetOnStart(true); g.log+=actor.isResetOnStart(); '),
        ('isAutoRemove()', 'g.log+=(actor.setAutoRemove(true)==actor); g.log+=actor.isAutoRemove(); '),
    ):
        yield ACTOR, method, start + body + END
    for remove in ('true', 'false'):
        yield ACTOR, 'setAutoRemove(boolean)', start + f'var group=new Group(); group.addActor(actor); actor.setAutoRemove({remove}); actor.start(); for (int i=0;i<5;i++) {{ actor.act(0.5f); {draw} g.log+=actor.hasParent(); }} ' + END
    for call in ('actor.setScale(2);', 'actor.setScale(2,3);', 'actor.setScaleX(4);', 'actor.setScaleY(0.5f);', 'actor.scaleBy(1);', 'actor.scaleBy(1,2);', 'actor.setScale(1);', 'actor.setScale(2); actor.setScale(2); actor.scaleBy(1);'):
        yield ACTOR, 'getEffect()', start + 'a.getYScale().setLow(3); ' + call + ' g.log+=a.getXScale().getHighMax()+","+a.getYScale().getLowMax()+","+c.getVelocity().getHighMin(); ' + END


FLOATS = r'(?<![\w.])((?:\w+(?:\(\w*\)|\("second"\))?\.)+(?:get(?:High|Low)(?:Max|Min)|getX|getY|getU|getWidth|getOriginY)\(\)|a\.duration(?:Timer)?\b)'


def fixtures():
    for group in (motion, files, effects, pooled, actors):
        for name, method, body in group():
            # Frontends print floats differently, so numbers are rounded first.
            yield name, method, re.sub(FLOATS, r'particleValue(\1)', body)


NEW = EMIT + 'var fx=new ParticleEffect(); '
TYPES = {EFFECT: ('new ParticleEffect()', 'new ParticleEmitter()'), POOL: ('new ParticleEffectPool(fx,1,1)', 'new Array<String>()'), POOLED: ('new ParticleEffectPool(fx,1,1).obtain()', 'fx'),
         EMITTER: ('new ParticleEmitter()', 'fx'), PARTICLE: ('new Particle(s1)', 's1'), ACTOR: ('new ParticleEffectActor(fx,true)', 'new Actor()')}
TYPES.update({owner(name): (f'new {name}()', 'new SpawnShapeValue()' if name != 'SpawnShapeValue' else 'new NumericValue()') for name in VALUES[1:]})
TYPES[owner('ParticleValue')] = ('new IndependentScaledNumericValue()', 'fx')
TYPES[owner('RangedNumericValue')] = ('new IndependentScaledNumericValue()', 'new NumericValue()')
TYPES[owner('ScaledNumericValue')] = ('new IndependentScaledNumericValue()', 'new RangedNumericValue()')


def short(name):
    return re.split(r'[.$]', name)[-1]


def type_checks():
    for name in TYPES:
        yield name, '@type', f'effect{short(name)}Type()'


def cases():
    yield from type_checks()
    for i, (name, method, _) in enumerate(fixtures()):
        yield name, method, f'effectCase{i}()'


def ts(body):
    text = convert(body).replace('for (int i', 'for (let i').replace('new Array<Sprite>()', 'new GdxArray<any>()').replace('new Array<String>()', 'new GdxArray<string>()')
    text = re.sub(r'\(\((\w+)\)(a\.get\w+\(\))\)', r'(\2 as \1)', text)
    return re.sub(r'new float\[\]\{([^}]*)\}', r'[\1]', text)


def streams(body):
    """ZX Java knows stream classes in expressions only, so no helper takes one."""
    body = body.replace('particleSink()', 'new java.io.StringWriter()')
    body = re.sub(r'particleLines\((\w+)\)', r'particleJoin(\1.toString())', body)
    return re.sub(r'particleReader\(("[^"]*"|\w+(?:\(\w+\.toString\(\)\)\+"next\|")?)\)', r'new java.io.BufferedReader(new java.io.StringReader(particleBreak(\1)))', body)


JAVA = '''static String particleValue(double value) { return "" + Math.round(value * 10000); }
static String particleNumber(double value) { return Math.abs(value) > 1e9 ? "huge" : "" + Math.round(value * 100); }
static String particleBox(BoundingBox box) { return "[" + particleNumber(box.min.x) + "," + particleNumber(box.min.y) + "," + particleNumber(box.max.x) + "," + particleNumber(box.max.y) + "]"; }
static String particleShow(ParticleEmitter a) { return a.getActiveCount() + particleBox(a.getBoundingBox()); }
static String particleRun(ParticleEmitter a, int steps, float delta) { String out = ""; for (int i = 0; i < steps; i++) { a.update(delta); out += particleShow(a) + a.isComplete() + Math.round(a.getPercentComplete() * 1000); } return out; }
static String particleBreak(String text) { return text.replace('|', '\\n'); }
static String particleJoin(String text) { return text.replace('\\n', '|'); }
'''
TS = '''function particleValue(value: number) { return "" + Math.round(value * 10000); }
function particleNumber(value: number) { return Math.abs(value) > 1e9 ? "huge" : "" + Math.round(value * 100); }
function particleBox(box: any) { return "[" + particleNumber(box.min.x) + "," + particleNumber(box.min.y) + "," + particleNumber(box.max.x) + "," + particleNumber(box.max.y) + "]"; }
function particleShow(a: any) { return a.getActiveCount() + particleBox(a.getBoundingBox()); }
function particleRun(a: any, steps: number, delta: number) { let out = ""; for (let i = 0; i < steps; i++) { a.update(delta); out += particleShow(a) + a.isComplete() + Math.round(a.getPercentComplete() * 1000); } return out; }
class ParticleSink { text = ""; write(part: string) { this.text += part; } }
function particleSink() { return new ParticleSink(); }
function particleLines(w: ParticleSink) { return w.text.split("\\n").join("|"); }
class ParticleReader { lines: string[]; at = 0; saved = 0; constructor(text: string) { this.lines = text.split("|"); if (this.lines[this.lines.length - 1] === "") this.lines.pop(); }
readLine(): string | null { return this.at < this.lines.length ? this.lines[this.at++]! : null; } markSupported() { return true; } mark(limit: number) { this.saved = this.at; } reset() { this.at = this.saved; } }
function particleReader(text: string) { return new ParticleReader(text); }
'''


def helpers(language):
    java = language == 'java'
    yield JAVA if java else TS
    for name, (value, other) in TYPES.items():
        kind = short(name)
        if java:
            yield f'static Object effect{kind}Type() {{ {NEW} Object wide={value}; Object other={other}; g.end(); return wide instanceof {kind} && !(other instanceof {kind}); }}\n'
        else:
            yield f'function effect{kind}Type() {{ {ts(NEW)} const wide:unknown={ts(value)}; const other:unknown={ts(other)}; g.end(); return ClassReflection.isInstance({kind},wide) && !ClassReflection.isInstance({kind},other); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        body = streams(body) if java else body
        if java and re.search(r'java\.io', body):
            body = f'try {{ {body} }} catch(Exception io) {{ return "failed "+io.getMessage(); }}'
        yield f'static Object effectCase{i}() {{ {body} }}\n' if java else f'function effectCase{i}():any {{ {ts(body)} }}\n'


def imports(directory):
    M = f'"{ROOT}/modules/gdx/'
    return ''.join(f'import {name};\n' for name in IMPORTS), f'import {{ParticleEffect, ParticleEffectPool, PooledEffect, Particle}} from {M}records.c";\nimport {{ParticleEffectActor}} from {M}scene.c";\n'
