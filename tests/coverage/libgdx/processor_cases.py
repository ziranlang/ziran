"""Input events, listener short circuiting, queue compression and timestamps."""
import re

G = 'com.badlogic.gdx.'
PROC, ADAPTER, MUX, QUEUE = (G+n for n in ('InputProcessor','InputAdapter','InputMultiplexer','InputEventQueue'))
IMPORTS = [(n,'records.c') for n in (PROC,ADAPTER,MUX,QUEUE)]+[(G+'utils.Array','collections.c')]
EVENTS = [('keyDown','int','19'),('keyUp','int','20'),('keyTyped','char','(char)97'),
          ('touchDown','int,int,int,int','9,10,1,2'),('touchUp','int,int,int,int','20,30,2,0'),
          ('touchCancelled','int,int,int,int','20,30,2,0'),('touchDragged','int,int,int','17,-3,2'),
          ('mouseMoved','int,int','8,9'),('scrolled','float,float','1.5f,-2.25f')]
START = 'var a = new ProbeProcessor(); var b = new ProbeProcessor(); var c = new ProbeProcessor(); '
BOTH = START+'var m = new InputMultiplexer(new InputProcessor[]{a,b}); '
Q = START+'var q = new InputEventQueue(); '


def fixtures():
    yield ADAPTER,'<init>()','return new InputAdapter().keyUp(0);'
    yield MUX,'<init>()','return new InputMultiplexer().size();'
    for prop in ['m.size()', 'm.getProcessors().first() == a ? 1 : 0', 'm.getProcessors().peek() == b ? 1 : 0']:
        yield MUX,'<init>('+PROC+'[])',BOTH+'return '+prop+';'
    for method,operation in [('addProcessor('+PROC+')','m.addProcessor(c)'),('addProcessor(int,'+PROC+')','m.addProcessor(0,c)'),
                             ('removeProcessor(int)','m.removeProcessor(0)'),('removeProcessor('+PROC+')','m.removeProcessor(b)'),
                             ('setProcessors('+PROC+'[])','m.setProcessors(new InputProcessor[]{c,a})'),
                             ('setProcessors('+G+'utils.Array)','var list = new Array<InputProcessor>(); list.add(b); m.setProcessors(list)')]:
        for check in ['m.size()','m.getProcessors().first() == a ? 1 : 0','m.getProcessors().first() == b ? 1 : 0','m.getProcessors().peek() == c ? 1 : 0']:
            yield MUX,method,BOTH+operation+'; return '+check+';'
    yield MUX,'clear()',BOTH+'var old = m.getProcessors(); m.clear(); return old.size;'
    yield MUX,'size()',BOTH+'m.addProcessor(a); return m.size();'
    yield MUX,'getProcessors()',BOTH+'m.getProcessors().clear(); return m.size();'
    yield QUEUE,'<init>()',Q+'return q.getCurrentEventTime();'
    for name,types,args in EVENTS:
        call = f'{name}({args})'
        sig = f'{name}({types})'
        yield ADAPTER,sig,f'return new InputAdapter().{call};'
        yield PROC,sig,START+f'InputProcessor p = a; a.take = true; return p.{call};'
        for take in ('','a.take = true; ','b.take = true; '):
            state = BOTH+take+f'var used = m.{call}; '
            for expr in ('used','a.calls','b.calls','a.last'):
                yield MUX,sig,state+f'return {expr};'
        if name != 'touchCancelled':
            method = f'{name}({types},long)'
            action = f'q.{name}({args},JTIME)'
            for expr in ('used','a.calls','a.last','q.getCurrentEventTime()'):
                yield QUEUE,method,Q+f'var used = {action}; q.drain(a); return {expr};'
    for step in ['q.mouseMoved(1,2,10); q.mouseMoved(3,4,20);',
                 'q.touchDragged(1,2,0,10); q.touchDragged(7,6,1,12); q.touchDragged(3,4,0,21);',
                 'q.keyDown(1,10); q.keyUp(2,20); q.drain(null);',
                 'q.keyDown(7,30); q.drain(a); q.keyTyped((char)66,40);']:
        setup = Q+step+' q.drain(a); q.drain(a); '
        for expr in ('a.calls','a.last','a.total'):
            yield QUEUE,'drain('+PROC+')',setup+'return '+expr+';'
        yield QUEUE,'getCurrentEventTime()',setup+'return q.getCurrentEventTime();'


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'processorCase{i}()'


def helpers(language):
    java = language == 'java'
    if java:
        yield 'static class ProbeProcessor implements InputProcessor { boolean take = false; int calls = 0; float last = 0; float total = 0;\n'
    else:
        yield 'class ProbeProcessor implements InputProcessor { take = false; calls = 0; last = 0; total = 0;\n'
    for name,types,_ in EVENTS:
        params = types.split(',')
        if java:
            signature = ','.join(f'{t} a{i}' for i,t in enumerate(params))
            yield f'public boolean {name}({signature}) {{ '
        else:
            signature = ','.join(f'a{i}:number' for i in range(len(params)))
            yield f'{name}({signature}):boolean {{ '
        yield 'this.calls++; this.last = '+' + '.join(f'a{i}*{i+1}' for i in range(len(params)))+'; this.total += this.last; return this.take; }\n'
    yield '}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if java:
            yield f'static Object processorCase{i}() {{ '+body.replace('JTIME','4294967312L')+' }\n'
        else:
            body = body.replace('JTIME','4294967312').replace('InputProcessor p = ', 'const p: InputProcessor = ')
            body = body.replace('var ','const ').replace('new Array<','new GdxArray<').replace('(char)','')
            body = re.sub(r'new InputProcessor\[\]\{([^}]*)\}',r'[\1]',body)
            body = re.sub(r'(?<=\d)f\b','',body)
            yield f'function processorCase{i}() {{ {body} }}\n'
