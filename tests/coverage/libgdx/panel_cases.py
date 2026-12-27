"""Drawable layout, child ownership and pointer interactions of Scene2D widgets."""
import re

S = 'com.badlogic.gdx.scenes.scene2d.'
ACTOR, IMAGE, PANE = S+'Actor', S+'ui.Image', S+'ui.SplitPane'
STYLE, DRAW = PANE+'$SplitPaneStyle', S+'utils.Drawable'
SCALE = 'com.badlogic.gdx.utils.Scaling'
IMPORTS = [(name,'scene.c') for name in (IMAGE,PANE,ACTOR,S+'ui.Container',S+'InputEvent',S+'InputEvent.Type')]
IMPORTS += [(STYLE.replace('$','.'),'records.c'),(S+'utils.BaseDrawable','records.c'),(SCALE,'gdx.c')]
DRAWABLE = 'var d = new BaseDrawable(); d.setMinWidth(8); d.setMinHeight(4); '


def images():
    for sig, args in [('', ''), (DRAW,'d'), (DRAW+','+SCALE,'d,Scaling.fit'), (DRAW+','+SCALE+',int','d,Scaling.fill,18')]:
        start = DRAWABLE+f'var w = new Image({args}); '
        for expr in ('getWidth()', 'getHeight()', 'getAlign()', 'getDrawable()==d ? 1 : 0'):
            yield IMAGE,'<init>('+sig+')',start+'return w.'+expr+';'
    start = DRAWABLE+'var w = new Image(d); w.setSize(35,23); '
    for mode in ('stretch','fit','fill','none','stretchY','contain'):
        for align in (1,10,20):
            setup = start+f'w.setScaling(Scaling.{mode}); w.setAlign({align}); w.layout(); '
            for expr in ('getImageX()', 'getImageY()', 'getImageWidth()', 'getImageHeight()'):
                yield IMAGE,expr,setup+'return w.'+expr+';'
            yield IMAGE,'layout()',setup+'w.setSize(17,9); w.layout(); return w.getImageX()+w.getImageHeight();'
            yield IMAGE,'setScaling('+SCALE+')',setup+'return w.getImageWidth();'
            yield IMAGE,'setAlign(int)',setup+'return w.getImageY();'
    for expr in ('getMinWidth()','getMinHeight()','getPrefWidth()','getPrefHeight()','getAlign()', 'getDrawable()'):
        yield IMAGE,expr,start+'return w.'+expr+('==d ? 1 : 0;' if expr=='getDrawable()' else ';')
    yield IMAGE,'setDrawable('+DRAW+')',start+'w.validate(); w.setDrawable(new BaseDrawable()); return w.needsLayout();'
    yield IMAGE,'setDrawable('+DRAW+')',start+'w.setDrawable(null); return w.getPrefWidth();'
    yield IMAGE,'setScaling('+SCALE+')',start+'try { w.setScaling(null); } catch (Exception e) { return e.getMessage(); } return "accepted";'
    for base in ('var w = new Image(); ',start+'w.setName("badge"); '):
        yield IMAGE,'toString()',base+'return w.toString();'


