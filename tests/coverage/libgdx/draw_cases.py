"""Container rendering through one ordered recorder for batch calls and scissors."""
from label_cases import FONT, UI, ts
from nine_patch_cases import BATCH
from texture_cases import ALLOC

S = 'com.badlogic.gdx.scenes.scene2d.'
ACTOR, GROUP, STAGE = (S+name for name in ('Actor', 'Group', 'Stage'))
DRAW = f'draw({BATCH},float)'
VIEW = ('var viewTrace=new ViewTrace(); viewTrace.prepare(); '
        'var batch=trace.batch(new Color()); var s=new Stage(new FitViewport(120,80),batch); viewTrace.log=""; ')
PLAIN = 'var trace=new TextureTrace(); trace.prepare(); var t=new Texture('+ALLOC+'); ' + VIEW
TEXT = FONT + VIEW
LOG = 'return trace.events+viewTrace.log;'
CHILD = 'var a=new Image(drawArt(t,3,5)); a.setBounds(4,7,12,9); a.setColor(0.5f,1,1,0.5f); '
SHAPES = ('', 'g.setPosition(10,6);', 'g.setBounds(9,5,40,30); g.setScale(2,0.5f);',
          'g.setPosition(9,5); g.setRotation(30);', 'g.setPosition(9,5); g.setOrigin(6,3); g.setRotation(90); g.setScale(1,2);')


def groups():
    start = PLAIN + CHILD + 'var g=new Group(); g.addActor(a); s.addActor(g); '
    for shape in SHAPES:
        for transform in ('true', 'false'):
            run = start + shape + f'g.setTransform({transform}); '
            for alpha in ('1', '0.25f'):
                yield GROUP, DRAW, run + f'g.draw(batch,{alpha}); ' + LOG
            yield GROUP, DRAW, run + 'g.draw(batch,1); return g.getX()*1000+a.getX();'
        nested = start + ('var middle=new Group(); middle.setTransform(false); middle.setPosition(3,4); var inner=new Group(); '
                          'var b=new Image(drawArt(t,6,2)); b.setBounds(1,2,6,2); inner.addActor(b); '
                          'inner.setPosition(2,8); middle.addActor(inner); g.addActor(middle); ')
        yield GROUP, DRAW, nested + shape + 'g.draw(batch,1); ' + LOG
        yield STAGE, 'draw()', nested + shape + 's.draw(); ' + LOG
    for edit in ('a.setVisible(false);', 'g.setColor(1,1,1,0.5f);', 'g.setVisible(false);', 's.getRoot().setVisible(false);'):
        yield GROUP, DRAW, start + edit + 'g.draw(batch,1); ' + LOG
        yield STAGE, 'draw()', start + edit + 's.draw(); ' + LOG
    for area in ('0,0,4,7', '0,0,3,40', '16,16,5,5', '17,0,9,9', '0,17,40,5', '5,8,1,1'):
        for transform in ('true', 'false'):
            run = start + f'g.setTransform({transform}); g.setPosition(20,3); g.setCullingArea(new Rectangle({area})); g.draw(batch,1); '
            yield GROUP, DRAW, run + LOG
    yield STAGE, 'draw()', start + 'var cam=(OrthographicCamera)s.getCamera(); cam.zoom=2; cam.position.x=9; s.draw(); ' + LOG


def clipping():
    start = PLAIN + 'var a=new Actor(); a.setBounds(4,7,30,20); s.addActor(a); '
    for args in ('', '5,6,20,10', '5,6,0,10', '5,6,10,-1', '500,400,10,10', '-50,-50,300,300'):
        method = 'clipBegin(float,float,float,float)' if args else 'clipBegin()'
        for before in ('', 'a.setSize(0,9);', 'a.remove();'):
            run = start + before + f'var open=a.clipBegin({args}); if(open) a.clipEnd(); '
            yield ACTOR, method, run + 'return open;'
            yield ACTOR, method, run + 'return viewTrace.log;'
    nested = start + 'a.clipBegin(); var inner=a.clipBegin(10,10,60,60); if(inner) a.clipEnd(); a.clipEnd(); '
    yield ACTOR, 'clipEnd()', nested + 'return viewTrace.log;'
    yield ACTOR, DRAW, start + 'a.draw(batch,1); return trace.events;'
    yield UI+'Widget', DRAW, start + 'var w=new Widget(); w.draw(batch,1); return w.needsLayout();'


