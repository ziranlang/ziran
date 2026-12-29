"""List metrics, selection, hit testing, real listener input and glyph draws."""
from label_cases import FONT, UI, SKIN, STRING, ts, bitmap
from slider_cases import send
from array_selection_cases import OWNER as SELECTION

OWNER=UI+'List'
STYLE=OWNER+'$ListStyle'
RECT='com.badlogic.gdx.math.Rectangle'
ART=FONT+('var sel=new BaseDrawable(); sel.setPadding(2); var bg=new BaseDrawable(); bg.setPadding(3); '
          'var st=new ListStyle(font,Color.RED,Color.BLUE,sel); ')
BASE=ART+'var p=new List<String>(st); '
START=BASE+'p.setItems("A","BB","BA"); p.pack(); '


def fixtures():
    for expr in ('getWidth()','getHeight()','getSelection().getRequired()','getSelectedIndex()','getAlignment()'):
        yield f'<init>({STYLE})',BASE+'return p.'+expr+';'
    for suffix,arg in [('', ''), (','+STRING,',"alt"')]:
        setup=ART+'var skin=new Skin(); skin.add("default",st); var alt=new ListStyle(st); alt.background=bg; skin.add("alt",alt); '
        yield f'<init>({SKIN}{suffix})',setup+f'var p=new List<String>(skin{arg}); return p.getHeight();'
    yield 'getStyle()',START+'return p.getStyle()==st;'
    yield f'setStyle({STYLE})',START+'try {p.setStyle(null);} catch(Exception e){return e.getMessage();} return "accepted";'
    for edit in ('', 'st.background=bg; ', 'bg.setMinSize(99,77); st.background=bg; '):
        base=START+edit+'p.setStyle(st); '
        for method in ('getPrefHeight()', 'getPrefWidth()', 'getItemHeight()'):
            yield method,base+'p.validate(); return p.'+method+';'
        yield f'setStyle({STYLE})',base+'return p.needsLayout();'
        yield 'layout()',base+'sel.setPadding(4); p.layout(); return p.getItemHeight();'
        for y in (-2,0,3,14,15,29,30,42,45,48,58,70):
            for name in ('getItemIndexAt','getItemAt'):
                yield name+'(float)',base+f'p.pack(); return p.{name}({y});'
    for i in (-2,-1,0,1,2,3):
        yield 'setSelectedIndex(int)',START+f'try {{p.setSelectedIndex({i});}} catch(Exception e){{return e.getMessage();}} return p.getSelected();'
    for required in ('true','false'):
        for item in ('"BA"','"B"','null'):
            yield 'setSelected(java.lang.Object)',START+f'p.setSelectedIndex(1); p.getSelection().setRequired({required}); p.setSelected({item}); return p.getSelectedIndex();'
    yield 'getSelected()',START+'p.getSelection().set("BA"); return p.getSelected();'
    yield 'getSelectedIndex()',START+'p.setSelectedIndex(-1); return p.getSelectedIndex();'
    yield 'getSelection()',START+'p.getSelection().clear(); return p.getSelected();'
    yield f'setSelection({SELECTION})',START+'var other=new ArraySelection<String>(p.getItems()); other.set("BB"); p.setSelection(other); return p.getSelected();'
    yield 'getItems()',START+'p.getItems().add("AA"); p.setItems(p.getItems()); return p.getPrefHeight();'
    for args in ('','"BB"','"BB","A"','"A","BA"'):
        for expr in ('getItems().size','getSelectedIndex()','getPrefWidth()'):
            yield 'setItems(java.lang.Object[])',START+f'p.setSelectedIndex(1); p.setItems({args}); return p.{expr};'
    array=START+'var src=new Array<String>(); src.add("BA"); src.add("A"); p.setItems(src); src.clear(); '
    for expr in ('getSelectedIndex()','getItems().size','getSelected()'):
        yield 'setItems(com.badlogic.gdx.utils.Array)',array+'return p.'+expr+';'
    for expr in ('getItems().size','getSelectedIndex()','getPrefHeight()'):
        yield 'clearItems()',START+'p.clearItems(); return p.'+expr+';'
    yield 'getAlignment()',START+'return p.getAlignment();'
    yield 'setAlignment(int)',START+'p.setAlignment(16); return p.getAlignment();'
    yield 'toString(java.lang.Object)',START+'return p.toString("AB");'
    yield 'getCullingArea()',START+'return p.getCullingArea()==null;'
    yield f'setCullingArea({RECT})',START+'var area=new Rectangle(1,2,3,4); p.setCullingArea(area); return p.getCullingArea()==area;'
    for key in (3,123,19,20,111,77):
        for expr in ('handled','p.getSelectedIndex()'):
            yield 'getKeyListener()',START+f'var handled=p.getKeyListener().keyDown(new InputEvent(),{key}); return {expr};'
    for flag in ('true','false'):
        for chars in ('b','ba','X'):
            keys=''.join(f"p.getKeyListener().keyTyped(new InputEvent(),'{c}'); " for c in chars)
            yield 'setTypeToSelect(boolean)',START+f'p.setTypeToSelect({flag}); '+keys+'return p.getSelectedIndex();'
    for kind,getter,end,pointer in [('touchDown','getPressedItem','touchUp',0),('mouseMoved','getOverItem','exit',-1),('touchDragged','getOverItem','exit',-1)]:
        for y in (5,23,41):
            for finish in ('',send(end,1,y,pointer=pointer,name='f')):
                yield getter+'()',START+send(kind,1,y,pointer=pointer)+finish+f'return p.{getter}();'
    for edit in ('','p.setCullingArea(new Rectangle(0,32,30,10));','st.background=bg; p.setAlignment(16); p.setWidth(40);'):
        run=START+edit+'var batch=trace.batch(new Color()); p.draw(batch,0.5f); '
        for expr in ('trace.count','trace.vertices[0]','trace.vertices[1]','trace.vertices[2]','font.getColor().toString()'):
            yield f'draw({bitmap.BATCH},float)',run+'return '+expr+';'


def type_checks():
    yield OWNER,'@type','sceneListType()'


def cases():
    yield from type_checks()
    for i,(method,_) in enumerate(fixtures()):
        yield OWNER,method,f'sceneListCase{i}()'


def convert(body):
    return ts(body).replace('new Array<','new GdxArray<').replace('<String>','<string>')


def helpers(language):
    if language=='java':
        yield f'static Object sceneListType() {{ {START} Object wide=p; Object other=new Button(); if (!(wide instanceof List) || other instanceof List) return false; var alias=(List<String>)wide; alias.setSelectedIndex(2); return p.getSelected(); }}\n'
    else:
        yield f'function sceneListType() {{ {convert(START)} const wide:unknown=p; if (!ClassReflection.isInstance(List,wide) || ClassReflection.isInstance(List,new Button())) return false; const alias=wide as List<string>; alias.setSelectedIndex(2); return p.getSelected(); }}\n'
    for i,(_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object sceneListCase{i}() {{ {body} }}\n'
        else:
            yield f'function sceneListCase{i}() {{ {convert(body)} }}\n'
