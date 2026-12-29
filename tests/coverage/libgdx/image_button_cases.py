"""Scene2D ImageButton content, sizing and style precedence."""
import button_cases as button
import stage_cases

OWNER = button.SCENE+'ui.ImageButton'
STYLE = OWNER+'$ImageButtonStyle'
SKIN = button.SCENE+'ui.Skin'
ART = (button.ART + 'up.setName("up"); down.setName("down"); checked.setName("checked"); '
       'var st=new ImageButtonStyle(null,null,null,up,down,checked); ')
START = ART + 'var b=new ImageButton(st); '


def fixtures():
    for n in range(1,4):
        args=','.join(('up','down','checked')[:n])
        signature=','.join([button.DRAWABLE]*n)
        for expr in ['b.getImage().getDrawable()==up','b.getStyle().imageDown==down',
                     'b.getStyle().imageChecked==checked','b.getWidth()','b.getHeight()']:
            yield OWNER,f'<init>({signature})',ART+f'var b=new ImageButton({args}); return {expr};'
    for expr in ['b.getWidth()', 'b.getImage().getParent()==b', 'b.getStyle()==st']:
        yield OWNER,f'<init>({STYLE})',START+'return '+expr+';'
    for types, arg in [('', ''), (',java.lang.String',',"alt"')]:
        setup = (ART + 'var s=new Skin(); var other=new ImageButtonStyle(); other.imageUp=down; '
                 's.add("default",st); s.add("alt",other); '+f'var b=new ImageButton(s{arg}); ')
        for expr in ['b.getSkin()==s', 'b.getImage().getDrawable()==down','b.getHeight()']:
            yield OWNER,f'<init>({SKIN}{types})',setup+'return '+expr+';'
    yield OWNER,'getImage()',START+'b.getImage().setDrawable(down); return b.getPrefHeight();'
    yield OWNER,'getImageCell()',START+'return b.getImageCell().getActor()==b.getImage();'
    yield OWNER,'getImageCell()',START+'b.getImageCell().pad(3); return b.getPrefWidth();'
    yield OWNER,'getStyle()',START+'b.getStyle().imageUp=checked; b.setStyle(st); return b.getImage().getDrawable()==checked;'
    for edit in ['', 'b.setName("logo");', 'b.getImage().setDrawable(null);']:
        yield OWNER,'toString()',START+edit+'return b.toString();'
    for edit in ['', 'b.setChecked(true);', 'b.setDisabled(true);', button.PRESS,
                 'b.setChecked(true); '+button.PRESS, 'b.setDisabled(true); '+button.PRESS]:
        setup = START+'st.imageDisabled=down; st.imageCheckedDown=up; '+edit+'b.setStyle(st); '
        yield OWNER,f'setStyle({button.STYLE})',setup+'return b.getImage().toString();'
    yield OWNER,f'setStyle({button.STYLE})',START+'try { b.setStyle(style); } catch (Exception e) { return e.getMessage(); } return "accepted";'
    for checked in ('true','false'):
        for state in ('style.focused=down;', 'style.over=down; b.getClickListener().enter(new InputEvent(),1,1,-1,null);'):
            setup = (stage_cases.START+button.ART+'var b=new Button(style); s.addActor(b); s.setKeyboardFocus(b); '
                     f'b.setChecked({checked}); style.checked=null; '+state+'b.setStyle(style); ')
            yield button.OWNER,f'setStyle({button.STYLE})',setup+'return b.getBackground()==down;'


def type_checks():
    yield OWNER,'@type','imageButtonIdentity()'


def cases():
    yield from type_checks()
    for index,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'imageButtonCase{index}()'


def helpers(language):
    if language=='java':
        yield f'static Object imageButtonIdentity() {{ {START} Object wide=b; Object other=new Button(); if (!(wide instanceof ImageButton) || other instanceof ImageButton) return false; var alias=(ImageButton)wide; alias.setChecked(true); return b.isChecked(); }}\n'
    else:
        yield f'function imageButtonIdentity() {{ {START} const wide:unknown=b; if (!ClassReflection.isInstance(ImageButton,wide) || ClassReflection.isInstance(ImageButton,new Button())) return false; const alias=wide as ImageButton; alias.setChecked(true); return b.isChecked(); }}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object imageButtonCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('catch (Exception e)', 'catch (e)').replace('e.getMessage()', '(e as Error).message')
            yield f'function imageButtonCase{i}() {{ {body} }}\n'
