"""Float quadtree boundaries, subdivision order, nearest ties and node reuse."""

OWNER = 'com.badlogic.gdx.utils.QuadTreeFloat'
ARRAY = 'com.badlogic.gdx.utils.FloatArray'
RECT = 'com.badlogic.gdx.math.Rectangle'
IMPORTS = [(OWNER, 'contracts.c'), (ARRAY, 'arrays.c'), (RECT, 'gdx.c')]
BOUNDS = 'q.setBounds(-8,-4,16,8); '
START = 'var q = new QuadTreeFloat(2,4); '+BOUNDS
POINTS = ((1,-6,3),(2,0,0),(3,-4,-2),(4,6,-2),(5,-1,1),(6,7,3),(7,2,1),(8,-6,3))
ADDS = ''.join(f'q.add({v},{x},{y}); ' for v,x,y in POINTS)
OUT = 'var out = new FloatArray(); out.add(-23); '


def structure():
    for sig, args in [('<init>()',''), ('<init>(int,int)','2,4'), ('<init>(int,int)','1,0')]:
        begin = f'var q = new QuadTreeFloat({args}); '
        for expr in ('maxDepth','maxValues','depth','values.length','count','nw==null ? 1 : 0'):
            yield sig,begin+'return q.'+expr+';'
        for field in ('maxDepth','maxValues','count','depth','values','width','height','x','y'):
            expr = field if field!='values' else 'values.length'
            yield field,begin+BOUNDS+ADDS+'return q.'+expr+';'
    for field in ('x','y','width','height'):
        yield 'setBounds(float,float,float,float)',START+'return q.'+field+';'
    for which in ('nw','sw','ne','se'):
        for field in ('depth','maxDepth','maxValues','x','y','width','height','count','values[0]'):
            yield which,START+ADDS+f'var child=q.{which}; return child==null ? -77 : child.{field};'
    for count in (1,2,3,8):
        insert=''.join(f'q.add({v},{x},{y}); ' for v,x,y in POINTS[:count])
        for expr in ('count','values[0]', 'values[1]', 'values[2]', 'ne==null ? 0 : 1'):
            yield 'add(float,float,float)',START+insert+'return q.'+expr+';'
    for args in ('1,0','2,4'):
        for expr in ('count', 'values.length', 'ne==null ? 0 : 1', 'x', 'maxValues'):
            yield 'reset()',f'var q = new QuadTreeFloat({args}); '+BOUNDS+ADDS+'q.reset(); return q.'+expr+';'
    deep = START+'for(int i=0;i<40;i++) { q.add(i,1,1); } '
    for expr in ('count','depth','values.length','values[0]','values[117]'):
        yield 'add(float,float,float)',deep+'var t=q; while(t.count==-1) { if(t.ne!=null) t=t.ne; else if(t.nw!=null) t=t.nw; else if(t.sw!=null) t=t.sw; else if(t.se!=null) t=t.se; else throw new RuntimeException("missing leaf"); } return t.'+expr+';'
    yield 'reset()',START+ADDS+'var prior=q.se; q.reset(); q.add(7,6,-2); q.add(8,6,-2); q.add(9,6,-2); return prior==q.se ? 1 : 0;'


def searches():
    for args in ('2,4','16,8','1,0'):
        tree=f'var q = new QuadTreeFloat({args}); '+BOUNDS+ADDS+OUT
        for rect in ('-8,-4,16,8','-8,-4,8,4','0,0,0,0','-6,2,2,1','9,2,3,4','-7,-1,9,4'):
            yield f'query({RECT},{ARRAY})',tree+f'q.query(new Rectangle({rect}),out); return out.toString();'
        for circle in ('0,0,0','1,1,1','-6,3,0','-1,1,4','8,4,2','2,-2,10','18,20,1'):
            yield f'query(float,float,float,{ARRAY})',tree+f'q.query({circle},out); return out.toString();'
        for point in ('-5,2','-6,3','-3,0','0,0','0,1','3,1','6,4','8,-4','30,30'):
            for expr in ('found','out.toString()'):
                yield f'nearest(float,float,{ARRAY})',tree+f'var found=q.nearest({point},out); return '+expr+';'
    for expr in ('found','out.size'):
        yield f'nearest(float,float,{ARRAY})',START+OUT+'var found=q.nearest(0,0,out); return '+expr+';'
    yield 'values',START+OUT+'q.add(1,2,3); q.values[0]=77; q.nearest(2,3,out); return out.first();'


def fixtures():
    for group in (structure, searches):
        for sig,body in group():
            yield OWNER,sig,body


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'spatialCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object spatialCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var t=q','let t=q').replace('var ','const ').replace('for(int ','for(let ')
            body=body.replace("new RuntimeException(","new Error(")
            yield f'function spatialCase{i}() {{ {body} }}\n'