def layouts():
    for owner, make in [('WidgetGroup', 'var g=new WidgetGroup(); g.addActor(a); '),
                        ('Table', 'var g=new Table(); g.add(a).pad(1); '),
                        ('Container', 'var g=new Container(); g.setActor(a); ')]:
        start = PLAIN + CHILD + make + 's.addActor(g); g.setBounds(9,8,40,30); '
        for transform in ('true', 'false'):
            for edit in ('', 'g.setColor(1,0.5f,1,0.5f);', 'g.setRotation(90);'):
                run = start + f'g.setTransform({transform}); ' + edit
                yield UI+owner, DRAW, run + 'g.draw(batch,0.5f); ' + LOG
                yield UI+owner, DRAW, run + 'g.draw(batch,1); return g.needsLayout();'
                if owner == 'WidgetGroup':
                    continue
                run += 'g.setBackground(drawArt(t,8,8)); '
                yield UI+owner, DRAW, run + 'g.draw(batch,0.5f); ' + LOG
                clip = run + 'g.pad(3,4,5,6); g.setClip(true); '
                yield UI+owner, DRAW, clip + 'g.draw(batch,1); ' + LOG
                yield UI+owner, DRAW, clip + 'g.setSize(9,30); g.draw(batch,1); ' + LOG
                yield UI+owner, DRAW, clip + 'g.remove(); g.draw(batch,1); ' + LOG


def buttons():
    names = ('up', 'down', 'over', 'checked', 'disabled')
    art = ' '.join(f'style.{name}=drawArt(t,{i+2},9);' for i, name in enumerate(names))
    offsets = ('style.pressedOffsetX=1; style.pressedOffsetY=-2; style.unpressedOffsetX=3; style.unpressedOffsetY=4; '
               'style.checkedOffsetX=5; style.checkedOffsetY=6; ')
    images = ('style.imageUp=drawArt(t,9,3); style.imageDown=drawArt(t,10,3); style.imageChecked=drawArt(t,11,3); '
              'style.imageDisabled=drawArt(t,12,3); ')
    colors = ('style.fontColor=Color.RED; style.downFontColor=Color.GREEN; style.checkedFontColor=Color.BLUE; '
              'style.overFontColor=Color.CYAN; style.disabledFontColor=Color.GRAY; ')
    checks = ('style.checkboxOff=drawArt(t,13,4); style.checkboxOn=drawArt(t,14,4); style.checkboxOver=drawArt(t,15,4); '
              'style.checkboxOnOver=drawArt(t,16,4); ')
    disabled = 'style.checkboxOnDisabled=drawArt(t,17,4); style.checkboxOffDisabled=drawArt(t,18,4); '
    kinds = [('Button', PLAIN + CHILD, '', 'var w=new Button(style); w.add(a); '),
             ('ImageButton', PLAIN, images, 'var w=new ImageButton(style); '),
             ('TextButton', TEXT, 'style.font=font; '+colors, 'var w=new TextButton("AB",style); '),
             ('ImageTextButton', TEXT, 'style.font=font; '+colors+images, 'var w=new ImageTextButton("AB",style); '),
             ('CheckBox', TEXT, 'style.font=font; '+colors+checks, 'var w=new CheckBox("AB",style); '),
             ('CheckBox', TEXT, 'style.font=font; '+checks+disabled, 'var w=new CheckBox("AB",style); ')]
    touch = 'var p=w.getClickListener(); var e=new InputEvent(); e.setListenerActor(w); '
    enter = touch + 'p.enter(e,2,3,-1,null); '
    states = ['', 'w.setChecked(true);', 'w.setDisabled(true);', 'w.setChecked(true); w.setDisabled(true);',
              touch + 'p.touchDown(e,2,3,0,0);', 'w.setChecked(true);' + touch + 'p.touchDown(e,2,3,0,0);',
              enter, enter + 'w.setChecked(true);', touch + 'p.touchDown(e,2,3,0,0); w.setDisabled(true);']
    for owner, prefix, fields, make in kinds:
        start = prefix + f'var style=new {owner}Style(); ' + art + fields + make + 'w.setBounds(5,6,50,30); s.addActor(w); '
        for state in states:
            for offset in ('', offsets):
                yield UI+owner, DRAW, start + offset + state + 'w.draw(batch,0.5f); ' + LOG
            if 'font' in fields:
                yield UI+owner, DRAW, start + state + 'w.draw(batch,1); return w.getLabel().getStyle().fontColor==null ? "none" : w.getLabel().getStyle().fontColor.toString();'
        yield UI+owner, DRAW, start + offsets + 'w.draw(batch,1); w.draw(batch,1); return w.getChildren().get(0).getX();'


