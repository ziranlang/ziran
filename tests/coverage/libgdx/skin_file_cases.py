"""Skin files, and small classes: frame rate log, pauseable work, HSV colors, clipboard and interfaces.
SkinTrace writes skin, font and atlas files and says what a skin has read from them."""
from pathlib import Path

from loaded_cases import PLAIN
from pixmap_cases import FAIL
from particle_batch_cases import BEGIN as SPECK_BEGIN, END, ts
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
UI, U, FILE, ATLAS = G+'scenes.scene2d.ui.', G+'utils.', G+'files.FileHandle', G+'graphics.g2d.TextureAtlas'
SKIN, LOADER = UI+'Skin', G+'assets.loaders.SkinLoader'
COLOR, SPRITE, BATCH = G+'graphics.Color', G+'graphics.g2d.PolygonSprite', G+'graphics.g2d.PolygonSpriteBatch'
LIST, STREAMS, HTTP = U+'SortedIntList$Iterator', U+'StreamUtils', G+'net.HttpRequestBuilder'
THREAD, FPS, NATIVES, CLIP = U+'PauseableThread', G+'graphics.FPSLogger', U+'GdxNativesLoader', U+'Clipboard'
SHAPE, LISTENER = G+'math.Shape2D', G+'ApplicationListener'
BEGIN = SPECK_BEGIN.replace('ParticleTrace', 'SkinTrace')

COLORS = 'Color:{red:{r:1,g:0,b:0,a:0.5},sky:{hex:88ccff},own:{hex:\'#11223344\'},same:red,blank:{}}'
FONT = 'BitmapFont:{default:{file:x.fnt}}'
FILES = {
    'colors': '{%s}' % COLORS,
    'long names': '{com.badlogic.gdx.graphics.Color:{red:{r:1}},com.badlogic.gdx.graphics.g2d.BitmapFont:{default:{file:x.fnt}}}',
    'fonts': '{BitmapFont:{default:{file:x.fnt},flip:{file:x.fnt,flip:true},big:{file:x.fnt,scaledSize:18,markupEnabled:true,useIntegerPositions:false}}}',
    'tints': '{%s,TintedDrawable:{shade:{name:a,color:red},glow:{name:b,color:{r:0,g:1,b:0,a:1}}}}' % COLORS,
    'labels': '{%s,%s,LabelStyle:{default:{font:default,fontColor:sky,background:a},plain:{font:default},child:{parent:default,fontColor:{r:1,g:1}}}}' % (COLORS, FONT),
    'buttons': '{%s,%s,ButtonStyle:{default:{up:a,down:b,pressedOffsetX:2,unpressedOffsetY:-1.5}},TextButtonStyle:{default:{parent:default,font:default,fontColor:red,over:b},toggle:{parent:default,checked:a}}}' % (COLORS, FONT),
    'nested': '{%s,%s,ScrollPaneStyle:{default:{background:a,vScrollKnob:b}},ListStyle:{default:{font:default,selection:b,fontColorSelected:sky}},SelectBoxStyle:{default:{font:default,background:b,scrollStyle:default,listStyle:default},inline:{font:default,scrollStyle:{corner:a},listStyle:{font:default,selection:a}}},TextTooltipStyle:{default:{label:{font:default},wrapWidth:70}},WindowStyle:{default:{titleFont:default,titleFontColor:red,background:a}}}' % (COLORS, FONT),
    'fields': '{%s,%s,TextFieldStyle:{default:{font:default,fontColor:red,cursor:a,selection:b,messageFont:default,messageFontColor:sky}},SliderStyle:{default-horizontal:{background:a,knob:b}},TreeStyle:{default:{plus:a,minus:b}},CheckBoxStyle:{default:{checkboxOn:a,checkboxOff:b,font:default}}}' % (COLORS, FONT),
    'empty': '{}', 'no class': '{Nothing:{a:{b:1}}}', 'no color': '{LabelStyle:{default:{fontColor:gone}}}',
    'no field': '{LabelStyle:{default:{other:1}}}', 'no parent': '{ButtonStyle:{default:{parent:gone}}}', 'no font': '{BitmapFont:{default:{file:gone.fnt}}}',
    'bad font': '{BitmapFont:{default:{file:bad.fnt}}}', 'no tint': '{TintedDrawable:{a:{name:a}}}', 'no picture': '{%s,TintedDrawable:{a:{name:gone,color:red}}}' % COLORS,
    'not json': '{Color:[}',
}


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def skins():
    for name, text in FILES.items():
        text = text.replace('"', '\\"')
        for way, member in (('0', f'<init>({FILE})'), ('1', f'<init>({FILE},{ATLAS})'), ('2', f'load({FILE})'), ('3', f'<init>({FILE})'), ('4', None)):
            body = BEGIN+safe(f'g.read(g.skin("{text}",{way}));')+END
            if member:
                yield SKIN, member, body
            else:
                yield LOADER, f'loadSync({G}assets.AssetManager,java.lang.String,{FILE},{LOADER}$SkinParameter)', body
    yield SKIN, f'load({FILE})', BEGIN+safe('new Skin().load(g.file("gone.json",null));')+END


