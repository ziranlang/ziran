"""The asset manager with its loaders, translated texts and background tasks, on the JVM and ZX.
AssetTrace has files in a folder of its own, loaders that say what they are asked, and a logger that keeps every line but the times."""
import re
from pathlib import Path

from frame_cases import DONE, REGION
from loaded_cases import ATLASES, BEGIN as LOAD_BEGIN, FONTS, IMAGE
from loaded_cases import ts as convert
from pixmap_cases import FILE, safe
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
A, U, ASYNC = 'com.badlogic.gdx.assets.', 'com.badlogic.gdx.utils.', 'com.badlogic.gdx.utils.async.'
L = A+'loaders.'
MANAGER, DESCRIPTOR, HEARD, PARAMS, CALLBACK = A+'AssetManager', A+'AssetDescriptor', A+'AssetErrorListener', A+'AssetLoaderParameters', A+'AssetLoaderParameters$LoadedCallback'
RESOLVER, CLASS, TEXT = L+'FileHandleResolver', 'java.lang.Class', 'java.lang.String'
LOADER, SYNC, ASYNCHRONOUS = L+'AssetLoader', L+'SynchronousAssetLoader', L+'AsynchronousAssetLoader'
BUNDLE = U+'I18NBundle'
POLYGON = 'com.badlogic.gdx.graphics.g2d.PolygonRegionLoader'
ARRAY = U+'Array'
END = DONE.replace('return g.out();', 'return g.settled();')
BEGIN = LOAD_BEGIN.replace('LoadTrace', 'AssetTrace')
KINDS = ('Texture', 'Pixmap', 'Cubemap', 'BitmapFont', 'ShaderProgram', 'Skin', 'Sound', 'Music', 'I18NBundle')
WAITING = ('TextureAtlas', 'ParticleEffect')
OWNERS = {name.replace('$', '.').split('.')[-1]: name for name in (
    MANAGER, DESCRIPTOR, HEARD, PARAMS, CALLBACK, LOADER, SYNC, ASYNCHRONOUS, BUNDLE, POLYGON,
    *(L+k+'Loader' for k in KINDS+WAITING), L+'TextureLoader$TextureLoaderInfo', L+'CubemapLoader$CubemapLoaderInfo',
    *(f'{L}{k}Loader${k}Parameter' for k in ('Pixmap', 'Sound', 'Music', 'I18NBundle')),
    *(ASYNC+n for n in ('AsyncExecutor', 'AsyncResult', 'AsyncTask', 'ThreadUtils')))}


