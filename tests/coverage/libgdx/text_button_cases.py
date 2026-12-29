"""Compare Scene2D button composition, style changes and selection by caption."""
import button_cases as button
from label_cases import FONT, UI, SKIN, STRING, TEXT, ts

NAMES = ('TextButton', 'ImageTextButton', 'CheckBox')
ART = (FONT+'var off=new BaseDrawable(); off.setMinSize(13,17); off.setName("off"); '
       'var on=new BaseDrawable(); on.setMinSize(7,23); on.setName("on"); ')


def setup(name):
    style=ART+f'var st=new {name}Style(); st.font=font; st.fontColor=Color.BLUE; '
    if name=='CheckBox':
        style+='st.checkboxOff=off; st.checkboxOn=on; '
    if name=='ImageTextButton':
        style+='st.imageUp=off; st.imageChecked=on; '
    return style


def fixtures():
    for name in NAMES:
        owner=UI+name
        style=setup(name)
        start=style+f'var btn=new {name}("AB",st); '
        for expr in ('getWidth()','getHeight()','getLabel().getLabelAlign()', 'getChildren().size',
                     'getLabelCell().getExpandX()', 'getLabel().getStyle().fontColor==Color.BLUE'):
            yield owner,f'<init>({STRING},{owner}${name}Style)',start+'return btn.'+expr+';'
        for suffix,arg in [('', ''), (','+STRING,',"alt"')]:
            base=style+f'var skin=new Skin(); skin.add("default",st); var alt=new {name}Style(st); '
            base+=f'alt.fontColor=Color.RED; skin.add("alt",alt); var btn=new {name}("B",skin{arg}); '
            for expr in ('btn.getSkin()==skin','btn.getStyle()==alt','btn.getLabel().getStyle().fontColor==Color.RED'):
                yield owner,f'<init>({STRING},{SKIN}{suffix})',base+'return '+expr+';'
        yield owner,'getStyle()',start+'return btn.getStyle()==st;'
        sig=f'setStyle({button.STYLE})'
        changed=start+f'var alt=new {name}Style(st); alt.fontColor=Color.GREEN; btn.setChecked(true); btn.setStyle(alt); '
        yield owner,sig,changed+'return btn.getLabel().getStyle().fontColor==Color.GREEN;'
        yield owner,sig,start+'try {btn.setStyle(new ButtonStyle());} catch(Exception e){return e.getMessage();} return "accepted";'
        if name!='TextButton':
            yield owner,sig,changed+'return btn.getImage().getDrawable()==on;'
            yield owner,'getImage()',start+'btn.getImage().setDrawable(on); return btn.getPrefHeight();'
            yield owner,'getImageCell()',start+'return btn.getImageCell().getActor()==btn.getImage();'
            yield owner,'getImageCell()',start+'btn.getImageCell().pad(3); return btn.getPrefWidth();'
        if name=='CheckBox':
            continue
        yield owner,'getLabel()',start+'btn.getLabel().setText("B"); return btn.getText().toString();'
        yield owner,'getLabelCell()',start+'btn.getLabelCell().pad(2); return btn.getPrefWidth();'
        replace=start+'var old=btn.getLabel(); var next=new Label("BA",new LabelStyle(font,Color.GREEN)); btn.setLabel(next); '
        for expr in ('btn.getText().toString()','old.getParent()==null','next.getParent()==btn','btn.getLabelCell().getActor()==next'):
            yield owner,f'setLabel({UI}Label)',replace+'return '+expr+';'
        for edit in ('','btn.setName("caption");'):
            yield owner,'toString()',start+edit+'return btn.toString();'
        yield owner,'getText()',start+'var before=btn.getText(); btn.setText("A"); return before.toString();'
        for value in ('null','""','"ABBA"'):
            for expr in ('getPrefWidth()', 'getText().toString()'):
                sig=STRING if name=='TextButton' else TEXT
                yield owner,f'setText({sig})',start+f'btn.setText({value}); return btn.{expr};'
    group=ART+('var it=new ImageTextButtonStyle(); it.font=font; var cb=new CheckBoxStyle(off,on,font,Color.BLUE); '
               'var tb=new TextButtonStyle(null,null,null,font); var g=new ButtonGroup<Button>(); '
               'g.add(new Button(),new ImageTextButton("A",it),new CheckBox("B",cb),new TextButton("A",tb),new TextButton("B",tb)); ')
    for text in ('"A"','"B"','"missing"','null'):
        yield UI+'ButtonGroup',f'setChecked({STRING})',group+f'try {{g.setChecked({text});}} catch(Exception e){{return e.getMessage();}} return g.getCheckedIndex();'


def type_checks():
    for name in NAMES:
        yield UI+name,'@type',f'caption{name}Type()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'captionCase{i}()'


def helpers(language):
    for name in NAMES:
        base=setup(name)+f'var btn=new {name}("A",st); '
        if language=='java':
            yield f'static Object caption{name}Type() {{ {base} Object wide=btn; Object other=new Button(); if (!(wide instanceof {name}) || other instanceof {name}) return false; var alias=({name})wide; alias.setText("B"); return btn.getText().toString(); }}\n'
        else:
            yield f'function caption{name}Type() {{ {ts(base)} const wide:unknown=btn; if (!ClassReflection.isInstance({name},wide) || ClassReflection.isInstance({name},new Button())) return false; const alias=wide as {name}; alias.setText("B"); return btn.getText().toString(); }}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object captionCase{i}() {{ {body} }}\n'
        else:
            yield f'function captionCase{i}() {{ {ts(body)} }}\n'
