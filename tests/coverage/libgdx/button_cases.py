"""Compare Scene2D buttons with the upstream listener and layout implementations."""
SCENE = 'com.badlogic.gdx.scenes.scene2d.'
OWNER = SCENE + 'ui.Button'
STYLE = OWNER + '$ButtonStyle'
DRAWABLE = SCENE + 'utils.Drawable'
START = 'var b = new Button(); '
ART = ('var up = new BaseDrawable(); up.setMinSize(9,7); var down = new BaseDrawable(); '
       'down.setMinSize(5,25); var checked = new BaseDrawable(); checked.setMinSize(16,4); '
       'var style = new ButtonStyle(up,down,checked); ')
PRESS = ('var e = new InputEvent(); e.setListenerActor(b); b.setSize(20,20); '
         'var p = b.getClickListener(); p.touchDown(e,2,3,0,0); ')


def fixtures():
    yield '<init>()', START + 'return b.getStyle() == null && b.isTouchable() && !b.isChecked();'
    for sig, args in [(STYLE, 'style'), (SCENE+'Actor,'+STYLE, 'a,style'),
                      (DRAWABLE, 'up'), (DRAWABLE+','+DRAWABLE, 'up,down'),
                      (','.join([DRAWABLE]*3), 'up,down,checked')]:
        run = ART + 'var a = new Actor(); a.setSize(13,19); var b = new Button(' + args + '); '
        for result in ('getWidth()', 'getHeight()', 'getChildren().size'):
            yield f'<init>({sig})', run + f'return b.{result};'
        for method in ['getPrefWidth()', 'getPrefHeight()', 'getMinWidth()', 'getMinHeight()']:
            yield method, run + 'up.setMinSize(27,11); b.invalidate(); return b.' + method + ';'
    for flag in ('true', 'false'):
        prefix = START + f'b.setProgrammaticChangeEvents({flag}); '
        yield 'getProgrammaticChangeEvents()', prefix + 'return b.getProgrammaticChangeEvents();'
        yield 'isDisabled()', START + f'b.setDisabled({flag}); return b.isDisabled();'
        yield 'isChecked()', START + f'b.setChecked({flag}); return b.isChecked();'
        for cancel in ('', 'b.addListener(new CancelChanges()); '):
            for disabled in ('true', 'false'):
                run = prefix + cancel + f'b.setDisabled({disabled}); '
                for method, edit in [('setChecked(boolean)', 'b.setChecked(true); b.setChecked(true);'),
                                     ('toggle()', 'b.toggle();'), ('setProgrammaticChangeEvents(boolean)', 'b.setChecked(true);'),
                                     ('setDisabled(boolean)', PRESS + 'p.touchUp(e,2,3,0,0);'),
                                     ('getClickListener()', PRESS + 'p.touchUp(e,50,60,0,0);')]:
                    yield method, run + edit + ' return b.isChecked();'
        for method in ('isPressed()', 'isOver()'):
            yield method, START + (PRESS if flag == 'true' else '') + 'return b.' + method + ';'
        setup = ART + START + f'b.setChecked({flag}); b.setStyle(style); '
        yield f'setStyle({STYLE})', setup + 'var d=b.getBackground(); return d==null ? -1 : d.getMinWidth();'
        yield 'getStyle()', setup + 'return b.getStyle().checked == checked;'
    yield f'setStyle({STYLE})', START + 'try { b.setStyle(null); } catch (Exception e) { return e.getMessage(); } return "accepted";'


def cases():
    for index, (method, _) in enumerate(fixtures()):
        yield OWNER, method, f'buttonCase{index}()'


def helpers(language):
    for index, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object buttonCase{index}() {{ {body} }}\n'
        else:
            body = body.replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')
            body = body.replace('catch (Exception e)', 'catch (e)').replace('e.getMessage()', '(e as Error).message')
            yield f'function buttonCase{index}() {{ {body} }}\n'
