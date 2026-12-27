"""Stack sizing and progress values, including interrupted animations."""
import re
S = 'com.badlogic.gdx.scenes.scene2d.'
UI = S+'ui.'
STACK, BAR = UI+'Stack', UI+'ProgressBar'
STYLE = BAR+'$ProgressBarStyle'
INTERPOLATION = 'com.badlogic.gdx.math.Interpolation'
IMPORTS = [(n,'scene.c') for n in (STACK,BAR,S+'Actor',UI+'Container')]
IMPORTS += [(STYLE.replace('$','.'),'records.c'),(S+'utils.BaseDrawable','records.c'),(INTERPOLATION,'math.c')]


def stack():
    actors = 'var a = new Actor(); a.setBounds(5,6,30,18); var b = new Actor(); b.setSize(20,31); '
    start = actors+'var w = new Stack(new Actor[]{a,b}); '
    for expr in ('getWidth()', 'getHeight()', 'isTransform()', 'getTouchable().ordinal()'):
        yield STACK,'<init>()','return new Stack().'+expr+';'
    for expr in ('a.getParent()==w ? 1 : 0','w.getChildren().size','w.getPrefHeight()'):
        yield STACK,'<init>('+S+'Actor[])',start+'return '+expr+';'
        yield STACK,'add('+S+'Actor)',actors+'var w = new Stack(); w.add(b); w.add(a); return '+expr+';'
    for axis in ('Width','Height'):
        for size in ('Min','Max','Pref'):
            m='get'+size+axis+'()'
            for setup in (start,'var w = new Stack(); ',start+'var c = new Container(); c.minSize(32,12).prefSize(75,42).maxSize(120,98); w.add(c); ',
                          start+'var c = new Container(); c.maxSize(35,66); var d = new Container(); d.maxSize(28,89); w.add(c); w.add(d); '):
                yield STACK,m,setup+'return w.'+m+';'
    for expr in ('a.getX()', 'b.getY()', 'a.getHeight()', 'b.getWidth()', 'w.getPrefWidth()'):
        yield STACK,'layout()',start+'w.setSize(51,67); w.layout(); return '+expr+';'
    for op in ('','w.invalidate(); '):
        yield STACK, 'invalidate()' if op else 'getPrefWidth()',start+'w.getPrefWidth(); a.setWidth(91); '+op+'return w.getPrefWidth();'


def bar():
    style='var bg = new BaseDrawable(); bg.setMinWidth(8); bg.setMinHeight(12); var k = new BaseDrawable(); k.setMinWidth(10); k.setMinHeight(3); var style = new ProgressBarStyle(bg,k); '
    sig = '<init>(float,float,float,boolean,'+STYLE+')'
    for vertical in ('true','false'):
        new = style+f'var b = new ProgressBar(-10,30,2,{vertical},style); '
        for method in ('getMinValue()', 'getMaxValue()', 'getStepSize()', 'getValue()', 'getPercent()', 'isVertical()', 'getPrefWidth()', 'getPrefHeight()', 'isDisabled()', 'getProgrammaticChangeEvents()'):
            yield BAR,sig,new+'return b.'+method+';'
            yield BAR,method,new+'b.setValue(9); return b.'+method+';'
        yield BAR,'getStyle()',new+'return b.getStyle()==style ? 1 : 0;'
        yield BAR,'setStyle('+STYLE+')',new+'b.setStyle(new ProgressBarStyle(k,bg)); return b.getStyle().knob == bg ? 1 : 0;'
        for value in (-20,-10,-9,0,3,28,64):
            for expr in ('changed','b.getValue()','b.getPercent()'):
                yield BAR,'setValue(float)',new+f'var changed=b.setValue({value}); return '+expr+';'
        for method,change,expr in [('setRange(float,float)','setRange(6,12)','getValue()'),('setRange(float,float)','setRange(3,3)','getPercent()'),
                                   ('setProgrammaticChangeEvents(boolean)','setProgrammaticChangeEvents(false)','getProgrammaticChangeEvents()'),('setDisabled(boolean)','setDisabled(true)','isDisabled()'),('setStepSize(float)','setStepSize(7)','getStepSize()')]:
            yield BAR,method,new+'b.'+change+'; return b.'+expr+';'
        anim = new+'b.setAnimateDuration(2); b.setValue(30); '
        for delta in ('0','0.5f','1','2','3'):
            for expr in ('getVisualValue()', 'getVisualPercent()', 'isAnimating()'):
                yield BAR,expr,anim+f'b.act({delta}); return b.'+expr+';'
                yield BAR,'act(float)',anim+f'b.act({delta}); b.setValue(14); b.act(1); return b.'+expr+';'
        yield BAR,'setAnimateDuration(float)',anim+'return b.isAnimating();'
        yield BAR,'updateVisualValue()',anim+'b.act(0.5f); b.updateVisualValue(); return b.getVisualValue();'
        for name in ('Animate','Visual'):
            yield BAR,f'set{name}Interpolation({INTERPOLATION})',anim+f'b.set{name}Interpolation(Interpolation.pow2In); b.act(1); return b.getVisualPercent();'
        for method,call in [('setRange(float,float)','setRange(20,10)'),('setStepSize(float)','setStepSize(0)'),('setAnimateInterpolation('+INTERPOLATION+')','setAnimateInterpolation(null)')]:
            yield BAR,method,new+'try { b.'+call+'; } catch (IllegalArgumentException e) { return e.getMessage(); } return "accepted";'


def fixtures():
    yield from stack()
    yield from bar()


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'controlCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object controlCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('new Actor[]{a,b}','[a,b]').replace('catch (IllegalArgumentException e)','catch (e)').replace('e.getMessage()','(e as Error).message')
            body=re.sub(r'(?<=\d)f\b','',body)
            yield f'function controlCase{i}() {{ {body} }}\n'