def managed():
    make = BEGIN+'var m=g.manager(false); '
    kinds = {'sync': 'g.waits(m,false); ', 'async': 'g.waits(m,true); '}
    load = 'm.load("a.toy",g.toy()); m.load("b.toy",g.toy()); '
    end = 'm.dispose();'
    for _, setup in kinds.items():
        whole = make+setup
        done = whole+load+'m.finishLoading(); g.log+="|"; '
        yield MANAGER, f'load({TEXT},{CLASS})', whole+load+'g.report(m); m.finishLoading(); g.report(m);'+END
        yield MANAGER, f'load({TEXT},{CLASS})', whole+safe('m.load("a.toy",g.toy()); m.load("a.toy",g.other(0));')+END
        yield MANAGER, f'load({TEXT},{CLASS})', done+safe('m.load("a.toy",g.other(0));')+END
        yield MANAGER, f'load({TEXT},{CLASS})', whole+safe('m.load("a.none",g.other(1));')+END
        yield MANAGER, f'load({TEXT},{CLASS},{PARAMS})', whole+'m.load("a.toy",g.toy(),g.told("one")); m.load("a.toy",g.toy(),g.told("two")); m.finishLoading(); g.report(m);'+END
        yield MANAGER, f'load({DESCRIPTOR})', whole+'m.load(new AssetDescriptor("a.toy",g.toy(),g.told("x"))); m.finishLoading(); g.report(m);'+END
        yield CALLBACK, f'finishedLoading({MANAGER},{TEXT},{CLASS})', whole+'m.load("a.toy",g.toy(),g.told("x")); m.finishLoading();'+END
        yield PARAMS, 'loadedCallback', whole+'var p=new AssetLoaderParameters<Object>(); g.log+=p.loadedCallback==null; p.loadedCallback=g.told("y").loadedCallback; m.load("a.toy",g.toy(),p); m.finishLoading();'+END
        for order in ('c.toy,a.toy', 'a.toy,c.toy', 'd.toy,c.toy', 'd.toy,a.toy,b.toy'):
            fill = whole+''.join(f'm.load("{n}",g.toy()); ' for n in order.split(','))
            yield MANAGER, 'finishLoading()', fill+'m.finishLoading(); g.report(m);'+END
            yield MANAGER, f'unload({TEXT})', fill+'m.finishLoading(); '+''.join(f'm.unload("{n}"); g.report(m); ' for n in order.split(','))+safe('m.unload("a.toy");')+END
            yield MANAGER, 'clear()', fill+'m.finishLoading(); g.log=""; m.clear(); g.report(m); m.load("a.toy",g.toy()); m.finishLoading(); g.report(m);'+END
            yield MANAGER, 'dispose()', fill+'m.finishLoading(); g.log=""; m.dispose(); g.report(m); m.dispose();'+END
            yield MANAGER, 'getDiagnostics()', fill+'g.log+=g.sorted(m.getDiagnostics()); m.finishLoading(); g.log=g.sorted(m.getDiagnostics());'+END
            yield MANAGER, f'getDependencies({TEXT})', fill+'m.finishLoading(); g.log=""; '+''.join(f'g.names(m.getDependencies("{n}")); ' for n in ('a.toy', 'c.toy', 'd.toy', 'x'))+END
            yield MANAGER, 'getAssetNames()', fill+'g.sort(m.getAssetNames()); m.finishLoading(); g.log=""; g.sort(m.getAssetNames());'+END
        yield MANAGER, f'unload({TEXT})', whole+load+'m.unload("a.toy"); g.report(m); m.finishLoading(); g.report(m); m.load("b.toy",g.toy(),g.told("q")); m.unload("b.toy"); g.report(m);'+END
        yield MANAGER, f'unload({TEXT})', done+'m.load("a.toy",g.toy()); m.finishLoading(); m.unload("a.toy"); g.report(m); m.unload("a.toy"); g.report(m);'+END
        for name in ('a.toy', 'x', 'c.toy'):
            yield MANAGER, f'contains({TEXT})', whole+load+f'g.log+=m.contains("{name}")+"/"; m.finishLoading(); g.log+=m.contains("{name}");'+END
            yield MANAGER, f'contains({TEXT},{CLASS})', whole+load+f'g.log+=m.contains("{name}",g.toy())+"/"+m.contains("{name}",g.other(0)); m.finishLoading(); g.log+=m.contains("{name}",g.toy())+"/"+m.contains("{name}",g.other(0));'+END
            yield MANAGER, f'isLoaded({TEXT})', whole+load+f'g.log+=m.isLoaded("{name}")+"/"; m.finishLoading(); g.log+=m.isLoaded("{name}");'+END
            yield MANAGER, f'isLoaded({TEXT},{CLASS})', whole+load+f'g.log+=m.isLoaded("{name}",g.toy())+"/"; m.finishLoading(); g.log+=m.isLoaded("{name}",g.toy())+"/"+m.isLoaded("{name}",g.other(0));'+END
            yield MANAGER, f'isLoaded({DESCRIPTOR})', done+f'g.log+=m.isLoaded(new AssetDescriptor("{name}",g.other(0)));'+END
            yield MANAGER, f'getAssetType({TEXT})', done+f'g.log+=(m.getAssetType("{name}")==g.toy())+"/"+(m.getAssetType("{name}")==null);'+END
            yield MANAGER, f'get({TEXT})', done+safe(f'g.log+=g.name(m.get("{name}"));')+END
            yield MANAGER, f'get({TEXT},{CLASS})', done+safe(f'g.log+=g.name(m.get("{name}",g.toy())); ')+safe(f'g.log+=g.name(m.get("{name}",g.other(0)));')+END
            yield MANAGER, f'get({DESCRIPTOR})', done+safe(f'g.log+=g.name(m.get(new AssetDescriptor("{name}",g.toy())));')+END
            for need in ('true', 'false'):
                yield MANAGER, f'get({TEXT},boolean)', done+safe(f'g.log+=g.name(m.get("{name}",{need}));')+END
                yield MANAGER, f'get({TEXT},{CLASS},boolean)', done+safe(f'g.log+=g.name(m.get("{name}",g.toy(),{need})); ')+safe(f'g.log+=g.name(m.get("{name}",g.other(0),{need}));')+END
            yield MANAGER, f'getReferenceCount({TEXT})', done+safe(f'g.log+=m.getReferenceCount("{name}");')+END
            yield MANAGER, f'setReferenceCount({TEXT},int)', done+safe(f'm.setReferenceCount("{name}",3); g.log+=m.getReferenceCount("{name}"); m.unload("{name}"); g.report(m);')+END
        yield MANAGER, f'getAll({CLASS},{ARRAY})', done+'var list=g.list(); g.log+=(m.getAll(g.toy(),list)==list)+"/"+list.size+g.name(list.get(0)); m.getAll(g.other(0),list); g.log+=list.size;'+END
        yield MANAGER, 'containsAsset(java.lang.Object)', done+'g.log+=m.containsAsset(m.get("a.toy"))+"/"+m.containsAsset(new Color())+m.containsAsset(g.thing("z"));'+END
        yield MANAGER, 'getAssetFileName(java.lang.Object)', done+'g.log+=m.getAssetFileName(m.get("a.toy"))+"/"+m.getAssetFileName(m.get("b.toy"))+m.getAssetFileName(g.thing("z"));'+END
        yield MANAGER, f'finishLoadingAsset({TEXT})', whole+load+'g.log+=g.name(m.finishLoadingAsset("a.toy")); m.finishLoading(); g.log+=g.name(m.finishLoadingAsset("b.toy"));'+END
        yield MANAGER, f'finishLoadingAsset({DESCRIPTOR})', whole+load+'g.log+=g.name(m.finishLoadingAsset(new AssetDescriptor("b.toy",g.toy()))); g.report(m);'+END
        yield MANAGER, 'getLoadedAssets()', whole+load+'g.log+=m.getLoadedAssets(); m.load("c.toy",g.toy()); m.finishLoading(); g.log+=m.getLoadedAssets();'+END
        yield MANAGER, 'getQueuedAssets()', whole+load+'g.log+=m.getQueuedAssets(); m.finishLoading(); g.log+=m.getQueuedAssets();'+END
        yield MANAGER, 'getProgress()', whole+'g.log+=g.n(m.getProgress()); '+load+'g.log+=g.n(m.getProgress()); m.finishLoadingAsset("a.toy"); g.log+=g.n(m.getProgress()); m.finishLoading(); g.log+=g.n(m.getProgress());'+END
        yield MANAGER, 'isFinished()', whole+'g.log+=m.isFinished(); '+load+'g.log+=m.isFinished(); m.finishLoading(); g.log+=m.isFinished();'+END
        yield MANAGER, 'update(int)', whole+load+'while (!m.update(50)) {} g.report(m); g.log+=m.update(1);'+END
        yield MANAGER, 'update()', whole+'g.log+=m.update(); '+load+'while (!m.update()) {} g.report(m); g.log+=m.update();'+END
        for bad in ('bad.toy', 'e.toy', 'gone.toy'):
            yield MANAGER, f'setErrorListener({HEARD})', whole+f'm.setErrorListener(g.heard()); m.load("{bad}",g.toy()); m.load("a.toy",g.toy()); m.finishLoading(); g.report(m); m.setErrorListener(null); m.load("{bad}",g.toy()); '+safe('m.finishLoading();')+END
            yield HEARD, f'error({DESCRIPTOR},java.lang.Throwable)', whole+f'm.setErrorListener(g.heard()); m.load("{bad}",g.toy()); m.finishLoading();'+END
            yield MANAGER, 'finishLoading()', whole+f'm.load("{bad}",g.toy()); m.load("a.toy",g.toy()); '+safe('m.finishLoading();')+safe('m.finishLoading();')+'g.report(m);'+END
    # A synchronous loader takes the same steps on every host.
    whole = make+kinds['sync']
    for names in (('a.toy',), ('c.toy', 'a.toy'), ('d.toy',), ('a.toy', 'b.toy', 'a.toy')):
        fill = whole+''.join(f'm.load("{n}",g.toy()); ' for n in names)
        steps = lambda show: ''.join(f'g.log+="|"+m.update(); {show} ' for _ in range(8))
        yield MANAGER, 'update()', fill+steps('g.report(m);')+END
        yield MANAGER, 'getProgress()', fill+steps('g.log+=g.n(m.getProgress());')+END
        yield MANAGER, 'getQueuedAssets()', fill+steps('g.log+=m.getQueuedAssets()+"/"+m.isFinished()+m.contains("a.toy");')+END
        yield MANAGER, f'unload({TEXT})', fill+f'm.update(); m.unload("{names[0]}"); g.report(m); m.finishLoading(); g.report(m);'+END
        yield MANAGER, f'load({TEXT},{CLASS})', fill+'m.update(); '+safe('m.load("'+names[0]+'",g.other(0));')+END
    yield MANAGER, f'getLoader({CLASS})', make+'g.log+=(m.getLoader(g.toy())==null)+"/"; g.waits(m,false); var l=m.getLoader(g.toy()); g.log+=(l==m.getLoader(g.toy()))+"/"+(l==null)+(m.getLoader(g.other(0))==null);'+END
    yield MANAGER, f'getLoader({CLASS},{TEXT})', make+'var a=g.plain("a"); var b=g.plain("b"); m.setLoader(g.toy(),".x",a); m.setLoader(g.toy(),".y.x",b); g.log+=(m.getLoader(g.toy(),"q.x")==a)+"/"+(m.getLoader(g.toy(),"q.y.x")==b)+(m.getLoader(g.toy(),"q")==null)+(m.getLoader(g.toy())==null)+(m.getLoader(g.other(0),"q.x")==null);'+END
    yield MANAGER, f'setLoader({CLASS},{LOADER})', make+'var a=g.plain("a"); var b=g.plain("b"); m.setLoader(g.toy(),a); m.setLoader(g.toy(),b); g.log+=(m.getLoader(g.toy())==b)+"/"; m.load("k",g.toy()); m.finishLoading(); '+safe('m.setLoader(null,a);')+safe('m.setLoader(g.toy(),null);')+END
    yield MANAGER, f'setLoader({CLASS},{TEXT},{LOADER})', make+'var a=g.plain("a"); var b=g.plain("b"); m.setLoader(g.toy(),null,a); m.setLoader(g.toy(),".z",b); m.load("k",g.toy()); m.load("k.z",g.toy()); m.finishLoading(); g.report(m); '+safe('m.setLoader(g.toy(),".z",null);')+END
    yield MANAGER, 'getLogger()', BEGIN+'var m=new AssetManager(g.finds()); var l=m.getLogger(); g.log+=l.getLevel()+"/"+(l==m.getLogger()); l.setLevel(2); m.load("no.png",Texture.class); m.unload("no.png");'+END
    yield MANAGER, f'setLogger({U}Logger)', make+'var l=m.getLogger(); m.setLogger(new Logger("t",2)); g.log+=(m.getLogger()==l)+"/"; g.waits(m,false); m.load("c.toy",g.toy()); m.finishLoading();'+END
    yield MANAGER, 'getFileHandleResolver()', BEGIN+'var r=g.finds(); var m=new AssetManager(r); g.log+=m.getFileHandleResolver()==r;'+END
    for sig, args in (('', ''), (RESOLVER, 'g.finds()'), (RESOLVER+',boolean', 'g.finds(),true'), (RESOLVER+',boolean', 'g.finds(),false')):
        yield MANAGER, f'<init>({sig})', BEGIN+f'var m=new AssetManager({args}); g.report(m); g.log+=(m.getFileHandleResolver()==null)+"/"'+''.join(f'+(m.getLoader({k}.class)==null)' for k in KINDS+WAITING+('PolygonRegion',))+'; g.log+=g.kinds(m); m.dispose();'+END
    for args in ('"a.txt",g.toy()', '"a.txt",g.toy(),g.told("x")', 'g.file("b.txt",null),g.toy()', 'g.file("b.txt",null),g.toy(),g.told("x")', '"a.txt",Texture.class', '"a.txt",String.class'):
        sig = f'{FILE if "file" in args else TEXT},{CLASS}'+(','+PARAMS if 'told' in args else '')
        body = BEGIN+f'var d=new AssetDescriptor({args}); '
        for member, show in {f'<init>({sig})': 'g.log+=g.clean(d.fileName)', 'fileName': 'g.log+=g.clean(d.fileName)', 'file': 'g.log+=d.file==null; d.file=g.file("q",null); g.log+=g.clean(d.file.path())',
                             'params': 'g.log+=d.params==null', 'type': 'g.log+=(d.type==g.toy())+"/"+(d.type==Texture.class)', 'toString()': 'g.log+=g.toyless(g.clean(d.toString()))'}.items():
            yield DESCRIPTOR, member, body+show+';'+END
    yield PARAMS, '<init>()', BEGIN+'g.log+=new AssetLoaderParameters<Object>().loadedCallback==null;'+END
    for owner, make in ((SYNC, 'g.sync(false)'), (ASYNCHRONOUS, 'g.async(false)'), (LOADER, 'g.sync(false)')):
        body = BEGIN+f'var m=g.manager(false); var f=g.file("c.toy",null); var l={make}; '
        yield owner, f'<init>({RESOLVER})', body+'g.log+=l==null;'+END
        yield LOADER, f'resolve({TEXT})', body+'g.log+=g.clean(l.resolve("x/y").path());'+END
        yield LOADER, f'getDependencies({TEXT},{FILE},{PARAMS})', body+'g.needs(l.getDependencies("c.toy",f,null)); g.needs(l.getDependencies("a.toy",f,null));'+END
        if owner == SYNC:
            yield owner, f'load({MANAGER},{TEXT},{FILE},{PARAMS})', body+'g.log+=g.name(l.load(m,"a.toy",f,null));'+END
        if owner == ASYNCHRONOUS:
            yield owner, f'loadAsync({MANAGER},{TEXT},{FILE},{PARAMS})', body+'l.loadAsync(m,"a.toy",f,null);'+END
            yield owner, f'loadSync({MANAGER},{TEXT},{FILE},{PARAMS})', body+'l.loadAsync(m,"a.toy",f,null); g.log+=g.name(l.loadSync(m,"a.toy",f,null));'+END
            yield owner, f'unloadAsync({MANAGER},{TEXT},{FILE},{PARAMS})', body+'l.unloadAsync(m,"a.toy",f,null);'+END