def colors():
    new = 'var c=new Color(0.1f,0.2f,0.3f,0.4f); '
    show = 'return g.n(c.r)+"/"+g.n(c.g)+"/"+g.n(c.b)+"/"+g.n(c.a);'
    for h in ('0', '30', '60', '119.5f', '120', '200', '240', '275', '300', '359.9f', '360', '420', '-60', '-1', '1000'):
        for sv in ('1,1', '0.5f,0.25f', '0,0.7f', '2,3'):
            yield COLOR, 'fromHsv(float,float,float)', 'var g=new SkinTrace(); '+new+f'c.fromHsv({h},{sv}); '+show
        yield COLOR, 'fromHsv(float[])', 'var g=new SkinTrace(); '+new+f'g.log+=c.fromHsv(new float[]{{{h},0.5f,0.75f}})==c; '+show
    for rgb in ('0,0,0', '1,1,1', '1,0,0', '0,1,0', '0,0,1', '0.2f,0.7f,0.3f', '0.9f,0.1f,0.8f', '0.9f,0.8f,0.1f', '0.5f,0.5f,0.5f', '0.1f,0.1f,0.4f'):
        yield COLOR, 'toHsv(float[])', f'var g=new SkinTrace(); g.reals(new Color({rgb},1).toHsv(new float[]{{9,9,9}})); return g.log;'
    for rgba in ('0.5f,0.25f,0.75f,1', '0,1,0,0.6f', '1,0,0,0.1f', '0.3f,0.3f,0.3f,0.9f'):
        yield COLOR, f'abgr8888ToColor({COLOR},float)', 'var g=new SkinTrace(); '+new+f'Color.abgr8888ToColor(c,new Color({rgba}).toFloatBits()); '+show


