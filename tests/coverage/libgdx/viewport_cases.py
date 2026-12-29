"""Exercise viewport math against real cameras and a recording GL endpoint."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
V = G + 'utils.viewport.'
M = G + 'math.'
CAM = G + 'graphics.Camera'
SCALING = G + 'utils.Scaling'
VIEW = V + 'Viewport'
SCALE = V + 'ScalingViewport'
SCREEN = V + 'ScreenViewport'
EXTEND = V + 'ExtendViewport'
STACK = G + 'scenes.scene2d.utils.ScissorStack'
HDPI = G + 'graphics.glutils.HdpiUtils'
MODE = G + 'graphics.glutils.HdpiMode'
RECT = M + 'Rectangle'
MATRIX = M + 'Matrix4'
CLASSES = ['FitViewport', 'FillViewport', 'StretchViewport', 'ScalingViewport', 'ScreenViewport', 'ExtendViewport']
GAME = [V + name for name in CLASSES] + [VIEW, STACK, HDPI]
IMPORTS = [(name,'game.c') for name in GAME + [G+'Gdx']]
IMPORTS += [(SCALING,'gdx.c'), (RECT,'gdx.c'), (M+'Vector2','gdx.c'), (M+'Vector3','vector3.c'),
            (MATRIX,'math.c'), (MODE,'contracts.c'), (G+'graphics.OrthographicCamera','vector3.c'),
            (G+'graphics.PerspectiveCamera','vector3.c')]
BASE = 'var v=new FitViewport(120,80); v.update(640,360,true); '


def constructors():
    for name in CLASSES:
        types = 'float,float'
        values = '120,80'
        if name == 'ScalingViewport':
            types, values = SCALING+','+types, 'Scaling.fillX,'+values
        if name == 'ScreenViewport':
            types, values = '', ''
        options = [(types,values)]
        if name == 'ExtendViewport':
            options.append((types+',float,float',values+',130,90'))
        for sig, args in options:
            for camera in (False,True):
                actual = ','.join(filter(None, (args, 'c' if camera else '')))
                params = ','.join(filter(None, (sig, CAM if camera else '')))
                start = 'var c=new OrthographicCamera(); ' if camera else ''
                start += f'var v=new {name}({actual}); v.update(640,360,true); '
                for expr in ['v.getCamera()==c' if camera else 'v.getCamera().position.x', 'trace.log', 'v.getWorldHeight()']:
                    yield V+name, f'<init>({params})', start+f'return {expr};'
    for wh in ('640,360', '241,600', '513,317'):
        for mode in ('fit','contain','fill','fillX','fillY','stretch','stretchX','stretchY','none'):
            setup = f'var v=new ScalingViewport(Scaling.{mode},120,80); v.update({wh},true); '
            yield SCALE, 'update(int,int,boolean)', setup+'return trace.log;'
            yield SCALE, 'getScaling()', setup+f'return v.getScaling()==Scaling.{mode};'
            yield SCALE, f'setScaling({SCALING})', BASE+f'v.setScaling(Scaling.{mode}); v.update({wh}); return trace.log;'
        for cap in ('',',130,90'):
            for mode in ('fit','none','fill'):
                setup = f'var v=new ExtendViewport(120,80{cap}); v.setScaling(Scaling.{mode}); v.update({wh},true); '
                yield EXTEND, f'setScaling({SCALING})', setup+'return trace.log;'
                for expr in ['v.getWorldWidth()', 'v.getWorldHeight()', 'v.getCamera().position.x']:
                    yield EXTEND,'update(int,int,boolean)',setup+f'return {expr};'
        for units in ('0.25f','1.5f','2'):
            start = f'var v=new ScreenViewport(); v.setUnitsPerPixel({units}); v.update({wh},true); '
            yield SCREEN,'getUnitsPerPixel()',start+'return v.getUnitsPerPixel();'
            yield SCREEN,'setUnitsPerPixel(float)',start+'return v.getWorldWidth();'
            yield SCREEN,'update(int,int,boolean)',start+'return v.getCamera().position.y;'
    for key,value,dim,wh in [('MinWorldWidth',85,'Width','100,480'), ('MinWorldHeight',45,'Height','640,100'),
                             ('MaxWorldWidth',160,'Width','640,100'), ('MaxWorldHeight',95,'Height','100,480')]:
        start = f'var v=new ExtendViewport(120,80); v.set{key}({value}); v.update({wh}); '
        yield EXTEND,'get'+key+'()',start+f'return v.get{key}();'
        yield EXTEND,'set'+key+'(float)',start+f'return v.getWorld{dim}();'


def bounds():
    for name in ('Width','Height','BackBufferWidth','BackBufferHeight','BackBufferScale','DeltaTime','RawDeltaTime'):
        yield G+'Graphics',f'get{name}()',f'return Gdx.graphics.get{name}();'
    start = 'var fixed=new FixedViewport(); '
    yield VIEW,'<init>()',start+'return fixed.getCamera()==null && fixed.getScreenWidth()==0;'
    start += 'fixed.setCamera(new OrthographicCamera()); fixed.setWorldSize(91,50); fixed.setScreenBounds(6,8,290,190); '
    for expr in ('trace.log','fixed.getCamera().position.x','fixed.getCamera().viewportHeight'):
        yield VIEW,'update(int,int,boolean)',start+f'fixed.update(800,600,true); return {expr};'

    for wh in ['640,360','640,359','241,360']:
        setup=f'var v=new FitViewport(120,80); v.update({wh},true); '
        for key in ('ScreenX','ScreenY','ScreenWidth','ScreenHeight','WorldWidth','WorldHeight',
                    'LeftGutterWidth','RightGutterX','RightGutterWidth','BottomGutterHeight','TopGutterY','TopGutterHeight'):
            yield VIEW,'get'+key+'()',setup+f'return v.get{key}();'
    for key in ('Width','Height'):
        yield VIEW,'setWorld'+key+'(float)',BASE+f'v.setWorld{key}(37.5f); v.apply(); return v.getCamera().viewport{key};'
        yield VIEW,'setWorldSize(float,float)',BASE+f'v.setWorldSize(85,49); v.apply(true); return v.getWorld{key}();'
    for key in ('X','Y','Width','Height'):
        yield VIEW,'setScreen'+key+'(int)',BASE+f'v.setScreen{key}(23); v.apply(); return trace.log;'
    for name,sig,args in [('Position','int,int','-12,43'),('Size','int,int','120,65'),('Bounds','int,int,int,int','12,-33,350,241')]:
        yield VIEW,f'setScreen{name}({sig})',BASE+f'v.setScreen{name}({args}); v.apply(); return trace.log;'
    swap = BASE+'var c=new OrthographicCamera(); v.setCamera(c); '
    yield VIEW,'getCamera()',swap+'return v.getCamera()==c;'
    yield VIEW,f'setCamera({CAM})',swap+'v.apply(true); return c.position.x;'
    for op,args,sig in [('apply','',''), ('apply','true','boolean'), ('apply','false','boolean'), ('update','340,791','int,int')]:
        for field in ('position.x','position.y','position.z','combined.val[12]'):
            yield VIEW, f'{op}({sig})', BASE+f'v.getCamera().position.set(9,8,7); v.{op}({args}); return v.getCamera().{field};'


def cameras():
    for ctor in ['OrthographicCamera()', 'PerspectiveCamera(67,120,80)']:
        start = f'var c=new {ctor}; var v=new FitViewport(120,80,c); v.update(640,360,true); c.position.z=40; c.update(); '
        for op in ('project','unproject'):
            for kind, coords, axes in [('Vector2','18,24','xy'), ('Vector3','72,120,0.25f','xyz')]:
                setup = start+f'var a=new {kind}({coords}); '
                for suffix in ['==a']+['.'+a for a in axes]:
                    yield VIEW,f'{op}({M+kind})',setup+f'return v.{op}(a){suffix};'
                    if kind == 'Vector3':
                        yield CAM,f'{op}({M+kind})',setup+f'return c.{op}(a){suffix};'
                    if kind == 'Vector3' and op=='unproject':
                        yield CAM,f'unproject({M}Vector3,float,float,float,float)',setup+f'return c.unproject(a,37,16,220,115){suffix};'
        for obj,owner,extra in [('c',CAM,''),('c',CAM,',17,25,390,270'),('v',VIEW,'')]:
            sig = 'getPickRay(float,float'+(',float,float,float,float' if extra else '')+')'
            setup = start+f'var ray={obj}.getPickRay(190,103{extra}); '
            for field in ('origin.x','origin.y','origin.z','direction.x','direction.y','direction.z'):
                yield owner,sig,setup+f'return ray.{field};'
            yield owner,sig,setup+f'return ray=={obj}.getPickRay(52,99{extra});'
    for down in ('true','false'):
        for field in ('position.x','position.y','direction.z','up.y','viewportWidth','viewportHeight'):
            yield G+'graphics.OrthographicCamera','setToOrtho(boolean)',f'var c=new OrthographicCamera(); c.zoom=2; c.setToOrtho({down}); return c.{field};'
    for axis in 'xy':
        yield VIEW,f'toScreenCoordinates({M}Vector2,{MATRIX})',BASE+f'var a=new Vector2(53,12); return v.toScreenCoordinates(a,new Matrix4().setToTranslation(3,5,0)).{axis};'


def clipping():
    for args in ('', '23,46,150,200,'):
        types = 'float,float,float,float,' if args else ''
        for prop in ('x','y','width','height'):
            setup = BASE+'var m=new Matrix4().setToTranslation(8,-6,0); var a=new Rectangle(8,5,29,23); var s=new Rectangle(); '
            yield STACK,f'calculateScissors({CAM},{types}{MATRIX},{RECT},{RECT})',setup+f'ScissorStack.calculateScissors(v.getCamera(),{args}m,a,s); return s.{prop};'
            if not args:
                yield VIEW,f'calculateScissors({MATRIX},{RECT},{RECT})',setup+f'v.calculateScissors(m,a,s); return s.{prop};'
    yield STACK,'peekScissors()','return ScissorStack.peekScissors()==null;'
    yield STACK,'getViewport()','return ScissorStack.getViewport().width;'
    push = 'var a=new Rectangle(12.4f,21.5f,84,53); ScissorStack.pushScissors(a); '
    yield STACK,'peekScissors()',push+'var p=ScissorStack.peekScissors(); ScissorStack.popScissors(); return p==a;'
    yield STACK,'getViewport()',push+'var p=ScissorStack.getViewport(); ScissorStack.popScissors(); return p.y;'
    yield STACK,'popScissors()',push+'return ScissorStack.popScissors()==a;'
    for coords in ('0,0,10,10','90,53,28,30','12,40,0.25f,3','7,15,23,40','85,68,-50,-29'):
        body=push+f'var b=new Rectangle({coords}); var ok=ScissorStack.pushScissors(b); if(ok) ScissorStack.popScissors(); ScissorStack.popScissors(); '
        for expr in ('ok','b.x','b.y','b.width','b.height'):
            yield STACK,f'pushScissors({RECT})',body+f'return {expr};'
        yield STACK,'popScissors()',body+'return trace.log;'
    for op in ('toLogicalX','toLogicalY','toBackBufferX','toBackBufferY'):
        for n in (-389,0,57,381):
            yield HDPI,f'{op}(int)',f'return HdpiUtils.{op}({n});'
    for mode in ('Logical','Pixels'):
        for op in ('glScissor','glViewport'):
            body = f'HdpiUtils.setMode(HdpiMode.{mode}); HdpiUtils.{op}(-3,21,130,37); HdpiUtils.setMode(HdpiMode.Logical); return trace.log;'
            yield HDPI,f'{op}(int,int,int,int)',body
        yield HDPI,f'setMode({MODE})',f'HdpiUtils.setMode(HdpiMode.{mode}); '+BASE+'HdpiUtils.setMode(HdpiMode.Logical); return trace.log;'


def fixtures():
    yield from constructors()
    yield from bounds()
    yield from cameras()
    yield from clipping()


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'viewportCase{i}()'


def helpers(language):
    # Java requires a concrete subclass even though all viewport methods have bodies.
    if language=='java':
        yield 'static class FixedViewport extends Viewport {}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object viewportCase{i}() {{ var trace=new ViewTrace(); trace.prepare(); {body} }}\n'
        else:
            body=re.sub(r'(?<=\d)f\b','',body).replace('var ', 'const ').replace('new FixedViewport()', 'new Viewport()')
            yield f'function viewportCase{i}() {{ const trace=new ViewTrace(); trace.prepare(); {body} }}\n'


def imports(directory):
    # Same display and terminal GL recorder for the pinned JDK and both ZX clients.
    # The production camera, viewport, HDPI conversions and scissor stack run intact.
    directory = Path(directory)
    fixture = directory/'fixture'
    fixture.mkdir(exist_ok=True)
    (fixture/'ViewTrace.java').write_text('''package probes;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.graphics.GL20;
import com.badlogic.gdx.backends.headless.mock.graphics.MockGraphics;
public class ViewTrace {
    private com.badlogic.gdx.Application saved;
    public void desktop() {
        saved=Gdx.app;
        Gdx.app=(com.badlogic.gdx.Application)java.lang.reflect.Proxy.newProxyInstance(
            getClass().getClassLoader(),new Class<?>[]{com.badlogic.gdx.Application.class},(p,m,a)->{
                if(m.getName().equals("getType")) return com.badlogic.gdx.Application.ApplicationType.Desktop;
                if(m.getName().equals("postRunnable")) { ((Runnable)a[0]).run(); return null; }
                throw new AssertionError(m);
            });
    }
    public void restore(){ Gdx.app=saved; }
    public String log="";
    public void prepare() {
        Gdx.graphics=new MockGraphics(){
            public float getDeltaTime(){return 0.125f;}
            public int getWidth(){return 640;} public int getHeight(){return 360;}
            public int getBackBufferWidth(){return 1280;} public int getBackBufferHeight(){return 540;}
        };
        Gdx.gl=(GL20)java.lang.reflect.Proxy.newProxyInstance(GL20.class.getClassLoader(),new Class<?>[]{GL20.class},(p,m,a)->{
            switch(m.getName()) {
            case "glScissor": case "glViewport": case "glEnable": case "glDisable":
                log+=m.getName(); for(Object value:a) log+="/"+value; return null;
            default: throw new AssertionError(m);
            }
        });
    }
}
''')
    (directory/'views.ts').write_text(f'import {{ApplicationType}} from "{ROOT}/modules/gdx/contracts.c";\nimport {{Gdx,createApplication,Game,Host}} from "{ROOT}/modules/gdx/game.c";\n'+'''
let viewHost:Host|null=null;
export function closeViewHost(){
    if(viewHost!=null){viewHost.dispose();viewHost=null;}
}
export class ViewTrace {
    saved:any=null;
    desktop(){this.saved=Gdx.app; Gdx.app={getType(){return ApplicationType.Desktop;},postRunnable(task:any){task.run();}} as any;}
    restore(){Gdx.app=this.saved;}
    log="";
    prepare(){
        if(viewHost==null){
            const host=createApplication(new Game());
            host.frame(0,640,360);
            host.frame(125,640,360,1280,540);
            viewHost=host;
        }
        const trace=this;
        Gdx.gl={
            glEnable(n:number){trace.log+="glEnable/"+n;},
            glDisable(n:number){trace.log+="glDisable/"+n;},
            glViewport(x:number,y:number,w:number,h:number){trace.log+="glViewport/"+x+"/"+y+"/"+w+"/"+h;},
            glScissor(x:number,y:number,w:number,h:number){trace.log+="glScissor/"+x+"/"+y+"/"+w+"/"+h;}
        } as any;
    }
}
''')
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ViewTrace views.ts\n')
    return 'import probes.ViewTrace;\n', 'import {ViewTrace} from "./views.ts";\n'