SHADER = 'g.write("s.vert","attribute vec4 a_position;\\nuniform mat4 u_all;\\n"); g.write("s.frag","void main;\\n"); g.write("s.txt","both;\\n"); '
TEXTURE_LOOKS = ('', 'p.minFilter=TextureFilter.Linear; p.wrapU=TextureWrap.Repeat; ', 'p.genMipMaps=true; p.magFilter=TextureFilter.Linear; ', 'p.format=Format.RGB565; ')


def loaders():
    make = BEGIN+IMAGE+'var m=new AssetManager(g.finds()); m.setLogger(g.logger()); '
    par = lambda kind, name=None: f'{L}{kind}Loader${name or kind+"Parameter"}'
    parameters = {'Texture': 'TextureParameter', 'Pixmap': 'PixmapParameter', 'Cubemap': 'CubemapParameter', 'BitmapFont': 'BitmapFontParameter', 'ShaderProgram': 'ShaderProgramParameter', 'Skin': 'SkinParameter',
                  'Sound': 'SoundParameter', 'Music': 'MusicParameter', 'I18NBundle': 'I18NBundleParameter', 'TextureAtlas': 'TextureAtlasParameter', 'ParticleEffect': 'ParticleEffectParameter'}
    asks = lambda kind: {part: f'{part}({MANAGER},{TEXT},{FILE},{par(kind)})' for part in ('loadAsync', 'loadSync', 'load')}
    for name in KINDS+WAITING:
        yield f'{L}{name}Loader', f'<init>({RESOLVER})', make+f'var l=new {name}Loader(g.finds()); g.log+=g.clean(l.resolve("v").path());'+END
    for look in (None, *TEXTURE_LOOKS):
        params = '' if look is None else 'var p=new TextureParameter(); '+look
        given = 'null' if look is None else 'p'
        by = make+params+'var f=g.file("a.png",null); var l=new TextureLoader(g.finds()); '
        show = 'g.log+=g.look(t);'
        yield L+'TextureLoader', asks('Texture')['loadAsync'], by+f'l.loadAsync(m,"a.png",f,{given}); g.log+="|";'+END
        yield L+'TextureLoader', asks('Texture')['loadSync'], by+f'l.loadAsync(m,"a.png",f,{given}); var t=l.loadSync(m,"a.png",f,{given}); '+show+END
        yield L+'TextureLoader', f'getDependencies({TEXT},{FILE},{par("Texture")})', by+f'g.log+=l.getDependencies("a.png",f,{given})==null;'+END
        whole = make+params+(f'm.load("a.png",Texture.class,{given}); ' if look is not None else 'm.load("a.png",Texture.class); ')
        yield MANAGER, 'finishLoading()', whole+'m.finishLoading(); var t=m.get("a.png",Texture.class); '+show+'g.report(m); m.dispose();'+END
    by = make+'var p=new TextureParameter(); var t=new Texture(g.file("b.png",null)); var f=g.file("a.png",null); var l=new TextureLoader(g.finds()); '
    yield par('Texture'), 'texture', by+'g.log+=p.texture==null; p.texture=t; l.loadAsync(m,"a.png",f,p); g.log+=l.loadSync(m,"a.png",f,p)==t; g.log+=g.look(t);'+END
    yield par('Texture'), 'textureData', by+'g.log+=p.textureData==null; p.textureData=new PixmapTextureData(new Pixmap(3,2,Format.RGBA8888),null,false,false); l.loadAsync(m,"a.png",f,p); g.log+=g.look(l.loadSync(m,"a.png",f,p));'+END
    by = make+'var f=g.file("a.png",null); var l=new PixmapLoader(g.finds()); var p=new PixmapParameter(); '
    yield L+'PixmapLoader', asks('Pixmap')['loadAsync'], by+'l.loadAsync(m,"a.png",f,p);'+END
    yield L+'PixmapLoader', asks('Pixmap')['loadSync'], by+'l.loadAsync(m,"a.png",f,p); g.log+=g.pix(l.loadSync(m,"a.png",f,p))+(l.loadSync(m,"a.png",f,null)==null);'+END
    yield L+'PixmapLoader', f'getDependencies({TEXT},{FILE},{par("Pixmap")})', by+'g.log+=l.getDependencies("a.png",f,p)==null;'+END
    yield MANAGER, 'finishLoading()', make+'m.load("a.png",Pixmap.class); m.load("b.png",Pixmap.class); m.finishLoading(); g.log+=g.pix(m.get("a.png",Pixmap.class))+g.pix(m.get("b.png",Pixmap.class)); g.report(m); m.dispose();'+END
    by = make+'var f=g.file("a.ktx",null); var l=new CubemapLoader(g.finds()); var p=new CubemapParameter(); var d=new FacedCubemapData(new Pixmap(2,2,Format.RGB888),new Pixmap(2,2,Format.RGB888),new Pixmap(2,2,Format.RGB888),new Pixmap(2,2,Format.RGB888),new Pixmap(2,2,Format.RGB888),new Pixmap(2,2,Format.RGB888)); '
    for look in ('', 'p.minFilter=TextureFilter.Linear; p.wrapV=TextureWrap.Repeat; '):
        yield L+'CubemapLoader', asks('Cubemap')['loadAsync'], by+look+'p.cubemapData=d; l.loadAsync(m,"a.ktx",f,p); g.log+=d.isPrepared();'+END
        yield L+'CubemapLoader', asks('Cubemap')['loadSync'], by+look+'p.cubemapData=d; l.loadAsync(m,"a.ktx",f,p); var t=l.loadSync(m,"a.ktx",f,p); g.log+=(t.getCubemapData()==d)+"/"+t.getMinFilter()+t.getVWrap();'+END
    yield L+'CubemapLoader', asks('Cubemap')['loadAsync'], by+safe('l.loadAsync(m,"a.png",g.file("a.png",null),null);')+END
    yield L+'CubemapLoader', f'getDependencies({TEXT},{FILE},{par("Cubemap")})', by+'g.log+=l.getDependencies("a.ktx",f,p)==null;'+END
    yield par('Cubemap'), 'cubemapData', by+'g.log+=p.cubemapData==null; p.cubemapData=d; g.log+=p.cubemapData==d;'+END
    yield par('Cubemap'), 'cubemap', by+'g.log+=p.cubemap==null; p.cubemapData=d; l.loadAsync(m,"a.ktx",f,p); var t=l.loadSync(m,"a.ktx",f,p); p.cubemap=t; l.loadAsync(m,"a.ktx",f,p); g.log+=l.loadSync(m,"a.ktx",f,p)==t;'+END
    by = make+SHADER
    for name in ('s.vert', 's.frag', 's.txt'):
        for look in (None, '', 'p.vertexFile="s.vert"; ', 'p.fragmentFile="s.frag"; ', 'p.vertexFile="s.vert"; p.fragmentFile="s.frag"; p.prependVertexCode="one;"; ', 'p.prependVertexCode="one;"; p.prependFragmentCode="two;"; '):
            for ends in ('', ',".vert",".txt"'):
                params = '' if look is None else 'var p=new ShaderProgramParameter(); '+look
                given = 'null' if look is None else 'p'
                yield L+'ShaderProgramLoader', asks('ShaderProgram')['loadSync'], by+params+f'var f=g.file("{name}",null); var l=new ShaderProgramLoader(g.finds(){ends}); l.loadAsync(m,"{name}",f,{given}); g.log+="|"; var s=l.loadSync(m,"{name}",f,{given}); g.log+=s.getVertexShaderSource()+"/"+s.getFragmentShaderSource()+s.isCompiled();'+END
    f = 'var f=g.file("s.vert",null); var l=new ShaderProgramLoader(g.finds()); '
    yield L+'ShaderProgramLoader', asks('ShaderProgram')['loadAsync'], by+f+'l.loadAsync(m,"s.vert",f,null);'+END
    yield L+'ShaderProgramLoader', f'getDependencies({TEXT},{FILE},{par("ShaderProgram")})', by+f+'g.log+=l.getDependencies("s.vert",f,null)==null;'+END
    yield L+'ShaderProgramLoader', f'<init>({RESOLVER},{TEXT},{TEXT})', by+'var l=new ShaderProgramLoader(g.finds(),"a","b"); g.log+=g.clean(l.resolve("v").path());'+END
    yield MANAGER, 'finishLoading()', by+'m.load("s.frag",ShaderProgram.class); m.finishLoading(); g.log+=m.get("s.frag",ShaderProgram.class).getVertexShaderSource(); g.report(m); m.dispose();'+END
    for name, text in FONTS.items():
        if name not in ('plain', 'pages', 'folder', 'no pages'):
            continue
        write = make+f'g.write("x.fnt","{text}"); '
        for look in (None, '', 'p.flip=true; p.minFilter=TextureFilter.Linear; ', 'p.genMipMaps=true; '):
            params = '' if look is None else 'var p=new BitmapFontParameter(); '+look
            given = 'null' if look is None else 'p'
            f = params+'var f=g.file("x.fnt",null); var l=new BitmapFontLoader(g.finds()); '
            yield L+'BitmapFontLoader', f'getDependencies({TEXT},{FILE},{par("BitmapFont")})', write+f+safe(f'g.needs(l.getDependencies("x.fnt",f,{given}));')+END
            load = write+params+(f'm.load("x.fnt",BitmapFont.class,{given}); ' if look is not None else 'm.load("x.fnt",BitmapFont.class); ')
            yield L+'BitmapFontLoader', asks('BitmapFont')['loadSync'], load+safe('m.finishLoading(); var t=m.get("x.fnt",BitmapFont.class); g.log+=g.metrics(t.getData())+t.getRegions().size+t.ownsTexture(); g.report(m); m.unload("x.fnt"); g.report(m);')+END
    f = make+f'g.write("x.fnt","{FONTS["plain"]}"); var f=g.file("x.fnt",null); var p=new BitmapFontParameter(); var l=new BitmapFontLoader(g.finds()); '
    yield L+'BitmapFontLoader', asks('BitmapFont')['loadAsync'], f+'l.loadAsync(m,"x.fnt",f,p);'+END
    yield par('BitmapFont'), 'bitmapFontData', f+'var d=new BitmapFontData(f,false); g.log+=p.bitmapFontData==null; p.bitmapFontData=d; g.needs(l.getDependencies("x.fnt",f,p)); g.log+=p.bitmapFontData==d;'+END
    for pack in ('a', 'z'):
        yield L+'BitmapFontLoader', asks('BitmapFont')['loadSync'], f+f'g.write("p.atlas","b.png\\n{pack}\\nbounds:1,0,5,3\\n"); p.atlasName="p.atlas"; m.load("x.fnt",BitmapFont.class,p); '+safe('m.finishLoading(); var t=m.get("x.fnt",BitmapFont.class); g.log+=g.metrics(t.getData())+t.getRegion().getRegionX()+"/"+t.getRegion().getRegionWidth(); g.report(m);')+END
    for name in ('plain', 'pages', 'only page', 'empty'):
        write = make+f'g.write("x.atlas","{ATLASES[name]}"); var f=g.file("x.atlas",null); var l=new TextureAtlasLoader(g.finds()); '
        for flip in (None, '', 'false', 'true'):
            params = '' if flip is None else f'var p=new TextureAtlasParameter({flip}); '
            given = 'null' if flip is None else 'p'
            yield L+'TextureAtlasLoader', f'getDependencies({TEXT},{FILE},{par("TextureAtlas")})', write+params+f'g.needs(l.getDependencies("x.atlas",f,{given}));'+END
            load = write+params+(f'm.load("x.atlas",TextureAtlas.class,{given}); ' if flip is not None else 'm.load("x.atlas",TextureAtlas.class); ')
            yield L+'TextureAtlasLoader', asks('TextureAtlas')['load'], load+'m.finishLoading(); var t=m.get("x.atlas",TextureAtlas.class); g.log+=g.atlas(t); g.report(m);'+('' if name == 'pages' else ' m.unload("x.atlas"); g.report(m);')+END
    write = make+'g.effect("e.p","One","a.png","Two","x/b.png,a.png"); g.write("p.atlas","b.png\\na\\nbounds:1,0,2,3\\nb\\nbounds:0,0,2,2\\nq/a\\nbounds:0,1,2,2\\nq/b\\nbounds:0,1,3,1\\n"); var f=g.file("e.p",null); var l=new ParticleEffectLoader(g.finds()); '
    for look in (None, '', 'p.imagesDir=f.parent(); ', 'p.atlasFile="p.atlas"; ', 'p.atlasFile="p.atlas"; p.atlasPrefix="q/"; '):
        params = '' if look is None else 'var p=new ParticleEffectParameter(); '+look
        given = 'null' if look is None else 'p'
        yield L+'ParticleEffectLoader', f'getDependencies({TEXT},{FILE},{par("ParticleEffect")})', write+params+f'g.needs(l.getDependencies("e.p",f,{given}));'+END
        load = write+params+(f'm.load("e.p",ParticleEffect.class,{given}); ' if look is not None else 'm.load("e.p",ParticleEffect.class); ')
        yield L+'ParticleEffectLoader', asks('ParticleEffect')['load'], load+safe('m.finishLoading(); g.log+=g.emitters(m.get("e.p",ParticleEffect.class)); g.report(m); m.dispose();')+END
        yield par('ParticleEffect'), 'imagesDir', write+(params or 'var p=new ParticleEffectParameter(); ')+'g.log+=p.imagesDir==null; p.imagesDir=f; g.log+=p.imagesDir==f;'+END
    write = make+'g.write("x.json","{}"); var f=g.file("x.json",null); var l=new SkinLoader(g.finds()); '
    for params, given in (('', 'null'), ('var p=new SkinParameter(); ', 'p'), ('var p=new SkinParameter("other.atlas"); ', 'p')):
        yield L+'SkinLoader', f'getDependencies({TEXT},{FILE},{par("Skin")})', write+params+f'g.needs(l.getDependencies("x.json",f,{given}));'+END
        yield L+'SkinLoader', asks('Skin')['loadAsync'], write+params+f'l.loadAsync(m,"x.json",f,{given});'+END
    for kind in ('Sound', 'Music'):
        by = make+f'g.sounds(); var f=g.file("a.wav",null); var l=new {kind}Loader(g.finds()); var p=new {kind}Parameter(); '
        yield L+kind+'Loader', asks(kind)['loadAsync'], by+'l.loadAsync(m,"a.wav",f,p);'+END
        yield L+kind+'Loader', asks(kind)['loadSync'], by+'l.loadAsync(m,"a.wav",f,p); var t=l.loadSync(m,"a.wav",f,p); g.log+=(t==null)+"/"+(l.loadSync(m,"a.wav",f,p)==null);'+END
        yield L+kind+'Loader', f'getDependencies({TEXT},{FILE},{par(kind)})', by+'g.log+=l.getDependencies("a.wav",f,p)==null;'+END
        yield MANAGER, 'finishLoading()', by+f'm.load("a.wav",{kind}.class); m.finishLoading(); g.log+=m.get("a.wav",{kind}.class)==null; g.report(m); m.unload("a.wav"); g.report(m);'+END
    for kind in ('Pixmap', 'Sound', 'Music'):
        yield par(kind), '<init>()', BEGIN+f'g.log+=new {kind}Parameter().loadedCallback==null;'+END
    yield L+'TextureLoader$TextureLoaderInfo', '<init>()', BEGIN+'g.log+=new TextureLoaderInfo()==null;'+END
    yield L+'CubemapLoader$CubemapLoaderInfo', '<init>()', BEGIN+'g.log+=new CubemapLoaderInfo()==null;'+END
    by = make+TEXTS+'var f=g.file("t",null); var l=new I18NBundleLoader(g.finds()); '
    for sig, args in ((LOCALE, 'g.locale("de","","")'), (f'{LOCALE},{TEXT}', 'g.locale("de","AT",""),"ISO-8859-1"'), (LOCALE, 'g.locale("xx","","")')):
        params = f'var p=new I18NBundleParameter({args}); '
        yield par('I18NBundle'), f'<init>({sig})', by+params+'g.log+=(p.locale==null)+"/"+p.encoding+p.locale;'+END
        yield par('I18NBundle'), 'locale', by+params+'g.log+=p.locale.getLanguage()+p.locale.getCountry();'+END
        yield par('I18NBundle'), 'encoding', by+params+'g.log+=p.encoding;'+END
        yield L+'I18NBundleLoader', asks('I18NBundle')['loadAsync'], by+params+'l.loadAsync(m,"t",f,p);'+END
        yield L+'I18NBundleLoader', asks('I18NBundle')['loadSync'], by+params+'l.loadAsync(m,"t",f,p); var b=l.loadSync(m,"t",f,p); g.log+=b.getLocale()+b.get("who")+(l.loadSync(m,"t",f,p)==null);'+END
        yield L+'I18NBundleLoader', f'getDependencies({TEXT},{FILE},{par("I18NBundle")})', by+params+'g.log+=l.getDependencies("t",f,p)==null;'+END
        yield MANAGER, 'finishLoading()', by+params+'m.load("t",I18NBundle.class,p); m.finishLoading(); g.log+=m.get("t",I18NBundle.class).get("who"); g.report(m); m.dispose();'+END
    yield par('I18NBundle'), '<init>()', BEGIN+'var p=new I18NBundleParameter(); g.log+=(p.locale==null)+"/"+(p.encoding==null);'+END
    for text, image in (('i a.png\\ns 0,0,4,0,4,3,0,3\\n', ''), ('s 1,0,3.5,0,4,2,2,3,0,2\\n', 'a'), ('t 1\\ni b.png\\ns1,1,5,1,3,3\\n', ''), ('nothing\\n', 'a'), ('s 1,x,2,2,3,3\\ni a.png\\n', ''), ('i a.png\\n', ''), ('', '')):
        name = 'a' if image else 'q'
        by = make+f'g.write("{name}.psh","{text}"); var f=g.file("{name}.psh",null); var l=new PolygonRegionLoader(g.finds()); var p=new PolygonRegionParameters(); '
        for given in ('null', 'p'):
            yield POLYGON, f'getDependencies({TEXT},{FILE},{POLYGON}$PolygonRegionParameters)', by+f'g.needs(l.getDependencies("{name}.psh",f,{given}));'+END
        yield POLYGON, f'load({REGION},{FILE})', by+'var r=new TextureRegion(new Texture(g.file("a.png",null)),1,0,5,4); g.log=""; '+safe('g.shape(l.load(r,f));')+END
        if text == '':
            continue
        yield POLYGON, f'load({MANAGER},{TEXT},{FILE},{POLYGON}$PolygonRegionParameters)', by+f'm.load("{name}.psh",PolygonRegion.class); '+safe(f'm.finishLoading(); g.shape(m.get("{name}.psh",PolygonRegion.class)); g.report(m); m.dispose();')+END
    yield POLYGON, '<init>()', BEGIN+'g.log+=new PolygonRegionLoader()==null;'+END
    yield POLYGON, f'<init>({RESOLVER})', BEGIN+'g.log+=g.clean(new PolygonRegionLoader(g.finds()).resolve("p").path());'+END


