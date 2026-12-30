"""Exact predicates, triangulation, octrees, animations, counters, logs and screen clearing."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
EXACT = G+'math.ShewchukExactPredicates'
MESH = G+'math.DelaunayTriangulator'
TREE = G+'math.Octree'
HIT = TREE+'$RayCastResult'
COLLIDER = TREE+'$Collider'
ANIM = G+'graphics.g2d.Animation'
MODE = ANIM+'$PlayMode'
PERF = G+'utils.PerformanceCounter'
PERFS = G+'utils.PerformanceCounters'
LOG = G+'utils.Logger'
TIME = G+'utils.TimeUtils'
SCREEN = G+'utils.ScreenUtils'
MATH = G+'math.MathUtils'
FLOATS, SHORTS, SET = (G+'utils.'+name for name in ('FloatArray', 'ShortArray', 'ObjectSet'))
BOX, FRUSTUM, RAY = G+'math.collision.BoundingBox', G+'math.Frustum', G+'math.collision.Ray'

# Points that share a line, a plane, a circle or a sphere, so the sign needs exact work.
DEGENERATE = {
    'orient2d': ((0, 0, 1, 2, 3, 6), (-4, 1, 2, 4, 6, 6), (1, 1, 1, 1, 5, 2)),
    'orient3d': ((0, 0, 0, 1, 2, 3, 4, -1, 5, 5, 1, 8), (1, 0, 0, 0, 1, 0, 0, 0, 1, 3, -4, 2), (2, 1, 1, 4, 2, 2, 6, 3, 3, 9, 7, 1)),
    'incircle': ((3, 4, -3, 4, 5, 0, 0, -5), (-4, 3, 0, 5, 4, -3, -3, -4), (1, 0, 2, 0, 3, 0, 4, 0)),
    'insphere': ((1, 2, 2, 2, 1, -2, -2, 2, 1, 3, 0, 0, 0, -3, 0), (0, 0, 3, 2, 2, 1, -1, -2, 2, -2, -1, 2, 2, -2, 1),
                 (0, 0, 0, 1, 0, 0, 0, 1, 0, 2, 3, 0, 5, 4, 0)),
}


def predicates():
    for method, bases in DEGENERATE.items():
        n = len(bases[0])
        signature = '(' + ','.join(['double'] * n) + ')'
        for index, base in enumerate(bases):
            for step, (scale, shift) in enumerate(((1, 0), (0.1, 0), (0.1, 0.7), (3.7, 10.1), (0.3, 1000.1), (1e-3, 12345.678))):
                values = [scale * x + shift for x in base]
                moved = list(values)
                moved[(index + step) % n] *= 1 + 2 ** -51
                far = list(values)
                for i in range(n):
                    far[i] += (i * 7 % 5 - 2) * 2.0 ** -40
                for row in (values, moved, far):
                    call = '(' + ','.join(repr(float(x)) for x in row) + ');'
                    yield EXACT, method+signature, 'var p=new ShewchukExactPredicates(); return p.'+method+call
                    if step < 2:
                        yield EXACT, method+'fast'+signature, 'var p=new ShewchukExactPredicates(); return p.'+method+'fast'+call
        for seed in range(4):
            row = ','.join(repr(((seed * 37 + i * i * 13 + i * 5) % 97 - 48) / 8) for i in range(n))
            yield EXACT, method+signature, f'return new ShewchukExactPredicates().{method}({row});'
            yield EXACT, method+'fast'+signature, f'return new ShewchukExactPredicates().{method}fast({row});'
    yield EXACT, '<init>()', 'var p=new ShewchukExactPredicates(); return p!=new ShewchukExactPredicates();'
    yield EXACT, '<init>()', ('var p=new ShewchukExactPredicates(); var a=p.incircle(3.1,4.1,-2.9,4.1,5.1,0.1,0.1,-4.9); p.insphere(1.1,2.1,2.1,2.1,1.1,-1.9,-1.9,2.1,1.1,3.1,0.1,0.1,0.1,-2.9,0.1); '
                              'return a==p.incircle(3.1,4.1,-2.9,4.1,5.1,0.1,0.1,-4.9);')


def pseudo(count, seed, span):
    value = seed
    for _ in range(count):
        value = (value * 1103 + 377) % 65521
        yield value % span / 4


POINTS = {
    'none': '', 'one': '1,2', 'two': '1,2,3,4', 'triangle': '0,0,4,0,1,3', 'line': '0,0,1,1,2,2,3,3', 'flat': '3,0,1,0,2,0,5,0',
    'column': '1,5,1,2,1,9,1,-4', 'square': '0,0,0,4,4,4,4,0', 'copies': '2,2,2,2,5,1,2,2,7,7,5,1',
    'grid': ','.join(f'{x},{y}' for y in range(4) for x in range(4)),
    'circle': '5,0,4,3,3,4,0,5,-3,4,-4,3,-5,0,-4,-3,-3,-4,0,-5,3,-4,4,-3',
    'spread': ','.join(map(str, pseudo(40, 17, 400))), 'dense': ','.join(map(str, pseudo(60, 5, 24))),
    'wide': ','.join(map(str, pseudo(30, 91, 40000))), 'sliver': '0,0,100,0.01,200,0,300,0.02,50,-0.01',
}


# Java float literals
POINTS = {name: re.sub(r'(\d\.\d+)', r'\1f', text) for name, text in POINTS.items()}


def ordered(points):
    values = [x for x in points.split(',') if x]
    pairs = sorted(((float(values[i].rstrip('f')), values[i], values[i+1]) for i in range(0, len(values), 2)), key=lambda p: p[0])
    return ','.join(f'{x},{y}' for _, x, y in pairs)


def meshes():
    make = 'var mesh=new DelaunayTriangulator(); '
    for points in POINTS.values():
        tidy = ordered(points)
        count = len([x for x in points.split(',') if x])
        extra = ',' if count else ''
        for flag, data in (('false', points), ('true', tidy)):
            data_code = make + f'var data=new float[]{{{data}}}; '
            yield MESH, 'computeTriangles(float[],boolean)', data_code + f'var out=mesh.computeTriangles(data,{flag}); return out.toString();'
            yield MESH, f'computeTriangles({FLOATS},boolean)', data_code + f'var out=mesh.computeTriangles(new FloatArray(data),{flag}); return out.size+"/"+out.ordered+out;'
            yield MESH, 'computeTriangles(float[],int,int,boolean)', make + f'var slice=new float[]{{-5,9,{data}{extra}7,3}}; return mesh.computeTriangles(slice,2,{count},{flag}).toString();'
    grid = make + f'var data=new float[]{{{POINTS["grid"]}}}; '
    yield MESH, 'computeTriangles(float[],boolean)', grid + 'mesh.computeTriangles(data,false); return data[2]+data[9]*10;'
    yield MESH, 'computeTriangles(float[],boolean)', grid + 'var a=mesh.computeTriangles(data,false); var size=a.size; var b=mesh.computeTriangles(new float[]{0,0,4,0,1,3},false); return (a==b)+"/"+(size>b.size)+b;'
    yield MESH, 'computeTriangles(float[],int,int,boolean)', attempt(make + 'return mesh.computeTriangles(new float[]{0,1},0,32768,false).size+"";')
    yield MESH, f'computeTriangles({FLOATS},boolean)', grid + 'var some=new FloatArray(data); some.size=10; return mesh.computeTriangles(some,false).toString();'
    yield MESH, '<init>()', grid + 'return mesh.computeTriangles(data,false)!=new DelaunayTriangulator().computeTriangles(data,false);'
    trim = f'trim({SHORTS},float[],float[],int,int)'
    for hull, start, count in (('0,0,3,0,3,3,0,3', 0, 8), ('0,0,3,0,0,3', 0, 6), ('9,9,1,1,2,1,2,2,1,2,9,9', 2, 8), ('8,8,9,8,9,9', 0, 6), ('0,0,2,0,2,1,1,1,1,3,0,3', 0, 12)):
        yield MESH, trim, grid + f'var out=mesh.computeTriangles(data,false); mesh.trim(out,data,new float[]{{{hull}}},{start},{count}); return out.toString();'
        yield MESH, trim, grid + f'var out=new ShortArray(mesh.computeTriangles(data,false).toArray()); mesh.trim(out,data,new float[]{{{hull}}},{start},{count}); return out.toString();'


def attempt(body):
    return f'try {{ {body} }} catch(Exception e) {{ return ToolTrace.kind(e); }}'


def trees():
    start = 'var t=new ToolTrace(); '
    for depth, limit in ((0, 1), (1, 2), (3, 1), (4, 3)):
        make = start + f'var tree=new Octree<BoundingBox>(new Vector3(8,-8,8),new Vector3(-8,8,-8),{depth},{limit},new BoxCollider()); '
        fill = make + 'for(int i=0;i<t.boxes.size;i++) tree.add(t.boxes.get(i)); '
        none = 'new ObjectSet<BoundingBox>()'
        boxes = f't.corners(tree.getNodesBoxes(new ObjectSet<BoundingBox>()))'
        ctor = f'<init>({G}math.Vector3,{G}math.Vector3,int,int,{COLLIDER})'
        yield TREE, ctor, make + f'return t.found(tree.getAll({none}))+"/"+{boxes};'
        yield TREE, 'add(java.lang.Object)', fill + f'return t.found(tree.getAll({none}))+"/"+{boxes};'
        yield TREE, 'add(java.lang.Object)', make + f'tree.add(new BoundingBox(new Vector3(20,20,20),new Vector3(21,21,21))); return tree.getAll({none}).size;'
        yield TREE, f'getAll({SET})', fill + f'var out={none}; return tree.getAll(out)==out;'
        yield TREE, f'getNodesBoxes({SET})', fill + f'var out={none}; return tree.getNodesBoxes(out)==out;'
        yield TREE, f'getNodesBoxes({SET})', fill + f'return {boxes};'
        for gone in ((0,), (0, 1, 2), (0, 1, 2, 3, 4, 5, 6), (3, 3)):
            drop = fill + ''.join(f'tree.remove(t.boxes.get({i})); ' for i in gone)
            yield TREE, 'remove(java.lang.Object)', drop + f'return t.found(tree.getAll({none}))+"/"+{boxes};'
        yield TREE, 'remove(java.lang.Object)', fill + f'tree.remove(new BoundingBox()); return t.found(tree.getAll({none}));'
        for corner in ('-7,-7,-7', '3,3,3', '20,20,20'):
            yield TREE, 'update(java.lang.Object)', fill + f'var box=t.boxes.get(1); box.set(new Vector3({corner}),new Vector3({corner})); tree.update(box); return t.found(tree.getAll({none}))+"/"+{boxes};'
        for low, high in (('-8,-8,-8', '8,8,8'), ('0,0,0', '2,2,2'), ('-7,-7,-7', '-1,-1,-1'), ('30,30,30', '31,31,31'), ('4,4,4', '4,4,4')):
            query = fill + f'var out={none}; var got=tree.query(new BoundingBox(new Vector3({low}),new Vector3({high})),out); '
            yield TREE, f'query({BOX},{SET})', query + 'return (got==out)+t.found(out);'
        for eye, look in (('0,0,20', '0,0,0'), ('0,0,0', '5,5,5'), ('20,20,20', '30,30,30'), ('-3,-3,4', '-3,-3,-8')):
            yield TREE, f'query({FRUSTUM},{SET})', fill + f'var out={none}; var got=tree.query(t.view({eye},{look}),out); return (got==out)+t.found(out);'
        for origin, direction in (('-20,1,1', '1,0,0'), ('0,0,0', '1,1,1'), ('0,20,0', '0,-1,0'), ('0,20,0', '0,1,0'), ('5,5,-20', '0,0,1'), ('-20,-20,-20', '1,1,1')):
            ray = f'new Ray(new Vector3({origin}),new Vector3({direction}))'
            yield TREE, f'rayCast({RAY},{HIT})', fill + f'return t.index(tree.rayCast({ray},new RayCastResult<BoundingBox>()));'
        again = 'tree.rayCast(new Ray(new Vector3(0,20,0),new Vector3(0,1,0)),hit)'
        yield HIT, '<init>()', fill + f'var hit=new RayCastResult<BoundingBox>(); var a=t.index(tree.rayCast(new Ray(new Vector3(-20,1,1),new Vector3(1,0,0)),hit)); return a+"/"+t.index({again});'
        yield HIT, '<init>()', make + f'var hit=new RayCastResult<BoundingBox>(); return {again}==null;'
    use = start + 'var hits=new BoxCollider(); var box=t.boxes.get(0); '
    yield COLLIDER, f'intersects({BOX},java.lang.Object)', use + 'return hits.box(new BoundingBox(new Vector3(0,0,0),new Vector3(9,9,9)),box)+"/"+hits.box(new BoundingBox(new Vector3(9,9,9),new Vector3(10,10,10)),box);'
    yield COLLIDER, f'intersects({FRUSTUM},java.lang.Object)', use + 'return hits.view(t.view(0,0,20,0,0,0),box)+"/"+hits.view(t.view(20,20,20,30,30,30),box);'
    yield COLLIDER, f'intersects({RAY},java.lang.Object)', use + 'return hits.ray(new Ray(new Vector3(-20,1,1),new Vector3(1,0,0)),box);'


MODES = ('NORMAL', 'REVERSED', 'LOOP', 'LOOP_REVERSED', 'LOOP_PINGPONG', 'LOOP_RANDOM')
TIMES = ('0', '0.2f', '0.25f', '0.6f', '0.75f', '1', '1.3f', '7.9f', '100')


def animations():
    three = 'var a=new Animation<Object>(0.25f,"a","b","c","d"); '
    items = 'var items=new Array<Object>(); items.add("a"); items.add("b"); items.add("c"); '
    show = 'a.getKeyFrames().length+"/"+a.getPlayMode()+"/"+a.getKeyFrame(0.3f)+(a.getAnimationDuration()==0.75f)'
    yield ANIM, f'<init>(float,{G}utils.Array)', items + f'var a=new Animation<Object>(0.25f,items); items.clear(); return {show};'
    for mode in MODES[:5]:
        yield ANIM, f'<init>(float,{G}utils.Array,{MODE})', items + f'var a=new Animation<Object>(0.25f,items,PlayMode.{mode}); return {show};'
    yield ANIM, '<init>(float,java.lang.Object[])', 'var a=new Animation<Object>(0.25f,"a","b","c"); return ' + show + ';'
    yield ANIM, '<init>(float,java.lang.Object[])', 'var a=new Animation<Object>(0.5f,"a"); return a.getKeyFrames().length+"/"+a.getKeyFrame(9,true);'
    yield ANIM, '<init>(float,java.lang.Object[])', 'var frames=new Object[]{"a","b","c"}; var a=new Animation<Object>(0.25f,frames); frames[1]="z"; return (a.getKeyFrames()==frames)+"/"+' + show + ';'
    for mode in MODES[:5]:
        set_mode = three + f'a.setPlayMode(PlayMode.{mode}); '
        yield ANIM, f'setPlayMode({MODE})', set_mode + 'return a.getPlayMode()+"/"+a.getKeyFrame(1.3f);'
        yield ANIM, 'getPlayMode()', set_mode + 'a.getKeyFrame(3,true); a.getKeyFrame(3,false); return a.getPlayMode().toString();'
        yield ANIM, 'getKeyFrame(float)', set_mode + 'return ""+' + '+'.join(f'a.getKeyFrame({t})' for t in TIMES) + ';'
        yield ANIM, 'getKeyFrameIndex(float)', set_mode + 'return ""+' + '+'.join(f'a.getKeyFrameIndex({t})' for t in TIMES) + ';'
        for loop in ('true', 'false'):
            yield ANIM, 'getKeyFrame(float,boolean)', set_mode + 'return ""+' + '+'.join(f'a.getKeyFrame({t},{loop})' for t in TIMES) + ';'
        yield ANIM, 'getKeyFrameIndex(float)', set_mode + 'return ""+a.getKeyFrameIndex(-0.3f)+a.getKeyFrameIndex(-1.3f);'
        yield ANIM, 'getKeyFrame(float)', set_mode + 'return ""+a.getKeyFrame(-0.6f);'
        yield ANIM, 'getKeyFrame(float)', f'var a=new Animation<Object>(0.25f,new Array<Object>()); a.setPlayMode(PlayMode.{mode}); return ""+a.getKeyFrame(0.6f);'
    random = three + 'a.setPlayMode(PlayMode.LOOP_RANDOM); MathUtils.random.setSeed(42); '
    yield ANIM, 'getKeyFrameIndex(float)', random + 'var text=""; for(int i=0;i<24;i++) text+=a.getKeyFrameIndex(i*0.125f); return text;'
    yield ANIM, 'getKeyFrame(float,boolean)', random + 'var text=""; for(int i=0;i<24;i++) text+=a.getKeyFrame(i*0.125f,true); return text;'
    yield ANIM, 'getKeyFrame(float,boolean)', random + 'var text=""; for(int i=0;i<24;i++) text+=a.getKeyFrame(i*0.125f,false); return text;'
    for time in ('0', '0.99f', '1', '1.2f', '-1'):
        yield ANIM, 'isAnimationFinished(float)', three + f'return a.isAnimationFinished({time});'
    for time in ('0.5f', '0.1f', '2', '0'):
        change = three + f'a.setFrameDuration({time}); '
        yield ANIM, 'setFrameDuration(float)', change + 'return a.getKeyFrameIndex(1.1f)+"/"+a.isAnimationFinished(1.1f);'
        yield ANIM, 'getFrameDuration()', change + 'return a.getFrameDuration();'
        yield ANIM, 'getAnimationDuration()', change + 'return a.getAnimationDuration();'
    yield ANIM, 'getKeyFrames()', three + 'a.getKeyFrames()[2]="z"; return a.getKeyFrame(0.6f)+"/"+a.getKeyFrames().length;'


def counters():
    start = 'var t=new ToolTrace(); var c=new PerformanceCounter("job"); '
    text = 't.rounded(c)'
    yield PERF, '<init>(java.lang.String)', start + f'return t.window(c)+"/"+(c.load.mean==null)+"/"+{text};'
    for size in (1, 3):
        yield PERF, '<init>(java.lang.String,int)', f'var t=new ToolTrace(); var c=new PerformanceCounter("job",{size}); return (c.time.mean==null)+"/"+{text};'
    for field in ('name', 'current', 'valid', 'time.count', 'load.count'):
        yield PERF, field.split('.')[0], start + f'return c.{field};'
    for current, delta in (('0.5f', '2'), ('0.5f', '0.25f'), ('0.01f', '0'), ('1', '1'), ('3', '0.5f')):
        tick = start + f'c.current={current}; c.valid=true; c.tick({delta}); '
        yield PERF, 'tick(float)', tick + f'return {text}+"/"+(c.current==0)+"/"+c.valid;'
        yield PERF, 'tick(float)', tick + f'c.current=0.25f; c.valid=true; c.tick({delta}); return {text};'
        yield PERF, 'load', tick + 'return c.load.latest;'
        yield PERF, 'time', tick + 'return c.time.latest;'
        yield PERF, 'reset()', tick + f'c.current=4; c.valid=true; c.reset(); return {text}+"/"+(c.current==0)+"/"+c.valid+"/"+c.time.count+c.load.count;'
        yield PERF, 'toString()', f'var c=new PerformanceCounter("job",1); c.current={current}; c.valid=true; c.tick({delta}); return c.toString();'
        yield PERF, 'toString(java.lang.StringBuilder)', start.replace('"job"', '"job",1') + f'c.current={current}; c.valid=true; c.tick({delta}); return t.append(c);'
    yield PERF, 'tick(float)', start + 't.begin(); c.tick(1); t.end(); return t.log+c.time.count;'
    yield PERF, 'tick()', start + 't.begin(); c.tick(); c.tick(); t.end(); return t.log+c.time.count;'
    yield PERF, 'tick()', start + 'c.tick(); t.pause(); c.start(); t.pause(); c.stop(); c.tick(); return c.time.count+"/"+(c.time.latest>0.0005f)+"/"+(c.load.latest>0)+"/"+(c.load.latest<1)+"/"+c.valid;'
    yield PERF, 'start()', start + 'c.valid=true; c.start(); return c.valid+"/"+(c.current==0);'
    yield PERF, 'stop()', start + 'c.stop(); return c.valid+"/"+(c.current==0);'
    yield PERF, 'stop()', start + 'c.start(); t.pause(); c.stop(); var a=c.current; c.stop(); var same=c.current==a; c.start(); t.pause(); c.stop(); return c.valid+"/"+(a>0.0005f)+"/"+(a<5)+"/"+same+"/"+(c.current>a);'
    yield PERF, 'reset()', start + 'c.start(); c.reset(); c.stop(); return c.valid+"/"+(c.current==0);'
    group = 'var t=new ToolTrace(); var all=new PerformanceCounters(); var a=all.add("a"); var b=all.add("b",1); '
    yield PERFS, '<init>()', 'var all=new PerformanceCounters(); return all.counters.size;'
    yield PERFS, 'counters', group + 'return all.counters.size+"/"+(all.counters.get(1)==b);'
    yield PERFS, 'add(java.lang.String)', group + 'return a.name+t.window(a)+(all.counters.first()==a);'
    yield PERFS, 'add(java.lang.String,int)', group + 'return b.name+(b.time.mean==null)+(all.counters.peek()==b);'
    ready = group + 'a.current=0.5f; a.valid=true; b.current=0.25f; b.valid=true; '
    yield PERFS, 'tick(float)', ready + 'all.tick(0.5f); return a.time.latest+"/"+a.load.latest+"/"+b.time.latest+"/"+b.load.latest;'
    yield PERFS, 'tick()', ready + 'all.tick(); var early=a.time.count; t.pause(); all.tick(); return early+"/"+a.time.count+"/"+b.time.latest+"/"+(a.load.latest>0);'
    yield PERFS, 'toString(java.lang.StringBuilder)', ready + 'all.tick(2); return t.append(all);'
    yield PERFS, 'toString(java.lang.StringBuilder)', 'var t=new ToolTrace(); return t.append(new PerformanceCounters())+"end";'


def logs():
    start = 'var t=new ToolTrace(); t.begin(); '
    end = 't.end(); return t.log;'
    names = (('error', 'java.lang.Throwable'), ('info', 'java.lang.Exception'), ('debug', 'java.lang.Exception'))
    yield LOG, '<init>(java.lang.String)', 'return new Logger("tag").getLevel();'
    for level in range(-1, 5):
        make = f'var g=new Logger("tag",{level}); '
        yield LOG, '<init>(java.lang.String,int)', start + make + 'g.error("e"); g.info("i"); g.debug("d"); ' + end
        yield LOG, 'getLevel()', make + 'return g.getLevel();'
        yield LOG, 'setLevel(int)', start + f'var g=new Logger("tag"); g.setLevel({level}); g.error("e"); g.info("i"); g.debug("d"); ' + end
        for name, kind in names:
            yield LOG, f'{name}(java.lang.String)', start + make + f'g.{name}("text"); ' + end
            yield LOG, f'{name}(java.lang.String,{kind})', start + make + f'g.{name}("text",t.failure("bad")); ' + end
    for name in ('NONE', 'ERROR', 'INFO', 'DEBUG'):
        yield LOG, name, f'return Logger.{name};'


def times():
    yield TIME, '<init>()', 'return new TimeUtils()!=new TimeUtils();'
    for value in ('0', '1', '999999', '1000000', '-1500000', '123456789012345'):
        yield TIME, 'nanosToMillis(long)', f'return TimeUtils.nanosToMillis({value}L);'
    for value in ('0', '7', '-3', '86400000'):
        yield TIME, 'millisToNanos(long)', f'return TimeUtils.millisToNanos({value}L);'
    start = 'var t=new ToolTrace(); '
    yield TIME, 'nanoTime()', start + 'var a=TimeUtils.nanoTime(); t.pause(); var d=TimeUtils.nanoTime()-a; return (d>=500000)+"/"+(d<5000000000L);'
    yield TIME, 'timeSinceNanos(long)', start + 'var a=TimeUtils.nanoTime(); t.pause(); var d=TimeUtils.timeSinceNanos(a); return (d>=500000)+"/"+(d<5000000000L);'
    yield TIME, 'millis()', 'var a=TimeUtils.millis(); return (a>1700000000000L)+"/"+(TimeUtils.millis()>=a)+"/"+(a%1==0);'
    yield TIME, 'timeSinceMillis(long)', 'var a=TimeUtils.millis(); var d=TimeUtils.timeSinceMillis(a-5000); return (d>=5000)+"/"+(d<9000);'


def screens():
    yield SCREEN, '<init>()', 'return new ScreenUtils()!=new ScreenUtils();'
    color = 'new Color(0.25f,0.5f,0.75f,1)'
    for smooth in ('true', 'false'):
        start = f'var t=new ToolTrace(); t.begin(); t.surface({smooth}); '
        end = 't.end(); return t.log;'
        for signature, args in ((f'{G}graphics.Color', color), ('float,float,float,float', '0.25f,0.5f,0.75f,1')):
            yield SCREEN, f'clear({signature})', start + f'ScreenUtils.clear({args}); ' + end
            for depth in ('true', 'false'):
                yield SCREEN, f'clear({signature},boolean)', start + f'ScreenUtils.clear({args},{depth}); ' + end
        for depth in ('true', 'false'):
            for blend in ('true', 'false'):
                yield SCREEN, 'clear(float,float,float,float,boolean,boolean)', start + f'ScreenUtils.clear(0,0.5f,1,0.5f,{depth},{blend}); ' + end


def fixtures():
    yield from predicates()
    yield from meshes()
    yield from trees()
    yield from animations()
    yield from counters()
    yield from logs()
    yield from times()
    yield from screens()


TYPES = {
    EXACT: 'new ShewchukExactPredicates()', MESH: 'new DelaunayTriangulator()', HIT: 'new RayCastResult<Object>()',
    TREE: 'new Octree<BoundingBox>(new Vector3(),new Vector3(1,1,1),1,1,new BoxCollider())', COLLIDER: 'new BoxCollider()',
    PERF: 'new PerformanceCounter("a")', PERFS: 'new PerformanceCounters()', LOG: 'new Logger("a")',
    TIME: 'new TimeUtils()', SCREEN: 'new ScreenUtils()',
}
WHERE = {EXACT: 'geometry', MESH: 'geometry', HIT: 'vector3', TREE: 'vector3', COLLIDER: 'vector3', ANIM: 'contracts', PERF: 'math',
         PERFS: 'records', LOG: 'contracts', TIME: 'math', SCREEN: 'framebuffers'}


def simple(owner):
    return owner.replace('$', '.').split('.')[-1]


def type_checks():
    for owner in TYPES:
        yield owner, '@type', f'algorithm{simple(owner)}Type()'
    yield MATH, '@type', 'algorithmMathUtilsType()'
    yield ANIM, '@type', 'FrameCases.type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'algorithmCase{i}()'


def ts(body):
    body = re.sub(r'new (?:float|Object)\[\]\{([^}]*)\}', r'[\1]', body)
    body = re.sub(r'new (\w+)<(\w+)>\(', r'new \1<any>(', body)
    body = re.sub(r'(?<=\d)[fL]\b', '', body)
    body = re.sub(r'\bArray<', 'GdxArray<', body).replace('=[];', '=[] as number[];')
    body = body.replace('for(int i', 'for(let i').replace('catch(Exception e)', 'catch(e:any)')
    return re.sub(r'\bvar (\w+)=', r'let \1:any=', body)


def helpers(language):
    java = language == 'java'
    for owner, value in TYPES.items():
        name = simple(owner)
        if java:
            yield f'static Object algorithm{name}Type() {{ Object wide={value}; Object other=new Rectangle(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function algorithm{name}Type() {{ const wide:unknown={ts(value)}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},new Rectangle()); }}\n'
    check = 'return ClassReflection.getSimpleName({0})+ClassReflection.isAssignableFrom({0},{0})+ClassReflection.isAssignableFrom({0},{1})+ClassReflection.isInstance({0},new Rectangle());'
    if java:
        yield f'static Object algorithmMathUtilsType() {{ {check.format("MathUtils.class", "Rectangle.class")} }}\n'
    else:
        yield f'function algorithmMathUtilsType() {{ {check.format("MathUtils", "Rectangle")} }}\n'
    for i, (owner, _, body) in enumerate(fixtures()):
        if owner == ANIM:
            # The 3D Animation has the same simple name, so these live in a class of their own.
            body = attempt(f'return FrameCases.algorithmCase{i}();')
        if java:
            yield f'static Object algorithmCase{i}() {{ {body} }}\n'
        else:
            yield f'function algorithmCase{i}():any {{ {ts(body)} }}\n'


# Compiled by both the JDK and Ziran's Java frontend.
SHARED = '''package probes;
import com.badlogic.gdx.math.Frustum;
import com.badlogic.gdx.math.Intersector;
import com.badlogic.gdx.math.Vector3;
import com.badlogic.gdx.math.Octree.Collider;
import com.badlogic.gdx.math.collision.BoundingBox;
import com.badlogic.gdx.math.collision.Ray;
public class BoxCollider implements Collider<BoundingBox> {
    public boolean intersects(BoundingBox node, BoundingBox box) { return node.intersects(box); }
    public boolean intersects(Frustum frustum, BoundingBox box) { return frustum.boundsInFrustum(box); }
    public boolean box(BoundingBox node, BoundingBox box) { return intersects(node, box); }
    public boolean view(Frustum frustum, BoundingBox box) { return intersects(frustum, box); }
    public float ray(Ray ray, BoundingBox box) { return intersects(ray, box); }
    public float intersects(Ray ray, BoundingBox box) {
        Vector3 hit = new Vector3();
        return Intersector.intersectRayBounds(ray, box, hit) ? hit.dst2(ray.origin) : 1000000;
    }
}
'''
FRAMES = '''package probes;
import com.badlogic.gdx.graphics.g2d.Animation;
import com.badlogic.gdx.graphics.g2d.Animation.PlayMode;
import com.badlogic.gdx.math.MathUtils;
import com.badlogic.gdx.utils.Array;
public class FrameCases {
    public static Object type() { Object a = new Animation<Object>(1, "a"); Object b = new Array<Object>(); return a instanceof Animation && !(b instanceof Animation); }
'''
BOXES = ((0, 0, 0, 2, 2, 2), (-6, -6, -6, -5, -5, -5), (3, 4, 5, 6, 5, 6), (-1, -1, -1, 1, 1, 1), (4, 4, 4, 4.5, 4.5, 4.5), (-7, 5, 1, -2, 6, 2), (5, 5, 5, 7, 7, 7))
JAVA = '''package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.math.collision.*;
import com.badlogic.gdx.utils.*;
public class ToolTrace {
    public String log = "";
    public final Array<BoundingBox> boxes = new Array<BoundingBox>();
    private Application app; private Graphics graphics; private GL20 gl;
    public ToolTrace() {
        float[][] all = {ROWS};
        for (float[] b : all) boxes.add(new BoundingBox(new Vector3(b[0], b[1], b[2]), new Vector3(b[3], b[4], b[5])));
    }
    public static String kind(Exception e) { return e.getClass().getSimpleName(); }
    public String found(ObjectSet<BoundingBox> set) {
        String text = "";
        for (int i = 0; i < boxes.size; i++) if (set.contains(boxes.get(i))) text += i;
        return text + ":" + set.size;
    }
    public int index(BoundingBox box) { return boxes.indexOf(box, true); }
    public String corners(ObjectSet<BoundingBox> set) {
        int volume = 0, low = 0;
        for (BoundingBox box : set) { volume += (int)(box.getWidth() * box.getHeight() * box.getDepth()); low += (int)(box.min.x * 100 + box.min.y * 10 + box.min.z); }
        return set.size + "," + volume + "," + low;
    }
    public Frustum view(float x, float y, float z, float lx, float ly, float lz) {
        PerspectiveCamera camera = new PerspectiveCamera(50, 100, 100);
        camera.near = 1; camera.far = 40;
        camera.position.set(x, y, z);
        camera.lookAt(lx, ly, lz);
        camera.update();
        return camera.frustum;
    }
    public String rounded(PerformanceCounter c) { return c.name + Math.round(c.time.value * 1000) + "," + Math.round(c.load.value * 1000); }
    public String append(PerformanceCounter c) { StringBuilder out = new StringBuilder("<"); return c.toString(out) == out ? out.toString() : "other"; }
    public String append(PerformanceCounters c) { StringBuilder out = new StringBuilder("<"); return c.toString(out) == out ? out.toString() : "other"; }
    public int window(PerformanceCounter c) { return c.time.mean.getWindowSize(); }
    public void pause() { long start = System.nanoTime(); while (System.nanoTime() - start < 1000000) { } }
    public Exception failure(String text) { return new RuntimeException(text); }
    private static Object make(Class<?> type, java.lang.reflect.InvocationHandler handler) {
        return java.lang.reflect.Proxy.newProxyInstance(type.getClassLoader(), new Class<?>[]{type}, handler);
    }
    public void begin() {
        app = Gdx.app; graphics = Gdx.graphics; gl = Gdx.gl;
        Gdx.app = (Application) make(Application.class, (self, method, args) -> {
            log += method.getName() + ":" + args[0] + "/" + args[1] + (args.length > 2 ? "/" + ((Throwable) args[2]).getMessage() : "") + ";";
            return null;
        });
    }
    public void noApp() { begin(); Gdx.app = null; }
    public void type(boolean browser) {
        begin();
        Gdx.app = (Application) make(Application.class, (self, method, args) -> browser ? Application.ApplicationType.WebGL : Application.ApplicationType.Desktop);
    }
    public void surface(boolean smooth) {
        Gdx.graphics = (Graphics) make(Graphics.class, (self, method, args) -> new Graphics.BufferFormat(8, 8, 8, 8, 16, 0, 0, smooth));
        Gdx.gl = (GL20) make(GL20.class, (self, method, args) -> {
            log += method.getName();
            for (Object arg : args) log += "," + Math.round(((Number) arg).floatValue() * 100);
            log += ";";
            return null;
        });
    }
    public void end() { Gdx.app = app; Gdx.graphics = graphics; Gdx.gl = gl; }
}
'''
TS = '''
const mark="[[java:com.badlogic.gdx.math.Octree.Collider]]";
export class BoxCollider {
    constructor(){ (this as any)[mark]=true; }
    box(shape:any,box:any){ return this.intersects(shape,box); }
    view(shape:any,box:any){ return this.intersects(shape,box); }
    ray(shape:any,box:any){ return this.intersects(shape,box); }
    intersects(shape:any,box:any):any {
        if(ClassReflection.isInstance(BoundingBox,shape)) return shape.intersects(box);
        if(ClassReflection.isInstance(Frustum,shape)) return shape.boundsInFrustum(box);
        const hit=new Vector3();
        return Intersector.intersectRayBounds(shape,box,hit) ? hit.dst2(shape.origin) : 1000000;
    }
}
class Text { text="<"; append(more:any){ this.text+=more; return this; } setLength(n:number){ this.text=this.text.slice(0,n); } toString(){ return this.text; } }
export class ToolTrace {
    log="";
    boxes=new GdxArray<any>();
    app:any=null; graphics:any=null; gl:any=null;
    constructor(){ for(const b of [ROWS]) this.boxes.add(new BoundingBox(new Vector3(b[0],b[1],b[2]),new Vector3(b[3],b[4],b[5]))); }
    static kind(e:any){ return e.name; }
    found(set:any){ let text=""; for(let i=0;i<this.boxes.size;i++) if(set.contains(this.boxes.get(i))) text+=i; return text+":"+set.size; }
    index(box:any){ return this.boxes.indexOf(box,true); }
    corners(set:any){
        let volume=0, low=0;
        const all=set.iterator().toArray();
        for(let i=0;i<all.size;i++){ const box=all.get(i); volume+=Math.trunc(box.getWidth()*box.getHeight()*box.getDepth()); low+=Math.trunc(box.min.x*100+box.min.y*10+box.min.z); }
        return set.size+","+volume+","+low;
    }
    view(x:number,y:number,z:number,lx:number,ly:number,lz:number):any {
        const camera=new PerspectiveCamera(50,100,100);
        camera.near=1; camera.far=40;
        camera.position.set(x,y,z);
        camera.lookAt(lx,ly,lz);
        camera.update();
        return camera.frustum;
    }
    rounded(c:any){ return c.name+Math.round(c.time.value*1000)+","+Math.round(c.load.value*1000); }
    append(c:any){ const out=new Text(); return c.toString(out)===out ? out.toString() : "other"; }
    window(c:any){ return c.time.mean.getWindowSize(); }
    pause(){ const start=TimeUtils.nanoTime(); while(TimeUtils.nanoTime()-start<1000000) {} }
    failure(text:string){ return new Error(text); }
    begin(){
        this.app=Gdx.app; this.graphics=Gdx.graphics; this.gl=Gdx.gl;
        const line=(name:string)=>(tag:string,text:string,error?:any)=>{ this.log+=name+":"+tag+"/"+text+(error===undefined?"":"/"+error.message)+";"; };
        Gdx.app={error:line("error"),log:line("log"),debug:line("debug")} as any;
    }
    noApp(){ this.begin(); Gdx.app=null as any; }
    type(browser:boolean){ this.begin(); Gdx.app={getType:()=>browser ? ApplicationType.WebGL : ApplicationType.Desktop} as any; }
    surface(smooth:boolean){
        const record=(name:string)=>(...args:number[])=>{ this.log+=name; for(const arg of args) this.log+=","+Math.round(arg*100); this.log+=";"; };
        Gdx.graphics={getBufferFormat:()=>({coverageSampling:smooth})} as any;
        Gdx.gl={glClearColor:record("glClearColor"),glClear:record("glClear")} as any;
    }
    end(){ Gdx.app=this.app; Gdx.graphics=this.graphics; Gdx.gl=this.gl; }
}
'''


def imports(directory):
    directory = Path(directory)
    for folder in ('fixture', 'probes'):
        (directory/folder).mkdir(exist_ok=True)
    rows = ', '.join('{' + ', '.join(f'{x}f' for x in row) + '}' for row in BOXES)
    (directory/'fixture/ToolTrace.java').write_text(JAVA.replace('ROWS', rows))
    (directory/'probes/BoxCollider.java').write_text(SHARED)
    M = f'{ROOT}/modules/gdx/'
    rows = ','.join('[' + ','.join(map(str, row)) + ']' for row in BOXES)
    (directory/'tools.ts').write_text(f'import {{Gdx}} from "{M}game.c";\nimport {{ApplicationType, ClassReflection}} from "{M}contracts.c";\nimport {{TimeUtils}} from "{M}math.c";\n'
                                      f'import {{Intersector}} from "{M}geometry.c";\nimport {{Array as GdxArray}} from "{M}collections.c";\n'
                                      f'import {{BoundingBox, Frustum, PerspectiveCamera, Vector3}} from "{M}vector3.c";\n' + TS.replace('ROWS', rows))
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ToolTrace tools.ts\n')
    frames = [(i, body) for i, (owner, _, body) in enumerate(fixtures()) if owner == ANIM]
    (directory/'probes/FrameCases.java').write_text(FRAMES + ''.join(f'    public static Object algorithmCase{i}() {{ {body} }}\n' for i, body in frames) + '}\n')
    (directory/'frames.ts').write_text(f'import {{Animation, ClassReflection, PlayMode}} from "{M}contracts.c";\nimport {{MathUtils}} from "{M}math.c";\nimport {{Array as GdxArray}} from "{M}collections.c";\nimport {{ToolTrace}} from "./tools.ts";\n'
                                       'export const FrameCases={\ntype():any { return ClassReflection.isInstance(Animation,new Animation<any>(1,"a")) && !ClassReflection.isInstance(Animation,new GdxArray<any>()); },\n'
                                       + ''.join(f'algorithmCase{i}():any {{ {ts(body)} }},\n' for i, body in frames) + '};\n')
    java = 'import probes.ToolTrace;\nimport probes.BoxCollider;\nimport probes.FrameCases;\n' + ''.join(f'import {owner.replace("$", ".")};\n' for owner in TYPES if owner != LOG)
    # The constant checks of contracts_cases already import Logger.
    client = 'import {ToolTrace, BoxCollider} from "./tools.ts";\nimport {FrameCases} from "./frames.ts";\n'
    for entry in ('geometry', 'math', 'records', 'vector3'):
        names = ', '.join(simple(owner) for owner in TYPES if WHERE[owner] == entry and owner != COLLIDER)
        client += f'import {{{names}}} from "{M}{entry}.c";\n'
    return java, client + f'import {{Collider}} from "{M}vector3.c";\n'
