"""Input, graphics and audio as a program and its host share them: the services of a running application, the base classes
for hosts, textures that load again through the asset manager, and files read as buffers."""
import re
from pathlib import Path

from app_cases import run
from loaded_cases import IMAGE
from pixmap_cases import FAIL
from skin_file_cases import BEGIN as SKIN_BEGIN, END, ts
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
APP, GRAPHICS, INPUT, AUDIO = G+'Application', G+'Graphics', G+'Input', G+'Audio'
KEYS, SHOWN = G+'AbstractInput', G+'AbstractGraphics'
MODE, MONITOR = GRAPHICS+'$DisplayMode', GRAPHICS+'$Monitor'
SOUND, MUSIC = G+'audio.Sound', G+'audio.Music'
MANAGER, FILE, TEXT = G+'assets.AssetManager', G+'files.FileHandle', 'java.lang.String'
BEGIN = SKIN_BEGIN.replace('SkinTrace', 'DeviceTrace')


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def ask(expression, before=''):
    # Other cases leave a driver behind, and these answers must not come from it.
    return 'var bare=new DeviceTrace(); bare.undress(); '+run(f'if(frame==1) {{ {before}trace.add(""+({expression})); bare.dress(); Gdx.app.exit(); }}')


def services():
    """What a host without a screen or sensors answers in a running application."""
    numbers = 'getSafeInsetLeft getSafeInsetTop getSafeInsetBottom getSafeInsetRight getPpiX getPpiY getPpcX getPpcY getDensity'.split()
    for name in numbers:
        yield GRAPHICS, name+'()', ask(f'Gdx.graphics.{name}()==0')
    for name in 'supportsDisplayModeChange isFullscreen isGL30Available isGL31Available isGL32Available'.split():
        yield GRAPHICS, name+'()', ask(f'Gdx.graphics.{name}()')
    for name in 'getPrimaryMonitor getMonitor getMonitors getDisplayMode getBufferFormat getGL20 getGL30 getGL31 getGL32'.split():
        yield GRAPHICS, name+'()', ask(f'Gdx.graphics.{name}()==null')
    yield GRAPHICS, 'getDisplayModes()', ask('Gdx.graphics.getDisplayModes().length')
    for call in ('setFullscreenMode(null)', 'setWindowedMode(4,5)', 'getDisplayModes(null)==null', 'getDisplayMode(null)==null', 'newCursor(null,1,2)==null', 'supportsExtension("GL_none")'):
        name = call.split('(')[0]
        args = {'setFullscreenMode': MODE, 'setWindowedMode': 'int,int', 'getDisplayModes': MONITOR, 'getDisplayMode': MONITOR, 'newCursor': G+'graphics.Pixmap,int,int', 'supportsExtension': TEXT}[name]
        yield GRAPHICS, f'{name}({args})', ask('Gdx.graphics.'+call)
    quiet = {'setTitle("a")': TEXT, 'setUndecorated(true)': 'boolean', 'setResizable(true)': 'boolean', 'setVSync(true)': 'boolean', 'setForegroundFPS(0)': 'int', 'requestRendering()': '',
             'setCursor(null)': G+'graphics.Cursor', 'setSystemCursor(new DeviceTrace().hand())': G+'graphics.Cursor$SystemCursor', 'setContinuousRendering(false)': 'boolean'}
    for call, args in quiet.items():
        yield GRAPHICS, call.split('(')[0]+f'({args})', ask('Gdx.graphics.isContinuousRendering()', f'Gdx.graphics.setContinuousRendering(false); Gdx.graphics.{call}; ')
    yield GRAPHICS, 'isContinuousRendering()', ask('Gdx.graphics.isContinuousRendering()', 'Gdx.graphics.setContinuousRendering(false); ')
    yield GRAPHICS, 'getType()', ask('Gdx.graphics.getType().toString()')
    yield GRAPHICS, 'getFrameId()', run('trace.add(""+(Gdx.graphics.getFrameId()-frame)); if(frame==3) Gdx.app.exit();')
    yield GRAPHICS, 'getFramesPerSecond()', ask('Gdx.graphics.getFramesPerSecond()')
    yield GRAPHICS, 'getRawDeltaTime()', ask('Gdx.graphics.getRawDeltaTime()==Gdx.graphics.getDeltaTime()')
    yield GRAPHICS, 'getDeltaTime()', run('trace.add(""+(Gdx.graphics.getDeltaTime()>=0)); if(frame==2) Gdx.app.exit();')
    version = 'var v=Gdx.graphics.getGLVersion(); '
    yield GRAPHICS, 'getGLVersion()', ask('v.getType()+"/"+v.getMajorVersion()+v.getMinorVersion()+v.getReleaseVersion()+v.getVendorString()+v.getRendererString()', version)

    still = 'getAccelerometerX getAccelerometerY getAccelerometerZ getGyroscopeX getGyroscopeY getGyroscopeZ getAzimuth getPitch getRoll getRotation getX getY getDeltaX getDeltaY getPressure getCurrentEventTime'.split()
    for name in still:
        yield INPUT, name+'()', ask(f'Gdx.input.{name}()==0')
    for name in 'getX getY getDeltaX getDeltaY getPressure'.split():
        yield INPUT, name+'(int)', ask(f'Gdx.input.{name}(1)==0')
    for name in 'isTouched justTouched isCursorCatched'.split():
        yield INPUT, name+'()', ask(f'Gdx.input.{name}()')
    for call in ('isTouched(1)', 'isButtonPressed(0)', 'isButtonJustPressed(0)', 'isKeyPressed(29)', 'isKeyPressed(-1)', 'isKeyJustPressed(29)', 'isKeyJustPressed(-1)', 'isCatchKey(4)'):
        yield INPUT, call.split('(')[0]+'(int)', ask('Gdx.input.'+call)
    for kind in (3, 4, 5):
        yield INPUT, f'isPeripheralAvailable({INPUT}$Peripheral)', ask(f'Gdx.input.isPeripheralAvailable(new DeviceTrace().device({kind}))')
    yield INPUT, 'getNativeOrientation()', ask('Gdx.input.getNativeOrientation().toString()')
    yield INPUT, 'getRotationMatrix(float[])', ask('""+(m[0]==3)+(m[15]==4)', 'var m=new float[]{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,4}; Gdx.input.getRotationMatrix(m); ')
    quiet = {'setOnscreenKeyboardVisible(true)': 'boolean', 'setOnscreenKeyboardVisible(true,new DeviceTrace().typing())': f'boolean,{INPUT}$OnscreenKeyboardType', 'openTextInputField(null)': G+'input.NativeInputConfiguration', 'closeTextInputField(true)': 'boolean',
             'setKeyboardHeightObserver(null)': INPUT+'$KeyboardHeightObserver', 'vibrate(5)': 'int', 'vibrate(5,true)': 'int,boolean', 'vibrate(5,6,true)': 'int,int,boolean', 'vibrate(new DeviceTrace().light())': INPUT+'$VibrationType',
             'setCursorCatched(false)': 'boolean', 'setCursorPosition(1,2)': 'int,int', 'setCatchKey(4,false)': 'int,boolean'}
    for call, args in quiet.items():
        yield INPUT, call.split('(')[0]+f'({args})', ask('""+Gdx.input.isCursorCatched()+Gdx.input.isCatchKey(4)+Gdx.input.getX()+Gdx.input.getY()+Gdx.input.isTouched()', f'Gdx.input.{call}; ')
    yield G+'Gdx', 'input', ask('Gdx.input==Gdx.app.getInput()')
    yield G+'Gdx', 'audio', ask('Gdx.audio==Gdx.app.getAudio()')
    yield G+'Gdx', 'net', ask('Gdx.net==Gdx.app.getNet()')
    yield APP, 'getAudio()', ask('Gdx.app.getAudio()==Gdx.audio')
    yield APP, 'getNet()', ask('Gdx.app.getNet()==Gdx.net')


