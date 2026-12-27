"""ScrollPane layout, timed motion and dispatched input on real Scene2D actors."""
import re

S = 'com.badlogic.gdx.scenes.scene2d.'
ACTOR = S + 'Actor'
PANE = S + 'ui.ScrollPane'
STYLE = PANE + '$ScrollPaneStyle'
IMPORTS = [(name, 'scene.c') for name in (PANE, ACTOR, S+'ui.Container', S+'InputEvent', S+'InputEvent.Type')]
IMPORTS += [(STYLE.replace('$','.'), 'records.c'), (S+'utils.BaseDrawable', 'records.c')]
ACT = 'var a = new Actor(); a.setSize(320,230); '
BASE = ACT + 'var p = new ScrollPane(a); p.setSize(100,80); p.validate(); '
BARS = ('var bg = new BaseDrawable(); bg.setPadding(2,3,4,5); '
        'var h = new BaseDrawable(); h.setMinSize(14,7); var v = new BaseDrawable(); v.setMinSize(9,12); '
        'var style = new ScrollPaneStyle(bg,h,h,v,v); var p = new ScrollPane(a,style); p.setSize(100,80); ')


def ownership():
    yield f'<init>({ACTOR})', ACT + 'var p = new ScrollPane(a); return p.getWidth() + p.getHeight();'
    yield f'<init>({ACTOR},{STYLE})', ACT + BARS + 'return p.getStyle() == style && a.getParent() == p;'
    yield 'getStyle()', BASE + 'return p.getStyle().background == null;'
    yield f'setStyle({STYLE})', ACT + BARS + 'p.validate(); p.setStyle(new ScrollPaneStyle()); p.validate(); return p.getScrollHeight();'
    yield f'setStyle({STYLE})', BASE + 'try { p.setStyle(null); return false; } catch (Exception e) { return p.getStyle() != null; }'
    for name in ('Actor', 'Widget'):
        yield f'get{name}()', BASE + f'return p.get{name}() == a;'
        yield f'set{name}({ACTOR})', BASE + f'var b = new Actor(); p.set{name}(b); return !a.hasParent() && b.getParent() == p;'
        yield f'set{name}({ACTOR})', BASE + f'p.set{name}(null); return !a.hasParent() && p.getActor() == null;'
    for name, prefix, sig in [('addActor', '', ''), ('addActorAt', '0,', 'int,'),
                              ('addActorAfter', 'a,', ACTOR+','), ('addActorBefore', 'a,', ACTOR+',')]:
        yield f'{name}({sig}{ACTOR})', BASE + f'try {{ p.{name}({prefix}new Actor()); return false; }} catch (Exception e) {{ return p.getChildren().size == 1; }}'
    for tail, arg in [('', ''), (',boolean', ',false')]:
        yield f'removeActor({ACTOR}{tail})', BASE + f'return p.removeActor(a{arg}) && p.getActor() == null && !a.hasParent();'
        yield f'removeActor({ACTOR}{tail})', BASE + f'return p.removeActor(new Actor(){arg});'
    yield 'removeActorAt(int,boolean)', BASE + 'return p.removeActorAt(0,true) == a && !a.hasParent() && p.getActor() == null;'