def smalls():
    for bound in ('', '5', '60', '61'):
        for more in ('', 'l.setBound(100); ', 'l.setBound(3); '):
            body = BEGIN+f'var l=new FPSLogger({bound}); {more}l.log(); g.later(l);'+END
            yield FPS, '<init>(int)' if bound else '<init>()', body
            yield FPS, 'setBound(int)' if more else 'log()', body
    for count in (1, 3):
        run = f'var g=new SkinTrace(); g.work({count}); return g.log;'
        for member in ('<init>(java.lang.Runnable)', 'run()', 'stopThread()'):
            yield THREAD, member, run
    pause = 'var g=new SkinTrace(); var t=g.work(1); g.log+=t.isPaused(); t.onPause(); g.log+=t.isPaused(); t.onResume(); g.log+=t.isPaused(); t.onPause(); t.stopThread(); g.log+=t.isPaused(); t.run(); return g.log;'
    for member in ('onPause()', 'onResume()', 'isPaused()'):
        yield THREAD, member, pause
    natives = 'GdxNativesLoader.load(); var a=GdxNativesLoader.disableNativesLoading; GdxNativesLoader.disableNativesLoading=true; GdxNativesLoader.load(); var b=GdxNativesLoader.disableNativesLoading; GdxNativesLoader.disableNativesLoading=a; return ""+b+(new GdxNativesLoader()!=null);'
    for member in ('<init>()', 'load()', 'disableNativesLoading'):
        yield NATIVES, member, natives
    for shape in range(5):
        for member in ('contains(float,float)', f'contains({G}math.Vector2)'):
            yield SHAPE, member, f'var g=new SkinTrace(); g.inside({shape}); return g.log;'
    for steps in ('', 'n', 'nn', 'nnn', 'r', 'nr', 'nrr', 'nnrn', 'nnnr', 'nsn', 'nnrs', 'nrnr'):
        for member in ('<init>('+U+'SortedIntList)', 'reset()'):
            yield LIST, member, 'var g=new SkinTrace(); '+safe(f'g.walk("{steps}");')+'return g.log;'
    for form in range(5):
        for size in (0, 3, 9):
            yield STREAMS, 'copyStream(java.io.InputStream,java.nio.ByteBuffer'+(')' if form == 0 else ',int)' if form < 3 else ',byte[])'), f'var g=new SkinTrace(); g.pour({form},{size}); return g.log;'
    for value in ('new Vector2(1,2)', '"a"', '5', 'new Color(1,0,0,1)'):
        for member in ('jsonContent(java.lang.Object)', 'json'):
            yield HTTP, member, f'var g=new SkinTrace(); g.send({value}); return g.log;'
    yield HTTP, 'jsonContent(java.lang.Object)', 'var g=new SkinTrace(); '+safe('new HttpRequestBuilder().jsonContent("a");')+'return g.log;'
    for alpha in ('', ',1', ',0.5f', ',0', ',2'):
        yield SPRITE, f'draw({BATCH}'+(',float)' if alpha else ')'), BEGIN+f'g.fan("{alpha}".length()>0,{alpha[1:] or "1"});'+END
    for call in ('create()', 'resize(3,4)', 'render()', 'pause()', 'resume()', 'dispose()'):
        name = call.split('(')[0]
        yield LISTENER, 'resize(int,int)' if name == 'resize' else name+'()', f'var g=new SkinTrace(); g.host().{call}; return g.log;'


def fixtures():
    for group in (skins, colors, smalls):
        yield from group()


TYPES = (THREAD, FPS, NATIVES, CLIP, SHAPE, G+'math.Vector', G+'graphics.Cursor', G+'ApplicationLogger', UI+'TextField$TextFieldListener', G+'graphics.GL32$DebugProc', G+'graphics.TextureData', LIST)


def type_checks():
    for i, owner in enumerate(TYPES):
        yield owner, TYPE, f'new SkinTrace().family({i})'


def cases():
    yield from type_checks()
    for i, (owner, member, _) in enumerate(fixtures()):
        yield owner, member, f'skinFileCase{i}()'