def bases():
    yield G+'Gdx', '<init>()', 'return new Gdx()!=new Gdx();'
    for method, args in [('onKeyboardHeightChanged(int)', '13'), ('onKeyboardShow(int)', '41'), ('onKeyboardHide()', '')]:
        yield INPUT+'$KeyboardHeightObserver', method, 'var g=new DeviceTrace(); g.keyboard().'+method.split('(')[0]+'('+args+'); return g.log;'
    yield G+'graphics.GL32$DebugProc', 'onMessage(int,int,int,int,java.lang.String)', 'var g=new DeviceTrace(); g.debugProc().onMessage(1,2,3,4,"warning"); return g.log;'

    make = 'var g=new DeviceTrace(); var i=g.keys(); '
    show = 'return ""+i.isKeyPressed({0})+i.isKeyJustPressed({0});'
    for key in ('29', '255', '256', '-1', '-2', '0'):
        for press in ('', 'g.press(i,29,true); ', 'g.press(i,255,true); g.press(i,29,false); '):
            for member in ('isKeyPressed(int)', 'isKeyJustPressed(int)'):
                yield KEYS, member, make+press+show.format(key)
    for calls in ('', 'i.setCatchKey(4,true); ', 'i.setCatchKey(4,true); i.setCatchKey(4,true); i.setCatchKey(4,false); ', 'i.setCatchKey(5,false); i.setCatchKey(-1,true); '):
        for member in ('isCatchKey(int)', 'setCatchKey(int,boolean)'):
            yield KEYS, member, make+calls+'return ""+i.isCatchKey(4)+i.isCatchKey(5)+i.isCatchKey(-1);'
    yield KEYS, '<init>()', make+'return g.count(i);'
    for ppi in ('0', '160', '401.5f', '-3', 'Float.POSITIVE_INFINITY', 'Float.MAX_VALUE', '80'):
        yield SHOWN, 'getDensity()', f'var g=new DeviceTrace(); return g.n(g.screened({ppi},4,6,1).getDensity());'
    for wide, back in ((4, 6), (3, 7), (5, 5), (100, 0)):
        yield SHOWN, 'getBackBufferScale()', f'var g=new DeviceTrace(); return g.n(g.screened(1,{wide},{back},1).getBackBufferScale());'
    for delta in ('0.25f', '0'):
        for member in ('getRawDeltaTime()', '<init>()'):
            yield SHOWN, member, f'var g=new DeviceTrace(); return g.n(g.screened(1,2,3,{delta}).getRawDeltaTime());'
    for values in ('640,480,60,32', '0,-1,2,3'):
        for member in ('width', 'height', 'refreshRate', 'bitsPerPixel', 'toString()'):
            yield MODE, member, f'var m=new DeviceTrace().mode({values}); return m.toString()+m.width+"/"+m.height+"/"+m.refreshRate+"/"+m.bitsPerPixel;'
    for member in ('virtualX', 'virtualY', 'name'):
        yield MONITOR, member, 'var m=new DeviceTrace().monitor(3,-4,"left"); return ""+m.virtualX+m.virtualY+m.name;'
    for owner, body in ((G+'Input$Keys', 'new DeviceTrace().empty(0)'), (G+'Input$Buttons', 'new DeviceTrace().empty(1)'), (G+'graphics.VertexAttributes$Usage', 'new DeviceTrace().empty(2)'), (G+'Version', 'new DeviceTrace().empty(3)')):
        yield owner, '<init>()', f'return {body};'
    yield G+'graphics.Camera', '<init>()', 'var g=new DeviceTrace(); return g.camera();'
    yield G+'math.Interpolation', '<init>()', 'var g=new DeviceTrace(); return g.easing();'