LOCALE = 'java.util.Locale'
TEXTS = ('g.write("t.properties","who=root\\nonly=base {0}\\nword=Hi {0}, it\'s {1}!\\nnum={0} and {1,number,integer} and {2,number,percent}\\nbraces={{0}} {{{{ {{{0}}} \'{0}\'\\npick={0,choice,0#none|1#one|1<{0} many}\\n'
         'pattern={0,number,0.00} {0,number,#,##0.##}\\nbad={x}\\nopen={0\\nodd={0 1}\\nkind={0,number}{1,color}\\nempty=\\n"); '
         'g.write("t_de.properties","who=de\\nword=Hallo {0}\\n"); g.write("t_de_AT.properties","who=at\\n"); g.write("t_de_AT_x.properties","who=x\\n"); g.write("only_fr.properties","who=fr\\n"); ')
LOCALES = ('"de","",""', '"de","AT",""', '"de","AT","x"', '"de","CH",""', '"it","",""', '"","",""', '"de","","y"')


def bundles():
    make = BEGIN+TEXTS+'var f=g.file("t",null); '
    for place in LOCALES:
        here = make+f'var b=I18NBundle.createBundle(f,g.locale({place})); '
        yield BUNDLE, f'createBundle({FILE},{LOCALE})', here+'g.log+=b.get("who");'+END
        yield BUNDLE, f'createBundle({FILE},{LOCALE},{TEXT})', make+f'var b=I18NBundle.createBundle(f,g.locale({place}),"ISO-8859-1"); g.log+=b.get("who");'+END
        yield BUNDLE, 'getLocale()', here+'g.log+=b.getLocale()+"/"+b.getLocale().getLanguage()+b.getLocale().getCountry()+b.getLocale().getVariant();'+END
        yield BUNDLE, 'keys()', here+'var t=""; for (var k : b.keys()) t+=k+"\\n"; g.log+=g.sorted(t);'+END
        yield BUNDLE, f'debug({TEXT})', here+'b.debug("*"); g.log+=b.get("who")+b.get("only");'+END
        for key in ('who', 'only', 'word', 'none'):
            yield BUNDLE, f'get({TEXT})', here+safe(f'g.log+=b.get("{key}");')+END
        values = '"it",1234567.891,0.256'
        for key in ('word', 'num', 'braces', 'pick', 'pattern', 'bad', 'open', 'odd', 'kind', 'empty', 'none'):
            for given in {'num': ('"a",1234.5,0.256', '9876543.21,2.5,3', '0.0005,3.5,0.005'), 'pick': ('0', '1', '2.5', '-4'), 'pattern': ('1234.565', '0.125', '-7', '123456789')}.get(key, (values, '"one"', '')):
                call = f'b.format("{key}"{","+given if given else ""})'
                yield BUNDLE, f'format({TEXT},java.lang.Object[])', here+safe(f'g.log+={call};')+END
                if place.startswith('"de","",'):
                    yield BUNDLE, 'setSimpleFormatter(boolean)', make+f'I18NBundle.setSimpleFormatter(true); var b=I18NBundle.createBundle(f,g.locale({place})); I18NBundle.setSimpleFormatter(false); '+safe(f'g.log+={call.replace("1234567.891", "17").replace("2.5", "2")};')+END
    yield BUNDLE, f'createBundle({FILE})', make+'var b=I18NBundle.createBundle(f); g.log+=b.get("only");'+END
    yield BUNDLE, f'createBundle({FILE},{TEXT})', make+'var b=I18NBundle.createBundle(f,"UTF-8"); g.log+=b.get("only");'+END
    for name, place in (('gone', LOCALES[1]), ('only', LOCALES[1]), ('only', '"fr","CA",""'), ('only', '"fr","",""')):
        yield BUNDLE, f'createBundle({FILE},{LOCALE})', make+safe(f'var b=I18NBundle.createBundle(g.file("{name}",null),g.locale({place})); g.log+=b.get("who")+b.getLocale();')+END
    for flag in ('true', 'false'):
        yield BUNDLE, 'getSimpleFormatter()', BEGIN+f'g.log+=I18NBundle.getSimpleFormatter(); I18NBundle.setSimpleFormatter({flag}); g.log+=I18NBundle.getSimpleFormatter(); I18NBundle.setSimpleFormatter(false);'+END
        yield BUNDLE, 'getExceptionOnMissingKey()', BEGIN+f'g.log+=I18NBundle.getExceptionOnMissingKey(); I18NBundle.setExceptionOnMissingKey({flag}); g.log+=I18NBundle.getExceptionOnMissingKey(); I18NBundle.setExceptionOnMissingKey(true);'+END
        yield BUNDLE, 'setExceptionOnMissingKey(boolean)', make+f'var b=I18NBundle.createBundle(f,g.locale("de","","")); I18NBundle.setExceptionOnMissingKey({flag}); '+safe('g.log+=b.get("none")+b.format("none",1);')+'I18NBundle.setExceptionOnMissingKey(true);'+END
    yield BUNDLE, '<init>()', BEGIN+'var b=new I18NBundle(); g.log+=b.getLocale()==null; '+safe('b.get("x");')+END