def geometry():
    for size in ((40,20), (88,150), (130,73), (230,220)):
        start = f'var a = new Actor(); a.setSize({size[0]},{size[1]}); ' + BARS
        for mode in ('true', 'false'):
            setup = start + f'p.setScrollbarsOnTop({mode}); p.validate(); '
            for name in ('getMinWidth', 'getMinHeight', 'getPrefWidth', 'getPrefHeight',
                         'getScrollBarWidth', 'getScrollBarHeight', 'getScrollWidth', 'getScrollHeight',
                         'isScrollX', 'isScrollY', 'getMaxX', 'getMaxY'):
                yield name + '()', setup + f'return p.{name}();'
            yield 'setScrollbarsOnTop(boolean)', setup + 'return p.getScrollWidth()+p.getScrollHeight();'
            for axis in 'XY':
                yield 'setScrollBarPositions(boolean,boolean)', setup + f'p.setScrollBarPositions(false,false); p.layout(); return a.get{axis}();'
                yield 'layout()', setup + f'p.setScroll{axis}(36.75f); p.updateVisualScroll(); p.layout(); return a.get{axis}();'
    child = 'var a = new Container(); a.prefSize(220,260); ' + BARS
    for mode in ('true,false','false,true','false,false','true,true'):
        setup = child + f'p.setScrollingDisabled({mode}); p.validate(); '
        for dim in ('width', 'height'):
            yield 'setScrollingDisabled(boolean,boolean)', setup + f'var area = a.getCullingArea(); return area == null ? -1 : area.{dim};'
        for prop in ('getWidth()', 'getHeight()'):
            yield 'setScrollingDisabled(boolean,boolean)', setup + f'return a.{prop};'
        for axis in 'XY':
            yield f'isScrollingDisabled{axis}()', setup + f'return p.isScrollingDisabled{axis}();'
            forced = 'var a = new Actor(); ' + BARS + f'p.setForceScroll({mode}); p.validate(); '
            yield f'isForceScroll{axis}()', forced + f'return p.isForceScroll{axis}();'
            yield 'setForceScroll(boolean,boolean)', forced + f'return p.isScroll{axis}();'
    for x, y in [(-1,0), (0,0), (99,79), (100,20), (9,80)]:
        yield 'hit(float,float,boolean)', BASE + f'return p.hit({x},{y},true)==a;'


def offsets():
    for axis, edges in [('X', ('Left','Right')), ('Y', ('Top','Bottom'))]:
        for amount in (-18,0,39,320):
            setup = BASE + f'p.setScroll{axis}({amount}); '
            yield f'setScroll{axis}(float)', setup + f'return p.getScroll{axis}();'
            yield f'getScrollPercent{axis}()', setup + f'return p.getScrollPercent{axis}();'
            for edge in edges:
                yield f'is{edge}Edge()', setup + f'return p.is{edge}Edge();'
        for percent in ('-0.5f','0.4f','1.2f'):
            setup = BASE + f'p.setScrollPercent{axis}({percent}); '
            yield f'setScrollPercent{axis}(float)', setup + f'return p.getScroll{axis}();'
            yield f'getScroll{axis}()', setup + f'return p.getScroll{axis}();'
            yield 'updateVisualScroll()', setup + f'p.updateVisualScroll(); return p.getVisualScroll{axis}();'
            for key in ('getVisualScroll','getVisualScrollPercent'):
                for step in ('', 'p.act(0.04f); ', 'p.updateVisualScroll(); '):
                    yield key+axis+'()', setup + step + f'return p.{key}{axis}();'
        for rect in ('60,48,12,9','145,75,130,110','-46,398,9,2'):
            for extra in ('', ',true,false', ',false,true', ',true,true'):
                signature = 'scrollTo(float,float,float,float' + (',boolean,boolean' if extra else '') + ')'
                yield signature, BASE + f'p.setScrollX(115); p.setScrollY(90); p.scrollTo({rect}{extra}); return p.getScroll{axis}();'


def motion():
    launch = BASE + 'p.setScrollX(91); p.setScrollY(56); p.updateVisualScroll(); '
    for axis in 'XY':
        yield f'setVelocity{axis}(float)', BASE + f'p.setVelocity{axis}(-38.5f); return p.getVelocity{axis}();'
        yield f'getVelocity{axis}()', launch + f'p.fling(1,67,-95); return p.getVelocity{axis}();'
        for setup, sig in [('p.setFlingTime(2); ', 'setFlingTime(float)'), ('', 'fling(float,float,float)'),
                           ('p.setClamp(false); ', 'setClamp(boolean)'), ('p.setOverscroll(false,false); ', 'setOverscroll(boolean,boolean)'),
                           ('p.setupOverscroll(15,9,40); ', 'setupOverscroll(float,float,float)')]:
            for velocity in ('84,-106','5000,-5000'):
                yield sig, launch + setup + f'p.fling(0.75f,{velocity}); p.act(0.125f); return p.getScroll{axis}();'
        for dt in ('0.015625f','0.0625f','0.25f','0.625f'):
            start = launch + f'p.fling(0.5f,650,-400); p.act({dt}); p.act({dt}); '
            for key in ('getVisualScroll','getScroll','getVelocity'):
                yield 'act(float)', start + f'return p.{key}{axis}();'
            yield 'isFlinging()', start + 'return p.isFlinging();'
        for flag in ('true','false'):
            yield 'setSmoothScrolling(boolean)', BASE + f'p.setScroll{axis}(72); p.setSmoothScrolling({flag}); p.act(0.03125f); return p.getVisualScroll{axis}();'
    yield 'getOverscrollDistance()', BASE + 'return p.getOverscrollDistance();'
    yield 'getOverscrollDistance()', BASE + 'p.setupOverscroll(35,4,16); return p.getOverscrollDistance();'