def files():
    start = BEGIN+IMAGE
    for name, extra in (('a.png', ''), ('gone', ''), ('.', ''), ('e', 'g.write("e",""); '), ('t', 'g.write("t","hé"); ')):
        yield FILE, 'map()', start+extra+safe(f'g.buffer(g.file("{name}",null).map());')+END
    for mode in ('READ_ONLY','PRIVATE'):
        yield FILE, 'map(java.nio.channels.FileChannel$MapMode)', start+f'g.mapping("{mode}"); '+END
    for kind, name in (('Texture', 'a.png'), ('Cubemap', 'a.zktx')):
        owner = G+'graphics.'+kind
        for way in range(4):
            body = start+safe(f'g.again{kind}({way});')+END
            yield owner, f'setAssetManager({MANAGER})', body
            yield owner, f'invalidateAll{kind}s({APP})', body


def sounds():
    yield MUSIC+'$OnCompletionListener', f'onCompletion({MUSIC})', BEGIN+'g.sounds(); g.write("a.ogg","x"); g.complete("a.ogg"); '+END
    for kind, owner, load in (('Sound', SOUND, 'newSound'), ('Music', MUSIC, 'newMusic')):
        body = BEGIN+f'g.sounds(); g.write("a.ogg","x"); g.play{kind}("a.ogg"); '+END
        for member, who in ((f'{load}({FILE})', AUDIO), ('dispose()', owner)):
            yield who, member, body


