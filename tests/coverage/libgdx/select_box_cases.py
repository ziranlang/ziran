"""Compare SelectBox and popup state through real Stage and ScrollPane APIs."""
from list_cases import ART, UI, SKIN, STRING, bitmap, convert
from stage_cases import STAGE

OWNER=UI+'SelectBox'
STYLE=OWNER+'$SelectBoxStyle'
PANE=OWNER+'$SelectBoxScrollPane'
SETUP=ART+('var scroll=new ScrollPaneStyle(); var bar=new BaseDrawable(); bar.setMinSize(5,6); scroll.vScroll=bar; '
           'var style=new SelectBoxStyle(font,Color.RED,bg,scroll,st); ')
BASE=SETUP+'var box=new SelectBox<String>(style); '
START=BASE+'box.setItems("A","BABA","BA"); box.pack(); '
STAGED=START+('var viewTrace=new ViewTrace(); viewTrace.prepare(); var batch=trace.batch(new Color()); '
              'var stage=new Stage(new FitViewport(120,80),batch); var prev=new Actor(); stage.addActor(prev); '
              'stage.setScrollFocus(prev); stage.addActor(box); var pane=box.getScrollPane(); ')
OPEN=STAGED+'box.setPosition(5,55); box.showScrollPane(); '


def fixtures():
    for expr in ('getWidth()','getHeight()','getSelection().getRequired()','getList().isTouchable()','getScrollPane().isScrollingDisabledX()'):
        yield OWNER,f'<init>({STYLE})',BASE+'return box.'+expr+';'
    for suffix,arg in [('', ''), (','+STRING,',"alt"')]:
        base=SETUP+'var skin=new Skin(); skin.add("default",style); var alt=new SelectBoxStyle(style); alt.background=null; skin.add("alt",alt); '
        yield OWNER,f'<init>({SKIN}{suffix})',base+f'var box=new SelectBox<String>(skin{arg}); return box.getHeight();'
    for method,expr in [('getStyle','==style'),('getList','==box.getScrollPane().getActor()'),('getScrollPane','.getSelectBox()==box'),('getSelection','.getRequired()'),('getItems','.size'),('getSelected',''),('getSelectedIndex',''),('getMaxListCount',''),('getSelectedPrefWidth',''),('isDisabled',''),('isOver','')]:
        yield OWNER,method+'()',START+f'return box.{method}(){expr};'
    for expr in ('box.getList().getStyle()==alt.listStyle','box.getScrollPane().getStyle()==alt.scrollStyle','box.getPrefWidth()'):
        yield OWNER,f'setStyle({STYLE})',START+'var alt=new SelectBoxStyle(style); alt.scrollStyle=new ScrollPaneStyle(); box.setStyle(alt); return '+expr+';'
    yield OWNER,f'setStyle({STYLE})',START+'try {box.setStyle(null);} catch(Exception e){return e.getMessage();} return "accepted";'
    for args in ('','"BB"','"BB","A"','"A","BA"'):
        for expr in ('getItems().size','getSelectedIndex()','getList().getItems().size','getPrefWidth()'):
            yield OWNER,'setItems(java.lang.Object[])',START+f'box.setSelectedIndex(1); box.setItems({args}); return box.{expr};'
    array=START+'var src=new Array<String>(); src.add("BA"); src.add("A"); box.setItems(src); src.clear(); '
    for expr in ('getSelectedIndex()','getItems().size','getSelected()'):
        yield OWNER,'setItems(com.badlogic.gdx.utils.Array)',array+'return box.'+expr+';'
        yield OWNER,'clearItems()',START+'box.clearItems(); return box.'+expr+';'
    for item in ('"BA"','"B"','null'):
        yield OWNER,'setSelected(java.lang.Object)',START+f'box.setSelectedIndex(1); box.setSelected({item}); return box.getSelectedIndex();'
    for i in range(3):
        yield OWNER,'setSelectedIndex(int)',START+f'box.setSelectedIndex({i}); return box.getSelected();'
        for flag in ('true','false'):
            run=START+f'box.setSelectedPrefWidth({flag}); box.invalidate(); box.validate(); box.setSelectedIndex({i}); '
            for method in ('getPrefWidth()', 'getPrefHeight()', 'getMaxSelectedPrefWidth()'):
                yield OWNER,method,run+'return box.'+method+';'
            yield OWNER,'setSelectedPrefWidth(boolean)',run+'return box.needsLayout();'
            yield OWNER,'layout()',run+'bg.setMinSize(80,35); box.layout(); return box.getPrefWidth();'
    for value in ('true','false'):
        yield OWNER,'setScrollingDisabled(boolean)',START+f'box.setScrollingDisabled({value}); return box.getPrefWidth();'
        yield OWNER,'setDisabled(boolean)',START+f'box.setDisabled({value}); return box.getClickListener().touchDown(new InputEvent(),2,2,0,0);'
    enter='box.getClickListener().enter(new InputEvent(),1,1,-1,null); '
    yield OWNER,'getClickListener()',START+enter+'return box.isOver();'
    for edit in ('',enter,'box.setDisabled(true); '):
        for align in (1,8,16):
            run=START+'style.disabledFontColor=Color.GREEN; style.overFontColor=Color.BLUE; box.setBounds(3,6,44,27); '+edit+f'box.setAlignment({align}); var batch=trace.batch(new Color()); box.draw(batch,0.5f); '
            yield OWNER,'setAlignment(int)',run+'return trace.vertices[0];'
            for expr in ('trace.vertices[1]','trace.vertices[2]','font.getColor().toString()'):
                yield OWNER,f'draw({bitmap.BATCH},float)',run+'return '+expr+';'
    for x,y,limit in [(3,4,0),(104,61,2),(1,36,1)]:
        run=STAGED+f'box.setPosition({x},{y}); box.setMaxListCount({limit}); '
        yield OWNER,'setMaxListCount(int)',run+'box.showScrollPane(); return pane.getHeight();'
        for expr in ('pane.getX()','pane.getY()','pane.getWidth()','pane.getHeight()','stage.getScrollFocus()==pane','pane.getList().isTouchable()'):
            yield PANE,f'show({STAGE})',run+'pane.show(stage); return '+expr+';'
    for name in ('showList','showScrollPane'):
        yield OWNER,name+'()',STAGED+f'box.{name}(); return pane.hasParent();'
        yield OWNER,name+'()',STAGED+f'box.clearItems(); box.{name}(); return pane.hasParent();'
    for owner,method,call in [(OWNER,'hideList','box.hideList()'),(OWNER,'hideScrollPane','box.hideScrollPane()'),(PANE,'hide','pane.hide()')]:
        for expr in ('stage.getScrollFocus()==prev','pane.getList().isTouchable()','pane.hasActions()','pane.hasParent()'):
            yield owner,method+'()',OPEN+call+'; return '+expr+';'
    for edit in ('box.setDisabled(true);','box.remove();','stage.keyDown(111);'):
        yield OWNER,'showScrollPane()',OPEN+edit+'return stage.getScrollFocus()==prev;'
    for edit in ('pane.act(0.15f);','pane.act(0.3f);','pane.hide(); pane.act(0.16f); pane.act(0.1f);'):
        for expr in ('pane.hasParent()','pane.getColor().a'):
            yield PANE,'act(float)',OPEN+edit+'return '+expr+';'
    yield PANE,f'<init>({OWNER})',START+'var other=new SelectBoxScrollPane<String>(box); return other.getList().getItems().size;'
    yield PANE,'getSelectBox()',START+'return box.getScrollPane().getSelectBox()==box;'
    yield PANE,'getList()',START+'return box.getScrollPane().getList()==box.getList();'


def type_checks():
    yield OWNER,'@type','selectBoxType()'
    yield PANE,'@type','selectPaneType()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'selectBoxCase{i}()'


def helpers(language):
    for name,obj,fn in [('SelectBox','box','selectBoxType'),('SelectBoxScrollPane','box.getScrollPane()','selectPaneType')]:
        if language=='java':
            yield f'static Object {fn}() {{ {START} Object wide={obj}; Object other=new Actor(); if (!(wide instanceof {name}) || other instanceof {name}) return false; var alias=({name}<String>)wide; alias.setName("changed"); return {obj}.getName(); }}\n'
        else:
            yield f'function {fn}() {{ {convert(START)} const wide:unknown={obj}; if (!ClassReflection.isInstance({name},wide) || ClassReflection.isInstance({name},new Actor())) return false; const alias=wide as {name}<string>; alias.setName("changed"); return {obj}.getName(); }}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object selectBoxCase{i}() {{ {body} }}\n'
        else:
            yield f'function selectBoxCase{i}() {{ {convert(body)} }}\n'