def gestures():
    event = 'var e = new InputEvent(); e.setTouchFocus(false); e.setPointer(0); e.setButton(0); '
    down = event + 'e.setType(Type.touchDown); e.setStageX(8); e.setStageY(7); p.fire(e); '
    bars = ACT + BARS + 'p.validate(); '
    start = bars + 'p.setFadeScrollBars(false); '
    yield 'hit(float,float,boolean)', start + down + 'return p.hit(8,7,true) == p;'
    yield 'getFadeScrollBars()', bars + 'return p.getFadeScrollBars();'
    yield 'setFadeScrollBars(boolean)', start + 'return !p.getFadeScrollBars() && p.needsLayout();'
    yield 'setFlickScroll(boolean)', start + 'p.validate(); p.setFlickScroll(false); return p.needsLayout();'
    yield 'getVariableSizeKnobs()', start + 'return p.getVariableSizeKnobs();'
    for flag in ('true','false'):
        yield 'setScrollBarTouch(boolean)', start + f'p.setScrollBarTouch({flag}); '+down+'return p.isDragging();'
        yield 'setScrollbarsVisible(boolean)', bars + f'p.setScrollbarsVisible({flag}); '+down+'return p.isDragging();'
        yield 'isDragging()', start + down + ('p.cancel(); ' if flag=='false' else '') + 'return p.isDragging();'
        moved = start + f'p.setVariableSizeKnobs({flag}); p.layout(); ' + down + 'e.setType(Type.touchDragged); e.setStageX(24); p.fire(e); '
        yield 'setVariableSizeKnobs(boolean)', moved + 'return p.getScrollX();'
        yield 'isDragging()', moved + 'e.setType(Type.touchUp); p.fire(e); return p.isDragging();'
        yield 'cancel()', moved + 'p.cancel(); return p.isDragging();'
    for delta in ('0.0625f','0.5f'):
        yield 'setupFadeScrollBars(float,float)', bars + f'p.setupFadeScrollBars(0.25f,0.125f); p.setScrollbarsVisible(true); p.act({delta}); ' + down + 'return p.isDragging();'
    for threshold in (3,30):
        drag = BASE + f'p.setFlickScrollTapSquareSize({threshold}); ' + down + 'e.setType(Type.touchDragged); e.setStageX(-4); p.fire(e); '
        yield 'setFlickScrollTapSquareSize(float)', drag + 'return p.getScrollX();'
        yield 'isPanning()', drag + 'return p.isPanning();'
    for axis in 'XY':
        wheel = BASE+event+f'e.setType(Type.scrolled); e.setScrollAmount{axis}(2); p.fire(e); '
        yield f'getScroll{axis}()', wheel + f'return p.getScroll{axis}();'


def fixtures():
    yield from ownership()
    yield from geometry()
    yield from offsets()
    yield from motion()
    yield from gestures()


def cases():
    for i, (signature, _) in enumerate(fixtures()):
        yield PANE, signature, f'scrollCase{i}()'


def helpers(language):
    for i, (_, body) in enumerate(fixtures()):
        if language == 'java':
            if 'setStyle(null)' in body:
                body = 'ScrollPaneStyle[] empty = new ScrollPaneStyle[1]; ' + body.replace('setStyle(null)', 'setStyle(empty[0])')
            yield f'static Object scrollCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            body = body.replace('setStyle(null)', 'setStyle(null as any)')
            yield f'function scrollCase{i}() {{ {body} }}\n'
