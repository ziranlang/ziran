"""Drive a real Scene2D touchpad through Actor.fire and record batch calls."""
import re
import drawable_cases as draw

OWNER = draw.P + 'ui.Touchpad'
STYLE = OWNER + '$TouchpadStyle'
ART = ('var bg=new BaseDrawable(); bg.setMinSize(100,80); var knob=new BaseDrawable(); '
       'knob.setMinSize(12,20); var style=new TouchpadStyle(bg,knob); ')
START = ART + 'var p=new Touchpad(5,style); '
READY = START + 'p.validate(); '


def send(kind, x, y):
    return (f'var e{kind}=new InputEvent(); e{kind}.setType(Type.touch{kind}); e{kind}.setTouchFocus(false); '
            f'e{kind}.setStageX({x}); e{kind}.setStageY({y}); p.fire(e{kind}); ')


def fixtures():
    for method in ('getPrefWidth()', 'getPrefHeight()', 'getKnobX()', 'getKnobY()'):
        yield f'<init>(float,{STYLE})', START + f'return p.{method};'
        yield method, READY + f'return p.{method};'
    yield 'getStyle()', START + 'return p.getStyle()==style;'
    yield f'setStyle({STYLE})', READY + 'p.setStyle(new TouchpadStyle(knob,bg)); return p.getPrefHeight();'
    yield 'layout()', READY + 'p.setSize(31,47); p.layout(); return p.getKnobX()+p.getKnobY();'
    for x, y in [(50,40), (0,0), (10,40), (50,80), (50,81)]:
        for edit in ('', 'p.setVisible(false);', 'p.setTouchable(Touchable.disabled);'):
            for touchable in ('true', 'false'):
                yield 'hit(float,float,boolean)', READY + edit + f'return p.hit({x},{y},{touchable})==p;'
    for x,y in [(50,40), (53,44), (56,40), (20,40), (90,70), (-10,-40)]:
        down = READY + send('Down',x,y)
        for action in (down, READY + send('Down',58,50) + send('Dragged',x,y),
                       READY + 'p.addListener(new CancelChanges()); ' + send('Down',x,y)):
            for method in ('getKnobX()', 'getKnobY()', 'getKnobPercentX()', 'getKnobPercentY()', 'isTouched()'):
                yield method, action + f'return p.{method};'
    for flag in ('true','false'):
        run = READY + f'p.setResetOnTouchUp({flag}); ' + send('Down',60,50) + send('Up',53,61)
        yield 'getResetOnTouchUp()', run + 'return p.getResetOnTouchUp();'
        yield 'setResetOnTouchUp(boolean)', run + 'return p.getKnobY();'
        yield 'isTouched()', run + 'return p.isTouched();'
    for radius in (0,9,10,20):
        yield 'setDeadzone(float)', READY + f'p.setDeadzone({radius}); p.validate(); ' + send('Down',60,40) + 'return p.getKnobX();'
    for method, operation in [(f'<init>(float,{STYLE})','new Touchpad(-1,style);'), ('setDeadzone(float)','p.setDeadzone(-1);'),
                              (f'setStyle({STYLE})','p.setStyle(null);')]:
        yield method, START + 'try { ' + operation + ' } catch (Exception e) { return e.getMessage(); } return "accepted";'
    for args in ('d,null','null,d','d,d'):
        run = ('var trace=new TextureTrace(); trace.prepare(); ' + draw.patch.BASE + draw.BATCH +
               'var d=new TextureRegionDrawable(r); var p=new Touchpad(0,new TouchpadStyle(' + args + ')); '
               'p.setBounds(4,6,100,80); p.validate(); ' + send('Down',74,46) + 'p.draw(b,0.5f); ')
        for expr in ['trace.region==r','b.getColor().toString()', *(f'trace.values[{i}]' for i in range(4))]:
            yield f'draw({draw.patch.BATCH},float)', run + f'return {expr};'


def cases():
    for i, (method, _) in enumerate(fixtures()):
        yield OWNER, method, f'touchpadCase{i}()'


def helpers(language):
    for i, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object touchpadCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body)
            body = body.replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')
            body = body.replace('catch (Exception e)', 'catch (e)').replace('e.getMessage()', '(e as Error).message')
            yield f'function touchpadCase{i}() {{ {body} }}\n'