def tasks():
    executor = ASYNC+'AsyncExecutor'
    for args, sig in (('1', 'int'), ('3', 'int'), ('2,"n"', f'int,{TEXT}'), ('0', 'int')):
        make = f'var x=new AsyncExecutor({args}); '
        yield executor, f'<init>({sig})', BEGIN+safe(make+'g.log+=x==null; x.dispose();')+END
        if args == '0':
            continue
        make = BEGIN+make
        yield executor, f'submit({ASYNC}AsyncTask)', make+'var r=x.submit(g.task("a")); var first=r.get(); g.log+=first+"/"; var q=x.submit(g.task("b")); var second=q.get(); g.log+=second+""+r.get();'+END
        yield executor, f'submit({ASYNC}AsyncTask)', make+safe('x.submit(g.task("bad")).get();')+END
        yield executor, 'dispose()', make+'var r=x.submit(g.task("a")); x.dispose(); g.log+=r.isDone()+"/"+r.get(); '+safe('x.submit(g.task("b"));')+END
        yield ASYNC+'AsyncResult', 'get()', make+'var r=x.submit(g.task("c")); var first=r.get(); g.log+=first+"/"+r.get();'+END
        yield ASYNC+'AsyncResult', 'isDone()', make+'var r=x.submit(g.task("c")); r.get(); g.log+=r.isDone();'+END
        yield ASYNC+'AsyncTask', 'call()', make+'x.submit(g.task("d")).get();'+END
    yield ASYNC+'ThreadUtils', 'yield()', BEGIN+'ThreadUtils.yield();'+END
    yield ASYNC+'ThreadUtils', '<init>()', BEGIN+'g.log+=new ThreadUtils()==null;'+END