TYPES = (SOUND, MUSIC, MUSIC+'$OnCompletionListener', G+'audio.AudioDevice', G+'audio.AudioRecorder', GRAPHICS, INPUT, AUDIO, KEYS, SHOWN, MODE, MONITOR, INPUT+'$TextInputListener', INPUT+'$InputStringValidator', INPUT+'$KeyboardHeightObserver', G+'LifecycleListener',
         G+'input.NativeInputConfiguration$NativeInputCloseCallback', G+'input.TextInputWrapper', G+'utils.compression.ICodeProgress')


def fixtures():
    for group in (services, bases, files, sounds):
        yield from group()


def type_checks():
    for i, owner in enumerate(TYPES):
        yield owner, TYPE, f'new DeviceTrace().family({i})'


def cases():
    yield from type_checks()
    seen = {}
    for owner, member, body in fixtures():
        yield owner, member, f'deviceCase{seen.setdefault(body, len(seen))}()'


def bodies():
    return list(dict.fromkeys(body for _, _, body in fixtures()))


def helpers(language):
    java = language == 'java'
    for i, body in enumerate(bodies()):
        if java:
            yield f'static Object deviceCase{i}() {{ {body} }}\n'
        else:
            text = body.replace('Float.POSITIVE_INFINITY', 'Infinity').replace('Float.MAX_VALUE', '3.4028234663852886e38')
            text = re.sub(r'new AppStep\(\) \{ public void at\(int frame\) \{(.*)\} \}\); return', r'(frame:number)=>{\1}); return', text)
            yield f'function deviceCase{i}():any {{ {ts(text)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.assets.*;
