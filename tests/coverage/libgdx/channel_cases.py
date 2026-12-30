"""Channels of 3D particles, their first values, and sorting by distance."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = 'com.badlogic.gdx.graphics.g3d.particles.'
ARRAY, SORTER, CHANNELS = P + 'ParallelArray', P + 'ParticleSorter', P + 'ParticleChannels'
CHANNEL, FLOATS, INTS, OBJECTS, DESC, START = (f'{ARRAY}${n}' for n in ('Channel', 'FloatChannel', 'IntChannel', 'ObjectChannel', 'ChannelDescriptor', 'ChannelInitializer'))
NONE, FAR = SORTER + '$None', SORTER + '$Distance'
DATA = [P + f'renderers.{n}ControllerRenderData' for n in ('Particle', 'Billboard', 'PointSprite', 'ModelInstance')]
STARTS = ['TextureRegion', 'Color', 'Scale', 'Rotation2d', 'Rotation3d']
SUPPLIER = 'com.badlogic.gdx.utils.ArraySupplier'
OBJ = 'java.lang.Object[]'
KINDS = [(FLOATS, 0), (INTS, 1), (OBJECTS, 2)]


def type_checks():
    owners = [ARRAY, CHANNEL, FLOATS, INTS, OBJECTS, DESC, START, SORTER, NONE, FAR] + DATA + [f'{CHANNELS}${n}Initializer' for n in STARTS]
    for i, owner in enumerate(owners):
        yield owner, '@type', f'ChannelProbe.type({i})'


def cases():
    yield from type_checks()
    yield ARRAY, '<init>(int)', 'ChannelProbe.script(4,"")'
    yield ARRAY, 'capacity', 'ChannelProbe.script(7,"add 0 1")'
    yield ARRAY, 'size', 'ChannelProbe.script(3,"add 0 1;put 1;put 2;size 1;put 3")'
    scripts = {
        f'addChannel({DESC})': ['add 0 2', 'add 1 1;add 1 3;add 0 2', 'add 2 2;add 0 1;put 5'],
        f'addChannel({DESC},{START})': ['start 0 2', 'start 1 1;start 2 2;start 0 3;start 0 1;put 4', 'start 9 1'],
        f'getChannel({DESC})': ['get 0', 'add 0 2;get 0;get 1', 'add 0 2;add 1 1;get 1;put 3;get 1'],
        'removeArray(int)': ['add 0 2;add 1 1;add 2 1;put 3;drop 0;put 4', 'add 0 1;drop 0', 'add 0 1;drop 2', 'drop 0', 'add 0 1;add 1 1;drop 1;put 2'],
        f'addElement({OBJ})': ['put 1;put 2', 'add 0 3;add 1 2;put 1;put 2;put 3;put 4;put 5', 'add 0 5;put 1', 'add 0 1;text 0', 'add 1 1;text 0', 'add 2 1;text 0', 'add 2 2;put 6;text 0'],
        'removeElement(int)': ['add 0 2;add 1 1;put 1;put 2;put 3;take 0;take 1;take 0', 'add 0 2;take 0', 'take 0', 'add 2 2;put 1;put 2;take 0;put 8', 'add 0 1;put 1;take 5'],
        'clear()': ['add 0 2;put 1;clear', 'add 0 1;put 1;clear;add 1 2;put 3'],
        'setCapacity(int)': ['add 0 2;add 1 1;add 2 1;put 1;put 2;room 6;put 3', 'add 0 2;put 1;put 2;room 1', 'add 0 1;put 1;room 4;put 2', 'room 2;add 0 1;put 1;put 2;put 3', 'add 0 1;room -1', 'add 1 1;room 0;put 1'],
    }
    for method, found in scripts.items():
        for script in found:
            # A Float cannot go into an int channel in Java, while numbers in ZX have one type.
            if 'put' in script and any(word in script for word in ('add 0', 'start 0')):
                script = script.replace('add 1 ', 'add 2 ').replace('start 1 ', 'start 2 ')
            yield ARRAY, method, f'ChannelProbe.script(4,"{script}")'
    yield START, f'init({CHANNEL})', 'ChannelProbe.script(4,"start 0 2;start 1 2")'
    for owner, kind in KINDS:
        for stride in (1, 3):
            extra = f',{SUPPLIER}' if kind == 2 else ''
            yield owner, f'<init>({ARRAY},int,int,int{extra})', f'ChannelProbe.channel({kind},{stride},"")'
            yield owner, 'data', f'ChannelProbe.channel({kind},{stride},"add;swap 0 1")'
            for script in ('add', 'size 1;add;add', 'size 9;add'):
                yield owner, f'add(int,{OBJ})', f'ChannelProbe.channel({kind},{stride},"{script}")'
                yield CHANNEL, f'add(int,{OBJ})', f'ChannelProbe.channel({kind},{stride},"{script}")'
            for script in ('add;swap 0 1', 'add;size 1;add;swap 1 0;swap 1 1', 'swap 0 9', 'swap -1 0'):
                yield owner, 'swap(int,int)', f'ChannelProbe.channel({kind},{stride},"{script}")'
                yield CHANNEL, 'swap(int,int)', f'ChannelProbe.channel({kind},{stride},"{script}")'
            for script in ('add;room 1', 'add;room 5;size 4;add', 'room 0', 'room -2'):
                yield owner, 'setCapacity(int)', f'ChannelProbe.channel({kind},{stride},"{script}")'
            for field in ('id', 'data', 'strideSize'):
                yield CHANNEL, field, f'ChannelProbe.channel({kind},{stride},"add")'
            yield CHANNEL, f'<init>({ARRAY},int,java.lang.Object,int)', f'ChannelProbe.channel({kind},{stride},"")'
    for kind in range(3):
        yield DESC, '<init>(int,java.lang.Class,int)', f'ChannelProbe.descriptor({kind},false)'
        yield DESC, 'type', f'ChannelProbe.descriptor({kind},false)'
        yield DESC, 'arraySupplier', f'ChannelProbe.descriptor({kind},false)'
    yield DESC, f'<init>(int,{SUPPLIER},int)', 'ChannelProbe.descriptor(2,true)'
    yield DESC, 'arraySupplier', 'ChannelProbe.descriptor(2,true)'
    for i, name in enumerate(STARTS):
        owner = f'{CHANNELS}${name}Initializer'
        yield owner, '<init>()', f'ChannelProbe.first({i},{[6, 4, 1, 2, 4][i]},3)'
        yield owner, 'get()', f'ChannelProbe.shared({i})'
        for stride in (1, 2, 4, 6, 7):
            for size in (0, 1, 3):
                yield owner, f'init({FLOATS})', f'ChannelProbe.first({i},{stride},{size})'
    yield SORTER, '<init>()', 'ChannelProbe.type(8)'
    yield SORTER, 'setCamera(com.badlogic.gdx.graphics.Camera)', 'ChannelProbe.sort("3,2",1,0)'
    for owner, far in ((NONE, 'false'), (FAR, 'true')):
        yield owner, '<init>()', f'ChannelProbe.room({far},"")'
        for sizes in ('2', '3,5', '5,3,3', '0'):
            yield owner, 'ensureCapacity(int)', f'ChannelProbe.room({far},"{sizes}")'
            yield SORTER, 'ensureCapacity(int)', f'ChannelProbe.room({far},"{sizes}")'
    for sizes in ('0', '1', '3,2', '9', '10', '4,0,7', '30', '17,23', '5,5,5,5', '64'):
        for seed in range(1, 5):
            for method, owner in (('sort', FAR), ('sort', NONE), ('sort', SORTER)):
                yield owner, 'sort(com.badlogic.gdx.utils.Array)', f'ChannelProbe.sort("{sizes}",{seed},{1 if owner == NONE else 0})'
    for sizes, first, last in (('12', 0, 11), ('12', 3, 9), ('20', 5, 19), ('6', 2, 2), ('6', 4, 1)):
        yield FAR, 'qsort(int,int)', f'ChannelProbe.part("{sizes}",{first},{last})'
    for i, owner in enumerate(DATA):
        yield owner, '<init>()', f'ChannelProbe.data({i})'
        names = ('controller', 'positionChannel') if i == 0 else (('modelInstanceChannel',) if i == 3 else ('regionChannel',)) + ('colorChannel', 'scaleChannel', 'rotationChannel')
        for name in names:
            yield owner, name, f'ChannelProbe.data({i})'


def helpers(language):
    return ()


JAVA = r'''package probes;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g3d.*;
import com.badlogic.gdx.graphics.g3d.particles.*;
import com.badlogic.gdx.graphics.g3d.particles.ParallelArray.*;
import com.badlogic.gdx.graphics.g3d.particles.renderers.*;
import com.badlogic.gdx.utils.Array;
import com.badlogic.gdx.utils.reflect.ClassReflection;
public class ChannelProbe {
    static String text(Object data) {
        String out = "[";
        if (data instanceof float[]) for (float value : (float[])data) out += Math.round(value * 100) + ",";
        if (data instanceof int[]) for (int value : (int[])data) out += value * 100 + ",";
        if (data instanceof Object[]) for (Object value : (Object[])data) out += (value == null ? "-" : value instanceof Number ? "" + Math.round(((Number)value).doubleValue() * 100) : value.toString()) + ",";
        return out + "]";
    }
    static String kind(Exception e) { return "!" + e.getClass().getSimpleName() + (e.getClass().getSimpleName().equals("GdxRuntimeException") ? e.getMessage() : ""); }
    static ChannelDescriptor described(int id, int count) { return new ChannelDescriptor(id, id == 0 ? float.class : id == 1 ? int.class : Object.class, count); }
    static String show(ParallelArray array) {
        String out = array.size + "/" + array.capacity;
        for (int id = 0; id < 3; id++) { Channel channel = array.getChannel(described(id, 1)); if (channel != null) out += " " + channel.id + "x" + channel.strideSize + text(channel.data); }
        return out + ";";
    }
    /** Values fit a float channel as well as an int channel: only one kind may hold numbers of the other. */
    static Object[] values(ParallelArray array, int number) {
        Object[] out = new Object[4];
        boolean whole = array.getChannel(described(1, 1)) != null, real = array.getChannel(described(0, 1)) != null;
        for (int i = 0; i < 4; i++) out[i] = whole && !real ? (Object)(number * 10 + i) : (Object)(float)(number * 10 + i);
        return out;
    }
    public static String script(int capacity, String script) {
        ParallelArray array = new ParallelArray(capacity);
        String out = show(array);
        for (String line : script.split(";")) {
            String[] step = line.split(" ");
            int a = step.length > 1 ? Integer.parseInt(step[1]) : 0, b = step.length > 2 ? Integer.parseInt(step[2]) : 0;
            try {
                switch (step[0]) {
                case "add": out += array.addChannel(described(a, b)) == array.getChannel(described(a, b)); break;
                case "start":
                    ChannelInitializer<Channel> start = channel -> { channel.swap(0, 1); if (channel instanceof FloatChannel) ((FloatChannel)channel).data[0] = 7; };
                    out += array.addChannel(described(a % 9, b), a == 9 ? null : start) != null; break;
                case "get": out += array.getChannel(described(a, 1)) == null; break;
                case "drop": array.removeArray(a); break;
                case "put": array.addElement(values(array, a)); break;
                case "text": array.addElement("a", "b", "c"); break;
                case "take": array.removeElement(a); break;
                case "clear": array.clear(); break;
                case "room": array.setCapacity(a); break;
                case "size": array.size = a; break;
                }
            } catch (Exception e) { out += kind(e); }
            out += show(array);
        }
        return out;
    }
    public static String channel(int kind, int stride, String script) {
        ParallelArray array = new ParallelArray(3);
        Channel channel = kind == 0 ? array.new FloatChannel(8, stride, 2) : kind == 1 ? array.new IntChannel(8, stride, 2) : array.new ObjectChannel<Object>(8, stride, 2, Object[]::new);
        String out = "";
        for (String line : script.split(";")) {
            String[] step = line.split(" ");
            int a = step.length > 1 ? Integer.parseInt(step[1]) : 0, b = step.length > 2 ? Integer.parseInt(step[2]) : 0;
            try {
                if (step[0].equals("add")) { if (kind == 1) channel.add(0, 4, 5, 6); else channel.add(0, 4.5f, 5.25f, 6f); }
                if (step[0].equals("swap")) channel.swap(a, b);
                if (step[0].equals("size")) array.size = a;
                if (step[0].equals("room")) { if (kind == 0) ((FloatChannel)channel).setCapacity(a); else if (kind == 1) ((IntChannel)channel).setCapacity(a); else ((ObjectChannel)channel).setCapacity(a); }
            } catch (Exception e) { out += kind(e); }
            Object own = kind == 0 ? ((FloatChannel)channel).data : kind == 1 ? ((IntChannel)channel).data : ((ObjectChannel)channel).data;
            out += channel.id + "x" + channel.strideSize + text(channel.data) + (own == channel.data) + ";";
        }
        return out;
    }
    public static String descriptor(int kind, boolean supplier) {
        ChannelDescriptor it = supplier ? new ChannelDescriptor(5, size -> { Object[] made = new Object[size]; for (int i = 0; i < size; i++) made[i] = "m" + i; return made; }, 2) : new ChannelDescriptor(5, kind == 0 ? float.class : kind == 1 ? int.class : Object.class, 2);
        String out = it.id + "," + it.count + (supplier ? "" : it.type == float.class ? "float" : it.type == int.class ? "int" : "object") + text(it.arraySupplier.get(3));
        return out + text(new ParallelArray(2).addChannel(it).data);
    }
    static ChannelInitializer[] starts() { return new ChannelInitializer[] {new ParticleChannels.TextureRegionInitializer(), new ParticleChannels.ColorInitializer(), new ParticleChannels.ScaleInitializer(), new ParticleChannels.Rotation2dInitializer(), new ParticleChannels.Rotation3dInitializer()}; }
    static ChannelInitializer[] shares() { return new ChannelInitializer[] {ParticleChannels.TextureRegionInitializer.get(), ParticleChannels.ColorInitializer.get(), ParticleChannels.ScaleInitializer.get(), ParticleChannels.Rotation2dInitializer.get(), ParticleChannels.Rotation3dInitializer.get()}; }
    public static String first(int kind, int stride, int size) {
        FloatChannel channel = new ParallelArray(size).new FloatChannel(1, stride, size);
        java.util.Arrays.fill(channel.data, 9);
        try { starts()[kind].init(channel); return text(channel.data); } catch (Exception e) { return kind(e) + text(channel.data); }
    }
    public static String shared(int kind) {
        FloatChannel channel = new ParallelArray(2).new FloatChannel(1, 6, 2);
        shares()[kind].init(channel);
        return (shares()[kind] == shares()[kind]) + "" + (starts()[kind] == shares()[kind]) + text(channel.data);
    }
    static Array<ParticleControllerRenderData> crowd(String sizes, int seed) {
        Array<ParticleControllerRenderData> out = new Array<>();
        int next = seed * 37;
        for (String part : sizes.split(",")) {
            int size = Integer.parseInt(part);
            BillboardControllerRenderData data = new BillboardControllerRenderData();
            data.controller = new ParticleController();
            data.controller.particles = new ParallelArray(size);
            data.controller.particles.size = size;
            data.positionChannel = data.controller.particles.addChannel(ParticleChannels.Position);
            for (int i = 0; i < size * 3; i++) { next = (next * 73 + 41) % 1009; data.positionChannel.data[i] = seed == 4 ? next % 3 : next / 8f - 60; }
            out.add(data);
        }
        return out;
    }
    static Camera camera() { PerspectiveCamera camera = new PerspectiveCamera(60, 200, 100); camera.position.set(1, 2, 10); camera.lookAt(0.5f, 0.5f, 0); camera.update(); return camera; }
    public static String sort(String sizes, int seed, int none) {
        ParticleSorter sorter = none == 1 ? new ParticleSorter.None() : new ParticleSorter.Distance();
        sorter.setCamera(camera());
        int total = 0;
        for (String part : sizes.split(",")) total += Integer.parseInt(part);
        sorter.ensureCapacity(total + 1);
        return text(sorter.sort(crowd(sizes, seed)));
    }
    public static String part(String sizes, int first, int last) {
        ParticleSorter.Distance sorter = new ParticleSorter.Distance();
        sorter.setCamera(camera());
        sorter.ensureCapacity(40);
        String out = text(sorter.sort(crowd(sizes, 2)));
        try { sorter.qsort(first, last); } catch (Exception e) { return kind(e); }
        return out + text(sorter.sort(crowd(sizes, 3)));
    }
    public static String room(boolean far, String sizes) {
        ParticleSorter sorter = far ? new ParticleSorter.Distance() : new ParticleSorter.None();
        sorter.setCamera(camera());
        String out = "";
        for (String part : sizes.split(",")) {
            if (part.length() > 0) sorter.ensureCapacity(Integer.parseInt(part));
            int[] got = sorter.sort(new Array<ParticleControllerRenderData>());
            out += got == null ? "null" : text(got);
        }
        return out;
    }
    public static String data(int kind) {
        ParallelArray array = new ParallelArray(1);
        FloatChannel a = array.new FloatChannel(1, 1, 1);
        ObjectChannel<ModelInstance> b = array.new ObjectChannel<>(2, 1, 1, ModelInstance[]::new);
        if (kind == 1) { BillboardControllerRenderData it = new BillboardControllerRenderData(); String out = "" + (it.regionChannel == null) + (it.colorChannel == null) + (it.scaleChannel == null) + (it.rotationChannel == null) + (it.positionChannel == null); it.regionChannel = it.colorChannel = it.scaleChannel = it.rotationChannel = it.positionChannel = a; return out + (it.regionChannel == a) + (it.rotationChannel == a); }
        if (kind == 2) { PointSpriteControllerRenderData it = new PointSpriteControllerRenderData(); String out = "" + (it.regionChannel == null) + (it.colorChannel == null) + (it.scaleChannel == null) + (it.rotationChannel == null) + (it.positionChannel == null); it.regionChannel = it.colorChannel = it.scaleChannel = it.rotationChannel = it.positionChannel = a; return out + (it.regionChannel == a) + (it.rotationChannel == a); }
        if (kind == 3) { ModelInstanceControllerRenderData it = new ModelInstanceControllerRenderData(); String out = "" + (it.modelInstanceChannel == null) + (it.colorChannel == null) + (it.scaleChannel == null) + (it.rotationChannel == null) + (it.positionChannel == null); it.modelInstanceChannel = b; it.colorChannel = it.scaleChannel = it.rotationChannel = it.positionChannel = a; return out + (it.modelInstanceChannel == b) + (it.rotationChannel == a); }
        ParticleControllerRenderData it = new BillboardControllerRenderData(); ParticleController owner = new ParticleController(); String out = "" + (it.controller == null) + (it.positionChannel == null); it.controller = owner; it.positionChannel = a; return out + (it.controller == owner) + (it.positionChannel == a);
    }
    public static String type(int kind) {
        ParallelArray array = new ParallelArray(1);
        Object[] made = {array, array.new FloatChannel(1, 1, 1), array.new IntChannel(1, 1, 1), array.new ObjectChannel<Object>(1, 1, 1, Object[]::new), described(1, 1), new ParticleSorter.None(), new ParticleSorter.Distance(), new BillboardControllerRenderData(), new PointSpriteControllerRenderData(), new ModelInstanceControllerRenderData(), starts()[0], starts()[1], starts()[2], starts()[3], starts()[4]};
        Class[] types = {ParallelArray.class, Channel.class, FloatChannel.class, IntChannel.class, ObjectChannel.class, ChannelDescriptor.class, ChannelInitializer.class, ParticleSorter.class, ParticleSorter.None.class, ParticleSorter.Distance.class, ParticleControllerRenderData.class, BillboardControllerRenderData.class, PointSpriteControllerRenderData.class, ModelInstanceControllerRenderData.class,
            ParticleChannels.TextureRegionInitializer.class, ParticleChannels.ColorInitializer.class, ParticleChannels.ScaleInitializer.class, ParticleChannels.Rotation2dInitializer.class, ParticleChannels.Rotation3dInitializer.class};
        String out = ClassReflection.getSimpleName(types[kind]) + ClassReflection.isMemberClass(types[kind]) + ClassReflection.isStaticClass(types[kind]);
        for (Object value : made) out += ClassReflection.isInstance(types[kind], value);
        return out;
    }
}
'''


TS = r'''
const {FloatChannel,IntChannel,ObjectChannel,ChannelDescriptor,Channel,ChannelInitializer}=ParallelArray;
function text(data:any):string { let out="["; for(let i=0;i<data.length;i++) { const value=data[i]; out+=(value===null ? "-" : typeof value==="number" ? ""+(Math.round(value*100)+0) : String(value))+","; } return out+"]"; }
const kind=(e:any)=>"!"+e.name+(e.name==="GdxRuntimeException" ? e.message : "");
const described=(id:number,count:number)=>new ChannelDescriptor(id,id===0 ? "float" : id===1 ? "int" : ModelInstance,count);
function show(array:any):string {
    let out=array.size+"/"+array.capacity;
    for(let id=0;id<3;id++) { const channel=array.getChannel(described(id,1)); if(channel!==null) out+=" "+channel.id+"x"+channel.strideSize+text(channel.data); }
    return out+";";
}
const starts=():any[]=>[new ParticleChannels.TextureRegionInitializer(),new ParticleChannels.ColorInitializer(),new ParticleChannels.ScaleInitializer(),new ParticleChannels.Rotation2dInitializer(),new ParticleChannels.Rotation3dInitializer()];
const shares=():any[]=>[ParticleChannels.TextureRegionInitializer.get(),ParticleChannels.ColorInitializer.get(),ParticleChannels.ScaleInitializer.get(),ParticleChannels.Rotation2dInitializer.get(),ParticleChannels.Rotation3dInitializer.get()];
function crowd(sizes:string,seed:number):any {
    const out:any=new GdxArray();
    let next=seed*37;
    for(const part of sizes.split(",")) {
        const size=Number(part), data:any=new BillboardControllerRenderData(), particles=new ParallelArray(size);
        data.controller={particles};
        particles.size=size;
        data.positionChannel=particles.addChannel(ParticleChannels.Position);
        for(let i=0;i<size*3;i++) { next=(next*73+41)%1009; data.positionChannel.data[i]=seed===4 ? next%3 : next/8-60; }
        out.add(data);
    }
    return out;
}
function camera():any { const camera:any=new PerspectiveCamera(60,200,100); camera.position.set(1,2,10); camera.lookAt(0.5,0.5,0); camera.update(); return camera; }
export class ChannelProbe {
    static script(capacity:number,script:string):string {
        const array=new ParallelArray(capacity);
        let out=show(array);
        for(const line of script.split(";")) {
            const step=line.split(" "), a=Number(step[1]), b=Number(step[2]), name=step[0];
            try {
                if(name==="add") out+=array.addChannel(described(a,b))===array.getChannel(described(a,b));
                if(name==="start") { const start={init(channel:any){ channel.swap(0,1); if(ClassReflection.isInstance(FloatChannel,channel)) channel.data[0]=7; }}; out+=array.addChannel(described(a%9,b),a===9 ? null : start)!==null; }
                if(name==="get") out+=array.getChannel(described(a,1))===null;
                if(name==="drop") array.removeArray(a);
                if(name==="put") array.addElement(a*10,a*10+1,a*10+2,a*10+3);
                if(name==="text") array.addElement("a","b","c");
                if(name==="take") array.removeElement(a);
                if(name==="clear") array.clear();
                if(name==="room") array.setCapacity(a);
                if(name==="size") array.size=a;
            } catch(e:any) { out+=kind(e); }
            out+=show(array);
        }
        return out;
    }
    static channel(type:number,stride:number,script:string):string {
        const array=new ParallelArray(3);
        const channel:any=type===0 ? new FloatChannel(array,8,stride,2) : type===1 ? new IntChannel(array,8,stride,2) : new ObjectChannel(array,8,stride,2,ArraySupplier.ANY);
        let out="";
        for(const line of script.split(";")) {
            const step=line.split(" "), a=Number(step[1]), b=Number(step[2]);
            try {
                if(step[0]==="add") { if(type===1) channel.add(0,4,5,6); else channel.add(0,4.5,5.25,6); }
                if(step[0]==="swap") channel.swap(a,b);
                if(step[0]==="size") array.size=a;
                if(step[0]==="room") channel.setCapacity(a);
            } catch(e:any) { out+=kind(e); }
            out+=channel.id+"x"+channel.strideSize+text(channel.data)+"true;";
        }
        return out;
    }
    static descriptor(type:number,supplier:boolean):string {
        const made=(size:number)=>{ const list:unknown[]=[]; for(let i=0;i<size;i++) list.push("m"+i); return list; };
        const it:any=supplier ? new ChannelDescriptor(5,made,2) : new ChannelDescriptor(5,type===0 ? "float" : type===1 ? "int" : ModelInstance,2);
        const out=it.id+","+it.count+(supplier ? "" : it.type==="float" ? "float" : it.type==="int" ? "int" : "object")+text(supplier ? it.arraySupplier(3) : it.arraySupplier.get(3));
        return out+text(new ParallelArray(2).addChannel(it).data);
    }
    static first(type:number,stride:number,size:number):string {
        const channel:any=new FloatChannel(new ParallelArray(size),1,stride,size);
        for(let i=0;i<channel.data.length;i++) channel.data[i]=9;
        try { starts()[type].init(channel); return text(channel.data); } catch(e:any) { return kind(e)+text(channel.data); }
    }
    static shared(type:number):string {
        const channel:any=new FloatChannel(new ParallelArray(2),1,6,2);
        shares()[type].init(channel);
        return (shares()[type]===shares()[type])+""+(starts()[type]===shares()[type])+text(channel.data);
    }
    static sort(sizes:string,seed:number,none:number):string {
        const sorter=none===1 ? new ParticleSorter.None() : new ParticleSorter.Distance();
        sorter.setCamera(camera());
        let total=0;
        for(const part of sizes.split(",")) total+=Number(part);
        sorter.ensureCapacity(total+1);
        return text(sorter.sort(crowd(sizes,seed)));
    }
    static part(sizes:string,first:number,last:number):string {
        const sorter=new ParticleSorter.Distance();
        sorter.setCamera(camera());
        sorter.ensureCapacity(40);
        const out=text(sorter.sort(crowd(sizes,2)));
        try { sorter.qsort(first,last); } catch(e:any) { return kind(e); }
        return out+text(sorter.sort(crowd(sizes,3)));
    }
    static room(far:boolean,sizes:string):string {
        const sorter=far ? new ParticleSorter.Distance() : new ParticleSorter.None();
        sorter.setCamera(camera());
        let out="";
        for(const part of sizes.split(",")) {
            if(part.length>0) sorter.ensureCapacity(Number(part));
            const got:any=sorter.sort(new GdxArray());
            out+=got===null ? "null" : text(got);
        }
        return out;
    }
    static data(type:number):string {
        const array=new ParallelArray(1), a=new FloatChannel(array,1,1,1), b=new ObjectChannel(array,2,1,1,ArraySupplier.ANY);
        if(type===0) { const it:any=new BillboardControllerRenderData(), owner={}; const out=""+(it.controller===null)+(it.positionChannel===null); it.controller=owner; it.positionChannel=a; return out+(it.controller===owner)+(it.positionChannel===a); }
        const it:any=type===1 ? new BillboardControllerRenderData() : type===2 ? new PointSpriteControllerRenderData() : new ModelInstanceControllerRenderData(), first=type===3 ? "modelInstanceChannel" : "regionChannel", held=type===3 ? b : a;
        const out=""+(it[first]===null)+(it.colorChannel===null)+(it.scaleChannel===null)+(it.rotationChannel===null)+(it.positionChannel===null);
        it[first]=held; it.colorChannel=a; it.scaleChannel=a; it.rotationChannel=a; it.positionChannel=a;
        return out+(it[first]===held)+(it.rotationChannel===a);
    }
    static type(number:number):string {
        const array=new ParallelArray(1);
        const made:any[]=[array,new FloatChannel(array,1,1,1),new IntChannel(array,1,1,1),new ObjectChannel(array,1,1,1,ArraySupplier.ANY),described(1,1),new ParticleSorter.None(),new ParticleSorter.Distance(),new BillboardControllerRenderData(),new PointSpriteControllerRenderData(),new ModelInstanceControllerRenderData(),...starts()];
        const types:any[]=[ParallelArray,Channel,FloatChannel,IntChannel,ObjectChannel,ChannelDescriptor,ChannelInitializer,ParticleSorter,ParticleSorter.None,ParticleSorter.Distance,ParticleControllerRenderData,BillboardControllerRenderData,PointSpriteControllerRenderData,ModelInstanceControllerRenderData,
            ParticleChannels.TextureRegionInitializer,ParticleChannels.ColorInitializer,ParticleChannels.ScaleInitializer,ParticleChannels.Rotation2dInitializer,ParticleChannels.Rotation3dInitializer];
        let out=ClassReflection.getSimpleName(types[number])+ClassReflection.isMemberClass(types[number])+ClassReflection.isStaticClass(types[number]);
        for(const value of made) out+=ClassReflection.isInstance(types[number],value);
        return out;
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/ChannelProbe.java').write_text(JAVA)
    gdx = f'{ROOT}/modules/gdx'
    (directory/'channelprobe.ts').write_text(f'''import {{ParallelArray, ParticleSorter, ParticleControllerRenderData, BillboardControllerRenderData, PointSpriteControllerRenderData, ModelInstanceControllerRenderData}} from "{gdx}/particles3d.c";
import {{Array as GdxArray, ArraySupplier}} from "{gdx}/collections.c";
import {{ModelInstance}} from "{gdx}/records.c";
import {{PerspectiveCamera}} from "{gdx}/vector3.c";
import {{ClassReflection, ParticleChannels}} from "{gdx}/contracts.c";
''' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ChannelProbe channelprobe.ts\n')
    return 'import probes.ChannelProbe;\n', 'import {ChannelProbe} from "./channelprobe.ts";\n'