def bars():
    parts = ('knob', 'knobBefore', 'knobAfter', 'disabledBackground', 'disabledKnob', 'disabledKnobBefore', 'disabledKnobAfter')
    for vertical in ('true', 'false'):
        for owner in ('ProgressBar', 'Slider'):
            base = PLAIN + (f'var style=new {owner}Style(); var bg=drawArt(t,3,3); bg.setPadding(1,2,3,4); style.background=bg; '
                            'style.knob=drawArt(t,7,5); ')
            full = base + ' '.join(f'style.{part}=drawArt(t,{i+4},{7-i%4});' for i, part in enumerate(parts))
            finish = f'var p=new {owner}(0,10,1,{vertical},style); p.setBounds(4.5f,7.25f,61.5f,43); s.addActor(p); '
            for style in (base, full, base+'style.background=null; ', full+'style.knob=null; '):
                for value in ('0', '4', '10'):
                    run = style + finish + f'p.setValue({value}); '
                    sound = 'p.setRound(false); '
                    for prep in ('', sound, 'p.setDisabled(true); '):
                        method = 'setRound(boolean)' if prep == sound and owner == 'ProgressBar' else DRAW
                        name = 'ProgressBar' if owner == 'Slider' else owner
                        yield UI+name, method, run + prep + 'p.draw(batch,0.5f); ' + LOG
            if owner == 'Slider':
                extra = ('style.knobOver=drawArt(t,12,5); style.knobDown=drawArt(t,13,5); style.knobBeforeOver=drawArt(t,14,5); '
                         'style.knobAfterDown=drawArt(t,15,5); style.backgroundOver=drawArt(t,16,5); ')
                over = 'var e=new InputEvent(); e.setType(Type.enter); e.setPointer(-1); e.setStageX(20); e.setStageY(20); p.fire(e); '
                down = 'var f=new InputEvent(); f.setType(Type.touchDown); f.setStageX(30); f.setStageY(30); p.fire(f); '
                for act in (over, down, over+down):
                    yield UI+'ProgressBar', DRAW, full + extra + finish + 'var keys=new KeyTrace(); ' + act + 'p.draw(batch,1); keys.close(); ' + LOG


def panes():
    start = PLAIN + CHILD + 'var b=new Image(drawArt(t,6,2)); var style=new SplitPaneStyle(drawArt(t,5,5)); '
    for vertical in ('true', 'false'):
        for args in ('a,b', 'a,null', 'null,b'):
            run = start + f'var p=new SplitPane({args},{vertical},style); p.setBounds(6,4,60,50); s.addActor(p); '
            for edit in ('', 'p.setColor(1,1,1,0.5f); p.setRotation(90);', 'b.setVisible(false);', 'p.remove();',
                         'p.setMinSplitAmount(0); p.setSplitAmount(0);', 'p.setPosition(900,900);'):
                yield UI+'SplitPane', DRAW, run + edit + 'p.draw(batch,0.5f); ' + LOG