import com.badlogic.gdx.audio.*;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.glutils.*;
import com.badlogic.gdx.input.*;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.utils.*;
import java.lang.reflect.Proxy;
public class DeviceTrace extends SkinTrace {
    /** Only the base class answers; a host supplies the rest. */
    public abstract static class Keyboard extends AbstractInput { void press(int key, boolean down) { pressedKeyCount += down ? 1 : -1; pressedKeys[key] = down; justPressedKeys[key] = down; keyJustPressed = down; } int count() { return pressedKeys.length + justPressedKeys.length + pressedKeyCount; } }
    static class Mode extends Graphics.DisplayMode { Mode(int w, int h, int rate, int bits) { super(w, h, rate, bits); } }
    static class Display extends Graphics.Monitor { Display(int x, int y, String name) { super(x, y, name); } }
    public Input.KeyboardHeightObserver keyboard() { return new Input.KeyboardHeightObserver() {
        public void onKeyboardHeightChanged(int n) { log += "height" + n; }
        public void onKeyboardShow(int n) { log += "show" + n; }
        public void onKeyboardHide() { log += "hide"; }
    }; }
    public GL32.DebugProc debugProc() { return (s,t,i,v,m) -> log += m + s + t + i + v; }
    public Input keys() { return %INPUT%; }
    public void press(Input i, int key, boolean down) { ((Keyboard)i).press(key, down); }
    public int count(Input i) { return ((Keyboard)i).count(); }
    public Graphics screened(float ppi, int wide, int back, float delta) { return %GRAPHICS%; }
    public Graphics.DisplayMode mode(int w, int h, int rate, int bits) { return new Mode(w, h, rate, bits); }
    public Graphics.Monitor monitor(int x, int y, String name) { return new Display(x, y, name); }
    public String camera() { Camera c = new Camera() { public void update() {} public void update(boolean all) {} }; return n(c.near) + n(c.far) + c.position + c.direction + c.up + n(c.viewportWidth); }
    public String easing() { Interpolation i = new Interpolation() { public float apply(float a) { return a * a; } }; return n(i.apply(0.5f)) + "/" + n(i.apply(2, 6, 0.5f)); }
    public void mapping(String mode) {
        FileHandle f = write("mapped", "abcd");
        java.nio.ByteBuffer b = f.map(mode.equals("PRIVATE") ? java.nio.channels.FileChannel.MapMode.PRIVATE : java.nio.channels.FileChannel.MapMode.READ_ONLY);
        log += "" + b.isReadOnly() + b.slice().isReadOnly() + b.asIntBuffer().isReadOnly();
        try { b.duplicate().put(0, (byte)88); } catch (java.nio.ReadOnlyBufferException e) { log += "locked"; }
        log += b.get(0) + f.readString();
    }
    public void buffer(java.nio.ByteBuffer b) { log += b.position() + "/" + b.limit() + b.isDirect() + ":"; for (int i = 0; i < b.limit(); i++) log += b.get(i) + ","; }
    private AssetManager store() { AssetManager m = new AssetManager(finds()); return m; }
    public void againTexture(int way) {
        AssetManager m = store(); m.load("a.png", Texture.class); m.finishLoading(); Texture t = m.get("a.png", Texture.class); t.setFilter(Texture.TextureFilter.Linear, Texture.TextureFilter.Nearest);
        if (way > 0) { m.setReferenceCount("a.png", 3); new Texture(file("b.png", null)); }
        log = ""; if (way != 1) Texture.setAssetManager(m); if (way == 3) Texture.clearAllTextures(Gdx.app);
        try { Texture.invalidateAllTextures(Gdx.app); log += m.getQueuedAssets(); m.finishLoading(); log += (m.get("a.png", Texture.class) == t) + "" + m.getReferenceCount("a.png") + t.getTextureObjectHandle() + t.getMinFilter() + Texture.getManagedStatus(); } finally { Texture.setAssetManager(null); }
    }
    public void againCubemap(int way) {
        Pixmap[] p = new Pixmap[6]; for (int i = 0; i < 6; i++) p[i] = new Pixmap(2, 2, Pixmap.Format.RGB888);
        FileHandle[] f = new FileHandle[6]; for (int i = 0; i < 6; i++) f[i] = file(i % 2 == 0 ? "c.png" : "d.png", null); for (int i = 0; i < 2; i++) PixmapIO.writePNG(f[i], p[i]);
        AssetManager m = store(); Cubemap c = new Cubemap(f[0], f[1], f[2], f[3], f[4], f[5]);
        com.badlogic.gdx.assets.loaders.CubemapLoader.CubemapParameter q = new com.badlogic.gdx.assets.loaders.CubemapLoader.CubemapParameter(); q.cubemapData = c.getCubemapData(); q.cubemap = c;
        file("a.zktx", "00"); m.load("a.zktx", Cubemap.class, q); m.finishLoading(); if (way > 0) m.setReferenceCount("a.zktx", 2);
        log = ""; if (way != 1) Cubemap.setAssetManager(m); if (way == 3) Cubemap.clearAllCubemaps(Gdx.app);
        try { Cubemap.invalidateAllCubemaps(Gdx.app); log += m.getQueuedAssets(); m.finishLoading(); log += (m.get("a.zktx", Cubemap.class) == c) + "" + m.getReferenceCount("a.zktx") + c.getTextureObjectHandle() + Cubemap.getManagedStatus(); } finally { Cubemap.setAssetManager(null); }
    }
    public void playSound(String name) { AssetManager m = store(); m.load(name, Sound.class); m.finishLoading(); log += m.get(name, Sound.class) != null; m.unload(name); }
    public void complete(String name) {
        Music music = Gdx.audio.newMusic(file(name,null));
        Music.OnCompletionListener listener = current -> log += current == music;
        listener.onCompletion(music); music.dispose();
    }
    public void playMusic(String name) { AssetManager m = store(); m.load(name, Music.class); m.finishLoading(); log += m.get(name, Music.class) != null; m.unload(name); }
    public Cursor.SystemCursor hand() { return Cursor.SystemCursor.Hand; }
    public Input.OnscreenKeyboardType typing() { return Input.OnscreenKeyboardType.Email; }
    public Input.VibrationType light() { return Input.VibrationType.LIGHT; }
    public Input.Peripheral device(int i) { return Input.Peripheral.values()[i]; }
    private GL20 oldGl, old20; private GL30 old30; private GL31 old31; private GL32 old32;
    public void undress() { oldGl = Gdx.gl; old20 = Gdx.gl20; old30 = Gdx.gl30; old31 = Gdx.gl31; old32 = Gdx.gl32; Gdx.gl = Gdx.gl20 = null; Gdx.gl30 = null; Gdx.gl31 = null; Gdx.gl32 = null; }
    public void dress() { Gdx.gl = oldGl; Gdx.gl20 = old20; Gdx.gl30 = old30; Gdx.gl31 = old31; Gdx.gl32 = old32; }
    public boolean empty(int i) { Object v = i == 0 ? new Input.Keys() : i == 1 ? new Input.Buttons() : i == 2 ? new VertexAttributes.Usage() : new Version(); return v != null; }
    @Override public String family(int i) { return new Class[] {%CLASSES%}[i].getSimpleName(); }
}
"""

TS = r'''
export class DeviceTrace extends SkinTrace {
    keyboard():KeyboardHeightObserver { return {
        onKeyboardHeightChanged:(n:number)=>{this.log+="height"+n;},
        onKeyboardShow:(n:number)=>{this.log+="show"+n;},
        onKeyboardHide:()=>{this.log+="hide";}
    }; }
    debugProc():DebugProc { return {onMessage:(s:number,t:number,i:number,v:number,m:string)=>{this.log+=m+s+t+i+v;}}; }
    keys():any { return new AbstractInput(); }
    press(i:any,key:number,down:boolean):void { i.pressedKeyCount+=down ? 1 : -1; i.pressedKeys[key]=down; i.justPressedKeys[key]=down; i.keyJustPressed=down; }
    count(i:any):number { return i.pressedKeys.length+i.justPressedKeys.length+i.pressedKeyCount; }
    screened(ppi:number,wide:number,back:number,delta:number):any { const v:any=new AbstractGraphics(); v.getPpiX=()=>ppi; v.getWidth=()=>wide; v.getBackBufferWidth=()=>back; v.getDeltaTime=()=>delta; return v; }
    mode(w:number,h:number,rate:number,bits:number):any { return new DisplayMode(w,h,rate,bits); }
    monitor(x:number,y:number,name:string):any { return new Monitor(x,y,name); }
    camera():string { const c:any=new Camera(); return this.n(c.near)+this.n(c.far)+c.position.toString()+c.direction.toString()+c.up.toString()+this.n(c.viewportWidth); }
    easing():string { const i:any=new Interpolation((a:number)=>a*a); return this.n(i.apply(0.5))+"/"+this.n(i.apply(2,6,0.5)); }
    mapping(mode:string):void {
        const f=this.write("mapped","abcd"), b=f.map(mode==="PRIVATE" ? MapMode.PRIVATE : MapMode.READ_ONLY);
        this.log+=""+b.isReadOnly()+b.slice().isReadOnly()+b.asIntBuffer().isReadOnly();
        try { b.duplicate().put(0,88); } catch(e:any) { if(e.name!=="ReadOnlyBufferException") throw e; this.log+="locked"; }
        this.log+=b.get(0)+f.readString();
    }
    buffer(b:any):void { this.log+=b.position()+"/"+b.limit()+b.isDirect()+":"; for(let i=0;i<b.limit();i++) this.log+=b.get(i)+","; }
    store():any { return new AssetManager(this.finds()); }
    againTexture(way:number):void {
        const m=this.store(); m.load("a.png",AssetTexture); m.finishLoading(); const t:any=m.get("a.png",AssetTexture); t.setFilter(TextureFilter.Linear,TextureFilter.Nearest);
        if(way>0) { m.setReferenceCount("a.png",3); new AssetTexture(this.file("b.png",null)); }
        this.log=""; if(way!==1) AssetTexture.setAssetManager(m); if(way===3) AssetTexture.clearAllTextures(Gdx.app);
        try { AssetTexture.invalidateAllTextures(Gdx.app); this.log+=m.getQueuedAssets(); m.finishLoading(); this.log+=(m.get("a.png",AssetTexture)===t)+""+m.getReferenceCount("a.png")+t.getTextureObjectHandle()+t.getMinFilter().toString()+AssetTexture.getManagedStatus(); } finally { AssetTexture.setAssetManager(null); }
    }
    againCubemap(way:number):void {
        const f:any[]=[]; for(let i=0;i<6;i++) f.push(this.file(i%2===0 ? "c.png" : "d.png",null)); for(let i=0;i<2;i++) PixmapIO.writePNG(f[i],new Pixmap(2,2,Format.RGB888));
        const m=this.store(), c:any=new Cubemap(f[0],f[1],f[2],f[3],f[4],f[5]), q:any=new CubemapParameter(); q.cubemapData=c.getCubemapData(); q.cubemap=c;
        this.file("a.zktx","00"); m.load("a.zktx",Cubemap,q); m.finishLoading(); if(way>0) m.setReferenceCount("a.zktx",2);
        this.log=""; if(way!==1) Cubemap.setAssetManager(m); if(way===3) Cubemap.clearAllCubemaps(Gdx.app);
        try { Cubemap.invalidateAllCubemaps(Gdx.app); this.log+=m.getQueuedAssets(); m.finishLoading(); this.log+=(m.get("a.zktx",Cubemap)===c)+""+m.getReferenceCount("a.zktx")+c.getTextureObjectHandle()+Cubemap.getManagedStatus(); } finally { Cubemap.setAssetManager(null); }
    }
    playSound(name:string):void { const m=this.store(); m.load(name,Sound); m.finishLoading(); this.log+=m.get(name,Sound)!==null; m.unload(name); }
    complete(name:string):void {
        const music=Gdx.audio.newMusic(this.file(name,null));
        const listener:OnCompletionListener={onCompletion:(current:Music)=>{this.log+=current===music;}};
        listener.onCompletion(music); music.dispose();
    }
    playMusic(name:string):void { const m=this.store(); m.load(name,Music); m.finishLoading(); this.log+=m.get(name,Music)!==null; m.unload(name); }
    hand():any { return SystemCursor.Hand; }
    typing():any { return OnscreenKeyboardType.Email; }
    light():any { return VibrationType.LIGHT; }
    device(i:number):any { return Peripheral.values()[i]; }
    drivers:any[]=[];
    undress():void { const G:any=Gdx; for(const name of ["gl","gl20","gl30","gl31","gl32"]) { this.drivers.push(G[name]); G[name]=null; } }
    dress():void { const G:any=Gdx; for(const name of ["gl","gl20","gl30","gl31","gl32"]) G[name]=this.drivers.shift(); }
    empty(i:number):boolean { const T:any=[KeyCodes,MouseButtons,VertexUsage,VersionType][i]; return new T()!==null; }
    family(i:number):string { return ClassReflection.getSimpleName(([%CLASSES%] as any[])[i]); }
}
'''

NAMES = {
    'files': 'MapMode', 'gl': 'DebugProc', 'devices': 'AbstractInput AbstractGraphics DisplayMode Monitor Input Audio TextInputListener KeyboardHeightObserver AudioDevice AudioRecorder OnCompletionListener', 'audio': 'Sound Music',
    'game': 'Graphics LifecycleListener', 'records': 'InputStringValidator NativeInputCloseCallback TextInputWrapper CubemapParameter', 'compression': 'ICodeProgress', 'vector3': 'Camera', 'math': 'Interpolation',
    'assets': 'AssetManager', 'contracts': 'TextureFilter Format SystemCursor OnscreenKeyboardType VibrationType Peripheral', 'pixmaps': 'Pixmap PixmapIO', 'textures': 'Cubemap',
}


def stubs(owner, base, done, own):
    """A subclass for the JVM. The compiler wants every method, but only these few run."""
    from run import lines, reference
    out = own
    for line in lines('javap', '-cp', reference(), owner):
        found = re.match(r'\s*public abstract ([\w.$\[\]]+) (\w+)\((.*)\);', line)
        if found and found[2] not in done:
            kind, name, args = found.groups()
            args = ', '.join(f'{a.strip()} a{i}' for i, a in enumerate(args.split(',')) if a)
            result = '' if kind == 'void' else ' return false;' if kind == 'boolean' else ' return 0;' if kind in ('int', 'long', 'float') else ' return null;'
            out += f' public {kind} {name}({args}) {{{result}}}'.replace('$', '.')
    return f'new {base}() {{{out} }}'


def java_source():
    """Run javap before the verifier can snapshot partially written client files."""
    short = [n.replace(G, '').split('.')[-1] for n in TYPES]
    keyboard = stubs(INPUT, 'Keyboard', ('isKeyPressed', 'isKeyJustPressed', 'setCatchKey', 'isCatchKey'), '')
    graphics = stubs(GRAPHICS, 'AbstractGraphics', ('getRawDeltaTime', 'getDensity', 'getBackBufferScale', 'getPpiX', 'getWidth', 'getBackBufferWidth', 'getDeltaTime'), ' public float getPpiX() { return ppi; } public int getWidth() { return wide; } public int getBackBufferWidth() { return back; } public float getDeltaTime() { return delta; }')
    classes = ', '.join(n.replace('$', '.') + '.class' for n in short)
    return (JAVA.replace('%CLASSES%', classes)
            .replace('%INPUT%', keyboard)
            .replace('%GRAPHICS%', graphics)
            .replace('import com.badlogic.gdx.utils.*;', 'import com.badlogic.gdx.utils.*;\n'
                     'import com.badlogic.gdx.utils.compression.ICodeProgress;\n'
                     'import com.badlogic.gdx.files.FileHandle;'))


def imports(directory, source):
    directory = Path(directory)
    short = [n.replace(G, '').split('.')[-1] for n in TYPES]
    M = f'"{ROOT}/modules/gdx/'
    (directory/'fixture/DeviceTrace.java').write_text(source)
    trace = directory/'gl-trace.ts'
    text = trace.read_text()
    held = set(re.findall(r'\b\w+\b', ' '.join(n.split(' as ')[-1] for line in re.findall(r'import (?:type )?\{([^}]*)\}', text) for n in line.split(','))))
    head = f'import {{Keys as KeyCodes, Buttons as MouseButtons, Usage as VertexUsage, Version as VersionType}} from {M}contracts.c";\n'
    for module, names in NAMES.items():
        wanted = [n for n in names.split() if n not in held]
        if wanted:
            head += f'import {{{", ".join(wanted)}}} from {M}{module}.c";\n'
    trace.write_text(head+text+TS.replace('%CLASSES%', ','.join(n.split('$')[-1] for n in short)))
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.DeviceTrace gl-trace.ts\n')
    return 'import probes.DeviceTrace;\n', f'import {{DeviceTrace}} from "./gl-trace.ts";\n'