def helpers(language):
    java = language == 'java'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object skinFileCase{i}() {{ {body} }}\n' if java else f'function skinFileCase{i}():any {{ {ts(body).replace(".length()", ".length")} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.assets.*;
import com.badlogic.gdx.assets.loaders.*;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.net.HttpRequestBuilder;
import com.badlogic.gdx.scenes.scene2d.ui.*;
import com.badlogic.gdx.scenes.scene2d.utils.*;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.Array;
import java.io.*;
import java.lang.reflect.Field;
import java.nio.ByteBuffer;
public final class SkinTrace extends ObjectTrace {
    private Texture sheet;
    @Override public String text(Object o) { return o == null ? "null" : super.text(o); }
    public Skin skin(String text, int way) {
        sheet = paper(); TextureAtlas atlas = new TextureAtlas(); atlas.addRegion("a", sheet, 0, 0, 1, 1); atlas.addRegion("b", sheet, 1, 0, 1, 2); atlas.addRegion("x", sheet, 0, 0, 2, 2);
        write("x.fnt", "%FONT%"); write("bad.fnt", "nothing"); FileHandle f = write("own.json", text); log = "";
        if (way == 0) { Skin s = new Skin(f); s.dispose(); }
        if (way == 1) return new Skin(f, atlas);
        if (way == 3) { file("a.png", "%PICTURE%"); write("own.atlas", "a.png\nsize:2,2\nformat:RGB565\nfilter:Nearest,Nearest\nrepeat:none\na\nbounds:0,0,1,1\nb\nbounds:1,0,1,2\nsplit:0,0,1,1\nx\nbounds:0,0,2,2\n"); return new Skin(f); }
        if (way == 4) {
            AssetManager m = new AssetManager(finds(), false); m.setLoader(TextureAtlas.class, new SynchronousAssetLoader<TextureAtlas, AssetLoaderParameters<TextureAtlas>>(finds()) {
                public Array<AssetDescriptor> getDependencies(String name, FileHandle file, AssetLoaderParameters<TextureAtlas> p) { return null; }
                public TextureAtlas load(AssetManager manager, String name, FileHandle file, AssetLoaderParameters<TextureAtlas> p) { return atlas; }
            });
            m.load("any.atlas", TextureAtlas.class); while (!m.update()) {}
            ObjectMap<String, Object> more = new ObjectMap<String, Object>(); more.put("extra", new Color(0, 0, 1, 1)); return new SkinLoader(finds()).loadSync(m, "own.json", f, new SkinLoader.SkinParameter("any.atlas", more));
        }
        Skin s = new Skin(); s.addRegions(atlas); s.load(f); return s;
    }
    private String value(Object v) {
        if (v == null) return "null";
        if (v instanceof Float) return n((Float)v);
        if (v instanceof BitmapFont) { BitmapFont f = (BitmapFont)v; return "font" + n(f.getCapHeight()) + "/" + n(f.getScaleX()) + f.isFlipped() + f.getData().markupEnabled + f.usesIntegerPositions() + f.getRegions().size; }
        if (v instanceof BaseDrawable) { BaseDrawable d = (BaseDrawable)v; return d.getClass().getSimpleName() + ":" + d.getName() + n(d.getMinWidth()) + "x" + n(d.getMinHeight()); }
        if (v instanceof Color) return v.toString();
        if (v.getClass().getSimpleName().endsWith("Style")) return style(v);
        return v.toString();
    }
    private String style(Object v) {
        String out = v.getClass().getSimpleName() + "{";
        for (String name : %FIELDS%) { try { Field f = v.getClass().getField(name); Object held = f.get(v); if (held != null && !(held instanceof Float && (Float)held == 0)) out += name + "=" + value(held) + ","; } catch (ReflectiveOperationException e) {} }
        return out + "}";
    }
    public void read(Skin s) {
        for (Class<?> type : new Class<?>[] {Color.class, BitmapFont.class, Drawable.class, Label.LabelStyle.class, Button.ButtonStyle.class, TextButton.TextButtonStyle.class, ScrollPane.ScrollPaneStyle.class, List.ListStyle.class, SelectBox.SelectBoxStyle.class, TextTooltip.TextTooltipStyle.class, Window.WindowStyle.class, TextField.TextFieldStyle.class, Slider.SliderStyle.class, Tree.TreeStyle.class, CheckBox.CheckBoxStyle.class}) {
            ObjectMap<String, ?> all = s.getAll(type); if (all == null) continue;
            Array<String> names = all.keys().toArray(); names.sort(); for (String name : names) log += "\n" + type.getSimpleName() + "." + name + "=" + value(all.get(name));
        }
        log += s.getAtlas() == null;
    }
    public void later(FPSLogger l) { final int[] frames = {60}; Graphics held = Gdx.graphics; Gdx.graphics = (Graphics)java.lang.reflect.Proxy.newProxyInstance(getClass().getClassLoader(), new Class<?>[] {Graphics.class}, (p, m, a) -> m.getName().equals("getFramesPerSecond") ? frames[0] : m.invoke(held, a));
        Application app = Gdx.app; Gdx.app = (Application)java.lang.reflect.Proxy.newProxyInstance(getClass().getClassLoader(), new Class<?>[] {Application.class}, (p, m, a) -> { if (m.getName().equals("log")) { log += a[0] + "=" + a[1] + ";"; return null; } return m.invoke(app, a); });
        l.log(); long start = System.nanoTime(); while (System.nanoTime() - start < 1010000000L) {} l.log(); l.log(); Gdx.graphics = held; Gdx.app = app; }
    public PauseableThread work(int count) { final PauseableThread[] held = {null}; final int[] left = {count}; held[0] = new PauseableThread(() -> { log += "work" + left[0] + ";"; if (--left[0] == 0) held[0].stopThread(); }); if (count > 0) { held[0].run(); held[0].run(); } return count > 0 ? new PauseableThread(() -> { log += "never"; }) : held[0]; }
    public void inside(int i) { Shape2D s = i == 0 ? new Circle(1, 1, 2) : i == 1 ? new Rectangle(0, 0, 3, 2) : i == 2 ? new Ellipse(1, 1, 4, 2) : i == 3 ? new Polygon(new float[] {0, 0, 4, 0, 0, 4}) : new Polyline(new float[] {0, 0, 4, 0}); for (float x : new float[] {-1, 0, 0.5f, 1.9f, 3}) { log += s.contains(x, 1) + "" + s.contains(new Vector2(x, 0.25f)) + ","; } }
    public void walk(String steps) {
        SortedIntList<String> l = new SortedIntList<String>(); l.insert(5, "e"); l.insert(1, "a"); l.insert(3, "c"); SortedIntList<String>.Iterator it = l.new Iterator();
        for (char c : steps.toCharArray()) { if (c == 'n') { SortedIntList.Node<String> v = it.next(); log += v.index + v.value; } if (c == 'r') it.remove(); if (c == 's') log += it.reset() == it; log += it.hasNext(); }
        log += l.size(); for (SortedIntList.Node<String> v : l) log += v.value;
    }
    public void pour(int form, int size) {
        byte[] data = new byte[size]; for (int i = 0; i < size; i++) data[i] = (byte)(i * 40); ByteBuffer to = BufferUtils.newByteBuffer(12); to.position(2); InputStream in = new ByteArrayInputStream(data);
        try { if (form == 0) StreamUtils.copyStream(in, to); if (form == 1) StreamUtils.copyStream(in, to, 2); if (form == 2) StreamUtils.copyStream(in, to, 64); if (form == 3) log += StreamUtils.copyStream(in, to, new byte[4]); if (form == 4) log += StreamUtils.copyStream(in, to, new byte[1]); } catch (IOException e) { log += "io"; }
        log += to.position() + "/" + to.limit() + ":"; for (int i = 0; i < to.limit(); i++) log += to.get(i) + ",";
    }
    public void send(Object v) { Net.HttpRequest r = new HttpRequestBuilder().newRequest().method("POST").url("a").jsonContent(v).build(); log += r.getContent() + r.getHeaders().get("Content-Type") + HttpRequestBuilder.json.toJson(v); }
    public void fan(boolean faded, float alpha) {
        PolygonSprite s = new PolygonSprite(new PolygonRegion(new TextureRegion(paper()), new float[] {0, 0, 2, 0, 0, 2}, new short[] {0, 1, 2})); s.setPosition(3, 4); s.setRotation(30); s.setColor(1, 0.5f, 0.25f, 0.8f); log = "";
        PolygonSpriteBatch b = new PolygonSpriteBatch(10, new ShaderProgram("a", "b")) { @Override public void draw(Texture t, float[] v, int from, int count, short[] order, int start, int size) { reals(v); log += from + "/" + count + "/" + start + "/" + size + order.length + (t == s.getRegion().getRegion().getTexture()) + ";"; } };
        log = ""; if (faded) s.draw(b, alpha); else s.draw(b); log += s.getColor();
    }
    public ApplicationListener host() { Game game = new Game() { @Override public void create() { log += "create"; } }; game.setScreen(new Screen() { public void show() {} public void render(float t) { log += "render"; } public void resize(int w, int h) { log += "resize" + w + h; } public void pause() { log += "pause"; } public void resume() { log += "resume"; } public void hide() { log += "hide"; } public void dispose() {} }); log = ""; return game; }
    @Override public String family(int i) { return new Class[] {PauseableThread.class, FPSLogger.class, GdxNativesLoader.class, Clipboard.class, Shape2D.class, Vector.class, Cursor.class, ApplicationLogger.class, TextField.TextFieldListener.class, GL32.DebugProc.class, TextureData.class, SortedIntList.Iterator.class}[i].getSimpleName(); }
}
"""

FIELDS = ('font fontColor background up down over checked pressedOffsetX unpressedOffsetY corner hScroll vScrollKnob selection fontColorSelected fontColorUnselected scrollStyle listStyle label wrapWidth '
          'titleFont titleFontColor cursor messageFont messageFontColor knob plus minus checkboxOn checkboxOff').split()

TS = r'''
const SKIN_TYPES:any[]=[Color,BitmapFont,Drawable,LabelStyle,ButtonStyle,TextButtonStyle,ScrollPaneStyle,ListStyle,SelectBoxStyle,TextTooltipStyle,WindowStyle,TextFieldStyle,SliderStyle,TreeStyle,CheckBoxStyle];
export class SkinTrace extends ObjectTrace {
    skin(text:string,way:number):any {
        const sheet=this.paper(), atlas:any=new TextureAtlas(); atlas.addRegion("a",sheet,0,0,1,1); atlas.addRegion("b",sheet,1,0,1,2); atlas.addRegion("x",sheet,0,0,2,2);
        this.write("x.fnt","%FONT%"); this.write("bad.fnt","nothing"); const f=this.write("own.json",text); this.log="";
        if(way===0) { const s:any=new Skin(f); s.dispose(); }
        if(way===1) return new Skin(f,atlas);
        if(way===3) { this.file("a.png","%PICTURE%"); this.write("own.atlas","a.png\nsize:2,2\nformat:RGB565\nfilter:Nearest,Nearest\nrepeat:none\na\nbounds:0,0,1,1\nb\nbounds:1,0,1,2\nsplit:0,0,1,1\nx\nbounds:0,0,2,2\n"); return new Skin(f); }
        if(way===4) {
            const m:any=new AssetManager(this.finds(),false), l:any=new SynchronousAssetLoader(this.finds()); l.getDependencies=()=>null; l.load=()=>atlas; m.setLoader(TextureAtlas,l);
            m.load("any.atlas",TextureAtlas); while(!m.update()) {}
            const more:any=new ObjectMap<string,any>(); more.put("extra",new Color(0,0,1,1)); return new SkinLoader(this.finds()).loadSync(m,"own.json",f,new SkinParameter("any.atlas",more));
        }
        const s:any=new Skin(); s.addRegions(atlas); s.load(f); return s;
    }
    value(v:any):string {
        if(v===null) return "null";
        if(typeof v==="number") return this.n(v);
        const name=v.__gdxConcreteClass.split(".").pop();
        if(name==="BitmapFont") return "font"+this.n(v.getCapHeight())+"/"+this.n(v.getScaleX())+v.isFlipped()+v.getData().markupEnabled+v.usesIntegerPositions()+v.getRegions().size;
        if(name==="Color") return v.toString();
        if(name.endsWith("Style")) return this.style(v,name);
        return name+":"+v.getName()+this.n(v.getMinWidth())+"x"+this.n(v.getMinHeight());
    }
    style(v:any,type:string):string { let out=type+"{"; for(const name of %FIELDS%) { const held=v[name]; if(held!==null&&held!==undefined&&held!==0) out+=name+"="+this.value(held)+","; } return out+"}"; }
    read(s:any):void {
        for(const type of SKIN_TYPES) {
            const all=s.getAll(type); if(all===null) continue;
            const names=all.keys().toArray(); names.sort(); for(let i=0;i<names.size;i++) this.log+="\n"+ClassReflection.getSimpleName(type)+"."+names.get(i)+"="+this.value(all.get(names.get(i)));
        }
        this.log+=s.getAtlas()===null;
    }
    later(l:any):void {
        const graphics=Gdx.graphics, app=Gdx.app; (Gdx as any).graphics={getFramesPerSecond:()=>60}; (Gdx as any).app={log:(tag:string,text:string)=>{ this.log+=tag+"="+text+";"; }};
        l.log(); const start=Date.now(); while(Date.now()-start<1011) {} l.log(); l.log(); Gdx.graphics=graphics; Gdx.app=app;
    }
    work(count:number):any { let left=count; const held:any=new PauseableThread(()=>{ this.log+="work"+left+";"; if(--left===0) held.stopThread(); }); if(count>0) { held.run(); held.run(); } return count>0 ? new PauseableThread(()=>{ this.log+="never"; }) : held; }
    inside(i:number):void { const s:any=i===0 ? new Circle(1,1,2) : i===1 ? new Rectangle(0,0,3,2) : i===2 ? new Ellipse(1,1,4,2) : i===3 ? new Polygon([0,0,4,0,0,4]) : new Polyline([0,0,4,0]); if(!ClassReflection.isInstance(Shape2D,s)) this.log+="no shape"; for(const x of [-1,0,0.5,Math.fround(1.9),3]) this.log+=s.contains(x,1)+""+s.contains(new Vector2(x,0.25))+","; }
    walk(steps:string):void {
        const l:any=new SortedIntList<string>(); l.insert(5,"e"); l.insert(1,"a"); l.insert(3,"c"); const it:any=new SortedIntList.Iterator<string>(l);
        for(const c of steps.split("")) { if(c==="n") { const v=it.next(); this.log+=v.index+v.value; } if(c==="r") it.remove(); if(c==="s") this.log+=it.reset()===it; this.log+=it.hasNext(); }
        this.log+=l.size(); for(const all=l.iterator();all.hasNext();) this.log+=all.next().value;
    }
    pour(form:number,size:number):void {
        const data:number[]=[]; for(let i=0;i<size;i++) data.push((i*40)<<24>>24); const to:any=BufferUtils.newByteBuffer(12); to.position(2); let at=0;
        const input={read:(into:number[])=>{ if(at>=size) return -1; let count=0; while(count<into.length&&at<size) into[count++]=data[at++]; return count; }}, room=(n:number)=>{ const out:number[]=[]; while(out.length<n) out.push(0); return out; };
        if(form===0) StreamUtils.copyStream(input,to); if(form===1) StreamUtils.copyStream(input,to,2); if(form===2) StreamUtils.copyStream(input,to,64); if(form===3) this.log+=StreamUtils.copyStream(input,to,room(4)); if(form===4) this.log+=StreamUtils.copyStream(input,to,room(1));
        this.log+=to.position()+"/"+to.limit()+":"; for(let i=0;i<to.limit();i++) this.log+=to.get(i)+",";
    }
    send(v:any):void { const r:any=(new HttpRequestBuilder().newRequest().method("POST").url("a") as any).jsonContent(v).build(); this.log+=r.getContent()+r.getHeaders().get("Content-Type")+(HttpRequestBuilder as any).json.toJson(v); }
    fan(faded:boolean,alpha:number):void {
        const s:any=new PolygonSprite(new PolygonRegion(new TextureRegion(this.paper()),[0,0,2,0,0,2],[0,1,2])); s.setPosition(3,4); s.setRotation(30); s.setColor(1,0.5,0.25,Math.fround(0.8)); this.log="";
        const b:any={draw:(t:any,v:any,from:number,count:number,order:any,start:number,size:number)=>{ this.reals(v); this.log+=from+"/"+count+"/"+start+"/"+size+order.length+(t===s.getRegion().getRegion().getTexture())+";"; }};
        if(faded) s.draw(b,alpha); else s.draw(b); this.log+=s.getColor().toString();
    }
    host():any { const game:any=new Game(); game.create=()=>{ this.log+="create"; }; game.setScreen({show:()=>{},render:()=>{ this.log+="render"; },resize:(w:number,h:number)=>{ this.log+="resize"+w+h; },pause:()=>{ this.log+="pause"; },resume:()=>{ this.log+="resume"; },hide:()=>{ this.log+="hide"; },dispose:()=>{}}); this.log=""; return game; }
    family(i:number):string { return ClassReflection.getSimpleName(([PauseableThread,FPSLogger,GdxNativesLoader,Clipboard,Shape2D,Vector,Cursor,ApplicationLogger,TextFieldListener,DebugProc,TextureData,SortedIntList.Iterator] as any[])[i]); }
}
'''

NAMES = {
    'scene': 'Skin TextFieldListener',
    'game': 'PauseableThread FPSLogger GdxNativesLoader Clipboard ApplicationLogger Game TextureData', 'gdx': 'Shape2D Vector Rectangle Polygon Polyline', 'geometry': 'Circle Ellipse',
    'contracts': 'Cursor StreamUtils PolygonSprite PolygonRegion TextureRegion TextureAtlas', 'gl': 'DebugProc', 'collections': 'SortedIntList ObjectMap', 'buffers': 'BufferUtils',
    'records': 'HttpRequestBuilder BitmapFont LabelStyle ButtonStyle TextButtonStyle ScrollPaneStyle ListStyle SelectBoxStyle TextTooltipStyle WindowStyle TextFieldStyle SliderStyle TreeStyle CheckBoxStyle Drawable SkinParameter', 'assets': 'SkinLoader', 'color': 'Color',
}


def fill(text, java):
    from loaded_cases import IMAGE
    picture = IMAGE.split('g.file("b.png","')[1].split('"')[0]
    names = '","'.join(FIELDS)
    return text.replace('%FONT%', PLAIN).replace('%PICTURE%', picture).replace('%FIELDS%', f'new String[] {{"{names}"}}' if java else f'["{names}"]')


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/SkinTrace.java').write_text(fill(JAVA, True))
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    text = trace.read_text()
    import re
    held = set(re.findall(r'\b\w+\b', ' '.join(m if ' as ' not in m else m.split(' as ')[1] for line in re.findall(r'import (?:type )?\{([^}]*)\}', text) for m in line.split(','))))
    head = ''
    for module, names in NAMES.items():
        wanted = [n for n in names.split() if n not in held]
        if wanted:
            head += f'import {{{", ".join(wanted)}}} from {M}{module}.c";\n'
    trace.write_text(head+text+fill(TS, False))
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.SkinTrace gl-trace.ts\n')
    java = 'import probes.SkinTrace;\n'+''.join(f'import {n};\n' for n in (FPS, NATIVES))
    return java, f'import {{SkinTrace}} from "./gl-trace.ts";\nimport {{FPSLogger, GdxNativesLoader}} from {M}game.c";\n'