def fixtures():
    for group in (managed, loaders, bundles, tasks):
        yield from group()


INSTANCES = {'AssetManager': 'g.manager(false)', 'AssetDescriptor': 'new AssetDescriptor("a",g.toy())', 'AssetLoaderParameters': 'new PixmapParameter()', 'AssetLoader': 'g.sync(false)', 'SynchronousAssetLoader': 'g.sync(false)', 'AsynchronousAssetLoader': 'g.async(false)',
             'I18NBundle': 'new I18NBundle()', 'PolygonRegionLoader': 'new PolygonRegionLoader()', **{k+'Loader': f'new {k}Loader(g.finds())' for k in KINDS+WAITING}, 'TextureLoaderInfo': None, 'CubemapLoaderInfo': None,
             **{k+'Parameter': f'new {k}Parameter()' for k in ('Pixmap', 'Sound', 'Music', 'I18NBundle')}, 'AsyncExecutor': 'new AsyncExecutor(1)', 'AsyncResult': 'new AsyncExecutor(1).submit(g.task("a"))',
             'AsyncTask': None, 'ThreadUtils': None, 'AssetErrorListener': None, 'LoadedCallback': None}
NAMED = [name for name, value in INSTANCES.items() if value is None]


def cases():
    yield from type_checks()
    yield from ((owner, method, f'managerCase{i}()') for i, (owner, method, _) in enumerate(fixtures()))


def type_checks():
    yield from ((OWNERS[name], TYPE, f'managerNamed({NAMED.index(name)})' if value is None else f'manager{name}Type()') for name, value in INSTANCES.items())


def ts(body):
    body = body.replace('d.type==Texture.class', 'd.type===Texture.class').replace('var t=""', 'let t=""').replace('String.class', 'String as any').replace('.class', '').replace('new AssetLoaderParameters<Object>', 'new AssetLoaderParameters')
    body = body.replace('for (var k : b.keys())', 'for (const k of b.keys())')
    return convert(body.replace('t.getRegion()', '(t.getRegion() as any)'))