def panes():
    actors = 'var a = new Actor(); a.setSize(17,27); var b = new Actor(); b.setSize(8,33); '
    layout = 'var a = new Container(); a.minSize(11,15).prefSize(20,27); var b = new Container(); b.minSize(12,7).prefSize(16,12); '
    style = DRAWABLE+'var style = new SplitPaneStyle(d); '
    sig = f'<init>({ACTOR},{ACTOR},boolean,{STYLE})'
    for vertical in ('true','false'):
        new = style+f'var w = new SplitPane(a,b,{vertical},style); '
        for children in (actors,layout):
            start = children+new
            for expr in ('getWidth()', 'getHeight()', 'getSplitAmount()', 'isVertical()', 'getChildren().size'):
                yield PANE,sig,start+'return w.'+expr+';'
            for expr in ('getMinWidth()','getMinHeight()','getPrefWidth()','getPrefHeight()','getMinSplitAmount()','getMaxSplitAmount()','getSplitAmount()','isVertical()'):
                yield PANE,expr,start+'return w.'+expr+';'
            for amount in ('-1','0.35f','2'):
                setup = start+f'w.setSize(71,51); w.setSplitAmount({amount}); '
                yield PANE,'setSplitAmount(float)',setup+'return w.getSplitAmount();'
                for result in ('w.getSplitAmount()', 'a.getHeight()', 'a.getWidth()', 'a.getY()', 'b.getWidth()', 'b.getHeight()', 'b.getX()'):
                    yield PANE,'layout()',setup+'w.layout(); return '+result+';'
        start = actors+new
        yield PANE,'setVertical(boolean)',start+'w.setVertical(!w.isVertical()); return w.getPrefWidth();'
        yield PANE,'getStyle()',start+'return w.getStyle()==style ? 1 : 0;'
        yield PANE,'setStyle('+STYLE+')',start+'w.setStyle(new SplitPaneStyle(new BaseDrawable())); return w.getPrefWidth()+w.getPrefHeight();'
        for which in ('Min','Max'):
            method='set'+which+'SplitAmount'
            for v in ('0.25f','0.75f'):
                yield PANE,method+'(float)',start+f'w.{method}({v}); w.layout(); return w.getSplitAmount();'
            yield PANE,method+'(float)',start+f'try {{ w.{method}(2); }} catch (Exception e) {{ return e.getMessage(); }} return "accepted";'
        yield PANE,'layout()',start+'w.setMinSplitAmount(0.8f); w.setMaxSplitAmount(0.4f); w.layout(); return w.getSplitAmount();'
        for which,child in [('First','a'),('Second','b')]:
            for arg in ('null','new Actor()'):
                setup=start+f'w.set{which}Widget({arg}); '
                for expr in (child+'.getParent()==null ? 1 : 0','w.getChildren().size'):
                    yield PANE,f'set{which}Widget({ACTOR})',setup+'return '+expr+';'
        for child in ('a','b','new Actor()'):
            for option,typ in [('', ''),(',false',',boolean')]:
                for result in ('removed', 'w.getChildren().size'):
                    yield PANE,f'removeActor({ACTOR}{typ})',start+f'var removed = w.removeActor({child}{option}); return {result};'
        yield PANE,'removeActorAt(int,boolean)',start+'return w.removeActorAt(0,true)==a ? 1 : 0;'
        for method,args in [(f'addActor({ACTOR})','addActor(new Actor())'),(f'addActorAt(int,{ACTOR})','addActorAt(0,new Actor())'),(f'addActorBefore({ACTOR},{ACTOR})','addActorBefore(b,new Actor())')]:
            yield PANE,method,start+'try { w.'+args+'; } catch (Exception e) { return e.getMessage(); } return "accepted";'
        event = start+'w.setSize(68,64); w.layout(); var e = new InputEvent(); e.setTouchFocus(false); e.setStageY(32); '
        for x in (0,32,68,80):
            yield PANE,'isCursorOverHandle()',event+f'e.setType(Type.mouseMoved); e.setStageX({x}); w.fire(e); return w.isCursorOverHandle();'
        drag = event+'e.setType(Type.touchDown); e.setPointer(0); e.setButton(0); e.setStageX(32); w.fire(e); e.setType(Type.touchDragged); e.setStageX(47); e.setStageY(17); w.fire(e); '
        yield PANE,'getSplitAmount()',drag+'return w.getSplitAmount();'


def fixtures():
    yield from images()
    yield from panes()


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'panelCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object panelCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('catch (Exception e)','catch (e)').replace('e.getMessage()','(e as Error).message')
            body=re.sub(r'(?<=\d)f\b','',body)
            yield f'function panelCase{i}() {{ {body} }}\n'