def scrolls():
    bars = ('var style=new ScrollPaneStyle(); style.background=drawArt(t,3,3); style.corner=drawArt(t,4,4); '
            'style.hScroll=drawArt(t,5,6); style.hScrollKnob=drawArt(t,7,4); style.vScroll=drawArt(t,8,3); style.vScrollKnob=drawArt(t,9,5); ')
    owner = UI+'ScrollPane'
    for size in ('200,150', '20,150', '200,20', '20,10'):
        content = PLAIN + f'var a=new Image(drawArt(t,{size})); '.replace(size, '10,8') + f'var box=new Container(); box.setActor(a); box.size({size}); '
        for style in (bars, bars+'style.corner=null; style.vScroll=null; ', 'var style=new ScrollPaneStyle(); '):
            run = content + style + 'var p=new ScrollPane(box,style); p.setBounds(5,6,70,50); s.addActor(p); '
            for edit in ('', 'p.setFadeScrollBars(false);', 'p.setScrollbarsVisible(true); p.act(0.5f); p.act(0.75f);',
                         'p.setFadeScrollBars(false); p.validate(); p.setScrollX(30); p.setScrollY(20); p.updateVisualScroll();',
                         'p.setFadeScrollBars(false); p.setScrollBarPositions(false,false); p.setScrollbarsOnTop(true);'):
                yield owner, DRAW, run + edit + 'p.draw(batch,0.5f); ' + LOG
    run = content + bars + 'var p=new ScrollPane(box,style); p.setBounds(5,6,70,50); s.addActor(p); '
    for edit in ('p.setActor(null);', 'p.setSize(0,0);', 'p.remove();'):
        yield owner, DRAW, run + edit + 'p.draw(batch,1); ' + LOG
    changed = content.replace('20,10', '200,150') + bars + ('var p=new ScrollPane(box,style); p.setBounds(5,6,70,50); s.addActor(p); p.setFadeScrollBars(false); '
              'p.validate(); p.setStyle(new ScrollPaneStyle()); p.validate(); p.setStyle(style); p.draw(batch,1); ')
    yield owner, DRAW, changed + LOG


def popups():
    owner = UI+'SelectBox$SelectBoxScrollPane'
    start = TEXT + ('var scroll=new ScrollPaneStyle(); scroll.background=drawArt(t,3,3); '
                    'var items=new ListStyle(font,Color.RED,Color.BLUE,drawArt(t,4,4)); '
                    'var style=new SelectBoxStyle(font,Color.RED,drawArt(t,5,5),scroll,items); var box=new SelectBox<String>(style); '
                    'box.setItems("A","BA","AB"); box.setBounds(9,40,40,12); s.addActor(box); box.showScrollPane(); '
                    'var pane=box.getScrollPane(); pane.act(1); ')
    for edit in ('', 'box.moveBy(4,0);', 's.getRoot().moveBy(0,3);'):
        yield owner, DRAW, start + edit + 'pane.draw(batch,1); ' + LOG
        yield owner, DRAW, start + edit + 'pane.draw(batch,1); return pane.isTouchable();'


def fixtures():
    for part in (groups, clipping, layouts, buttons, bars, panes, scrolls, popups):
        yield from part()


def type_checks():
    return ()


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'sceneDrawCase{i}()'


def convert(body):
    return (ts(body).replace('new SelectBox<String>', 'new SelectBox<string>')
            .replace('(OrthographicCamera)s.getCamera()', 's.getCamera() as OrthographicCamera'))


def helpers(language):
    if language == 'java':
        yield ('static TextureRegionDrawable drawArt(Texture t,int w,int h) { '
               'return new TextureRegionDrawable(new TextureRegion(t,0,0,w,h)); }\n')
    else:
        yield ('function drawArt(t:Texture,w:number,h:number) { '
               'return new TextureRegionDrawable(new TextureRegion(t,0,0,w,h)); }\n')
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object sceneDrawCase{i}() {{ {body} }}\n'
        else:
            yield f'function sceneDrawCase{i}() {{ {convert(body)} }}\n'