def helpers(language):
    java = language == 'java'
    end = END[:-len('return g.settled();')]
    for name, value in INSTANCES.items():
        if value is None:
            continue
        if java:
            yield f'static Object manager{name}Type() {{ {BEGIN}Object v={value}; Object w=new Color();{end} return v instanceof {name} && !(w instanceof {name}); }}\n'
        else:
            yield f'function manager{name}Type():any {{ {ts(BEGIN)}const v:unknown={ts(value)}; const type:any={name};{end} return ClassReflection.isInstance(type,v) && !ClassReflection.isInstance(type,new Color()); }}\n'
    yield ('static Object' if java else 'function')+f' managerNamed({"int i" if java else "i:number"}) {{ return new AssetTrace().called(i); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object managerCase{i}() {{ {body} }}\n' if java else f'function managerCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.assets.*;
import com.badlogic.gdx.assets.loaders.*;
import com.badlogic.gdx.audio.*;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.scenes.scene2d.ui.Skin;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.async.*;
import java.lang.reflect.Proxy;
import java.util.Locale;
@SuppressWarnings({"unchecked", "rawtypes"})
public final class AssetTrace extends LoadTrace {
    public static final class Toy implements Disposable {
        final String name; final AssetTrace trace;
        Toy(String name, AssetTrace trace) { this.name = name; this.trace = trace; }
        public void dispose() { trace.say("bye " + name); }
    }
    public static final class Other {}
    public static final class Third {}
    synchronized void say(String text) { log += text + ";"; }
    public Class toy() { return Toy.class; }
    public Class other(int i) { return i == 0 ? Other.class : Third.class; }
    public Object thing(String name) { return new Toy(name, this); }
    public String name(Object v) { return v == null ? "null" : v instanceof Toy ? ((Toy)v).name : v.getClass().getSimpleName(); }
    /** The order of an ObjectMap is not part of its contract. */
    public String sorted(String text) { String cut = "\n"; String[] all = text.split(cut); java.util.Arrays.sort(all); return String.join(cut, all); }
    public void sort(Array<String> list) { list.sort(); names(list); }
    public String settled() { log = toyless(log); return out(); }
    public String toyless(String text) { return text.replace("probes.AssetTrace$Toy", "Toy"); }
    public FileHandleResolver finds() { return name -> file(name, null); }
    public Logger logger() {
        return new Logger("m", 3) {
            void line(String kind, String text) { if (!text.startsWith("Loaded: ") && !text.startsWith("Loader set: ")) say(kind + toyless(clean(text))); }
            public void debug(String text) { line("d ", text); }
            public void info(String text) { line("i ", text); }
            public void error(String text) { line("e ", text); }
            public void error(String text, Throwable e) { line("e ", text); }
        };
    }
    public AssetManager manager(boolean loaders) { AssetManager m = new AssetManager(finds(), loaders); m.setLogger(logger()); return m; }
    private Array<AssetDescriptor> ask(String name) {
        say("needs " + name);
        if (name.equals("bad.toy")) throw new GdxRuntimeException("no needs");
        String[] list = name.equals("c.toy") ? new String[] {"a.toy", "a.toy", "b.toy"} : name.equals("d.toy") ? new String[] {"c.toy", "a.toy"} : name.equals("e.toy") ? new String[] {"a.toy", "gone.toy"} : name.equals("b.toy") ? new String[0] : null;
        if (list == null) return null;
        Array<AssetDescriptor> out = new Array<>(); for (String need : list) out.add(new AssetDescriptor(need, Toy.class)); return out;
    }
    private void check(String name) { if (name.equals("gone.toy")) throw new GdxRuntimeException("no file"); }
    public SynchronousAssetLoader sync(boolean plain) {
        return new SynchronousAssetLoader(finds()) {
            public Array getDependencies(String name, FileHandle file, AssetLoaderParameters p) { return ask(name); }
            public Object load(AssetManager m, String name, FileHandle file, AssetLoaderParameters p) { say("load " + name + clean(file.path())); check(name); return new Toy(name, AssetTrace.this); }
        };
    }
    public AsynchronousAssetLoader async(boolean plain) {
        return new AsynchronousAssetLoader(finds()) {
            public Array getDependencies(String name, FileHandle file, AssetLoaderParameters p) { return ask(name); }
            public void loadAsync(AssetManager m, String name, FileHandle file, AssetLoaderParameters p) { say("async " + name + clean(file.path())); check(name); }
            public Object loadSync(AssetManager m, String name, FileHandle file, AssetLoaderParameters p) { say("sync " + name); return new Toy(name, AssetTrace.this); }
        };
    }
    public void waits(AssetManager m, boolean later) { m.setLoader(Toy.class, later ? async(false) : sync(false)); m.setLoader(Other.class, sync(false)); }
    public SynchronousAssetLoader plain(String mark) {
        return new SynchronousAssetLoader(finds()) {
            public Array getDependencies(String name, FileHandle file, AssetLoaderParameters p) { return null; }
            public Object load(AssetManager m, String name, FileHandle file, AssetLoaderParameters p) { say(mark + name); return new Toy(name, AssetTrace.this); }
        };
    }
    public AssetLoaderParameters told(String mark) { AssetLoaderParameters p = new AssetLoaderParameters(); p.loadedCallback = (m, name, type) -> say(mark + name + (type == Toy.class) + m.isLoaded(name)); return p; }
    public AssetErrorListener heard() { return (asset, t) -> say("heard " + toyless(asset.toString()) + t.getMessage()); }
    public Array<Object> list() { return new Array<>(); }
    public void names(Array<String> list) { if (list == null) { log += "none;"; return; } for (String name : list) log += name + ","; log += ";"; }
    public void report(AssetManager m) { say("[" + sorted(clean(m.getDiagnostics())) + "]" + m.getLoadedAssets() + "/" + m.getQueuedAssets() + "/" + n(m.getProgress()) + m.isFinished()); }
    public void needs(Array<AssetDescriptor> list) { if (list == null) { log += "none;"; return; } for (AssetDescriptor a : list) { log += clean(a.fileName) + toyless(ClassReflection.getSimpleName(a.type)) + (a.file == null) + a.params + ";"; } }
    public String kinds(AssetManager m) { String out = ""; for (Class k : new Class[] {Texture.class, TextureAtlas.class, I18NBundle.class}) { Object l = m.getLoader(k); out += l == null ? "none" : l.getClass().getSimpleName(); } return out; }
    public String look(Texture t) { return t.getWidth() + "x" + t.getHeight() + t.getMinFilter() + t.getMagFilter() + t.getUWrap() + t.getVWrap() + t.getTextureData().getFormat() + t.getTextureData().useMipMaps() + ";"; }
    public void shape(PolygonRegion r) { reals(r.getVertices()); reals(r.getTextureCoords()); for (short i : r.getTriangles()) log += i + ","; log += r.getRegion().getRegionWidth() + ";"; }
    public void sounds() {
        Gdx.audio = (Audio)Proxy.newProxyInstance(AssetTrace.class.getClassLoader(), new Class<?>[] {Audio.class}, (p, m, a) -> {
            say(m.getName() + clean(((FileHandle)a[0]).path()));
            Class kind = m.getName().equals("newSound") ? Sound.class : Music.class;
            return Proxy.newProxyInstance(AssetTrace.class.getClassLoader(), new Class<?>[] {kind}, (q, n, b) -> { if (n.getName().equals("dispose")) say("quiet"); return null; });
        });
    }
    public Locale locale(String language, String country, String variant) { return new Locale(language, country, variant); }
    public AsyncTask<String> task(String name) { return () -> { say("run " + name); if (name.equals("bad")) throw new IllegalArgumentException("wrong"); return "done " + name; }; }
    public String called(int i) { return new Class<?>[] {TextureLoader.TextureLoaderInfo.class, CubemapLoader.CubemapLoaderInfo.class, AsyncTask.class, ThreadUtils.class, AssetErrorListener.class, AssetLoaderParameters.LoadedCallback.class}[i].getSimpleName(); }
}
"""

TS = r"""
class Toy { constructor(public name:string,public trace:any) {} dispose():void { this.trace.say("bye "+this.name); } }
class Other {}
class Third {}
export class AssetTrace extends LoadTrace {
    say(text:string):void { this.log+=text+";"; }
    toy():any { return Toy; }
    other(...i:number[]):any { return i.length===0 ? super.other() : i[0]===0 ? Other : Third; }
    thing(name:string):any { return new Toy(name,this); }
    name(v:any):string { return v===null ? "null" : v instanceof Toy ? v.name : ClassReflection.getSimpleName(v.constructor); }
    sorted(text:string):string { const cut="\n"; return text.split(cut).filter(x=>x!=="").sort().join(cut); }
    sort(list:any):void { list.sort(); this.names(list); }
    fault(e:any):string { return e.message===null && e.name!=="GdxRuntimeException" ? e.name : super.fault(e); }
    settled():string { return this.out(); }
    toyless(text:string):string { return text; }
    finds():any { return {resolve:(name:string)=>this.file(name,null)}; }
    logger():any {
        const line=(kind:string,text:string)=>{ if(!text.startsWith("Loaded: ") && !text.startsWith("Loader set: ")) this.say(kind+this.clean(text)); };
        return {debug:(t:string)=>line("d ",t),info:(t:string)=>line("i ",t),error:(t:string)=>line("e ",t),getLevel:()=>3,setLevel:()=>{}};
    }
    manager(loaders:boolean):any { const m=new AssetManager(this.finds(),loaders); m.setLogger(this.logger()); return m; }
    ask(name:string):any {
        this.say("needs "+name);
        if(name==="bad.toy") throw {name:"GdxRuntimeException",message:"no needs"};
        const list=name==="c.toy" ? ["a.toy","a.toy","b.toy"] : name==="d.toy" ? ["c.toy","a.toy"] : name==="e.toy" ? ["a.toy","gone.toy"] : name==="b.toy" ? [] : null;
        if(list===null) return null;
        const out:any=new FrameList<any>(); for(const need of list) out.add(new AssetDescriptor(need,Toy as any)); return out;
    }
    check(name:string):void { if(name==="gone.toy") throw {name:"GdxRuntimeException",message:"no file"}; }
    sync(plain:boolean):any {
        const l:any=new SynchronousAssetLoader(this.finds());
        l.getDependencies=(name:string)=>this.ask(name);
        l.load=(m:any,name:string,file:any)=>{ this.say("load "+name+this.clean(file.path())); this.check(name); return new Toy(name,this); };
        return l;
    }
    async(plain:boolean):any {
        const l:any=new AsynchronousAssetLoader(this.finds());
        l.getDependencies=(name:string)=>this.ask(name);
        l.loadAsync=(m:any,name:string,file:any)=>{ this.say("async "+name+this.clean(file.path())); this.check(name); };
        l.loadSync=(m:any,name:string)=>{ this.say("sync "+name); return new Toy(name,this); };
        return l;
    }
    waits(m:any,later:boolean):void { m.setLoader(Toy,later ? this.async(false) : this.sync(false)); m.setLoader(Other,this.sync(false)); }
    plain(mark:string):any { const l:any=new SynchronousAssetLoader(this.finds()); l.getDependencies=()=>null; l.load=(m:any,name:string)=>{ this.say(mark+name); return new Toy(name,this); }; return l; }
    told(mark:string):any { const p=new AssetLoaderParameters(); p.loadedCallback=(m:any,name:string,type:any)=>this.say(mark+name+(type===Toy)+m.isLoaded(name)); return p; }
    heard():any { return {error:(asset:any,t:any)=>this.say("heard "+asset.toString()+t.message)}; }
    list(...a:any[]):any { return a.length ? (super.list as any)(...a) : new FrameList<any>(); }
    names(list:any,word?:any,found?:any):void { if(found!==undefined) { super.names(list,word,found); return; } if(list===null) { this.log+="none;"; return; } for(let i=0;i<list.size;i++) this.log+=list.get(i)+","; this.log+=";"; }
    report(m:any):void { this.say("["+this.sorted(this.clean(m.getDiagnostics()))+"]"+m.getLoadedAssets()+"/"+m.getQueuedAssets()+"/"+this.n(m.getProgress())+m.isFinished()); }
    needs(list:any):void { if(list===null) { this.log+="none;"; return; } for(let i=0;i<list.size;i++) { const a=list.get(i); this.log+=this.clean(a.fileName)+(a.type===Toy ? "Toy" : ClassReflection.getSimpleName(a.type))+(a.file===null)+(a.params===null ? "null" : "params")+";"; } }
    kinds(m:any):string { let out=""; for(const k of [AssetTexture,AssetAtlas,I18NBundle] as any[]) { const l=m.getLoader(k); out+=l===null ? "none" : l.__gdxConcreteClass.split(".").pop(); } return out; }
    look(t:any):string { return t.getWidth()+"x"+t.getHeight()+t.getMinFilter()+t.getMagFilter()+t.getUWrap()+t.getVWrap()+t.getTextureData().getFormat()+t.getTextureData().useMipMaps()+";"; }
    shape(r:any):void { this.reals(r.getVertices()); this.reals(r.getTextureCoords()); for(const i of r.getTriangles()) this.log+=i+","; this.log+=r.getRegion().getRegionWidth()+";"; }
    sounds():void { const make=(kind:string)=>(file:any)=>{ this.say(kind+this.clean(file.path())); return {dispose:()=>this.say("quiet")}; }; (Gdx as any).audio={newSound:make("newSound"),newMusic:make("newMusic")}; }
    locale(language:string,country:string,variant:string):any { return new Locale(language,country,variant); }
    task(name:string):any { return {call:()=>{ this.say("run "+name); if(name==="bad") throw {name:"IllegalArgumentException",message:"wrong"}; return "done "+name; }}; }
    called(i:number):string { return ClassReflection.getSimpleName(([TextureLoaderInfo,CubemapLoaderInfo,AsyncTask,ThreadUtils,AssetErrorListener,LoadedCallback] as any[])[i]); }
}
"""

MORE = ('audio.Sound', 'audio.Music')


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/AssetTrace.java').write_text(JAVA.replace('a.params + ";"', '(a.params == null ? "null" : "params") + ";"').replace('import com.badlogic.gdx.utils.async.*;\n', 'import com.badlogic.gdx.utils.async.*;\nimport com.badlogic.gdx.utils.reflect.ClassReflection;\n'))
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    mine = ('AssetManager', 'AssetDescriptor', 'AssetErrorListener', 'AssetLoaderParameters', 'LoadedCallback', 'SynchronousAssetLoader', 'AsynchronousAssetLoader', 'TextureLoaderInfo', 'CubemapLoaderInfo', 'AsyncTask', 'ThreadUtils')
    head = f'import {{{", ".join(mine)}}} from {M}assets.c";\nimport {{I18NBundle, Locale}} from {M}i18n.c";\nimport {{TextureAtlas as AssetAtlas}} from {M}contracts.c";\nimport {{Texture as AssetTexture}} from {M}game.c";\n'
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.AssetTrace gl-trace.ts\n')
    java = 'import probes.AssetTrace;\n'+''.join(f'import {n.replace("$", ".")};\n' for n in OWNERS.values())+''.join(f'import com.badlogic.gdx.{n};\n' for n in MORE)
    names = [n for n in OWNERS if n != 'I18NBundle']
    return java, (f'import {{AssetTrace}} from "./gl-trace.ts";\nimport {{I18NBundle}} from {M}i18n.c";\nimport {{{", ".join(names)}}} from {M}assets.c";\n'
                  f'import {{Sound, Music}} from {M}audio.c";\n')
