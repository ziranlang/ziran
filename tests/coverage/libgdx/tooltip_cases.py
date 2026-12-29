"""Scene2D tooltips: placement, delays, managers and styles on a running application."""
from label_cases import UI, ts as convert
from draw_cases import TEXT

S = 'com.badlogic.gdx.scenes.scene2d.'
TIP, MANAGER, TEXTTIP = UI+'Tooltip', UI+'TooltipManager', UI+'TextTooltip'
STYLE, SKIN, ACTOR, EVENT = UI+'TextTooltip$TextTooltipStyle', UI+'Skin', S+'Actor', S+'InputEvent'
IMPORTS = [(TIP, 'scene.c'), (MANAGER, 'scene.c'), (TEXTTIP, 'scene.c')]
HOST = TEXT + 'var host=new AppTrace(); host.begin(); var manager=new TooltipManager(); '
OWNER = 'var owner=new Actor(); owner.setBounds(20,30,40,20); s.addActor(owner); '
START = HOST + OWNER + 'var tip=new Tooltip(new Image(drawArt(t,30,14)),manager); var box=tip.getContainer(); owner.addListener(tip); '
BOX = ('Math.round(box.getX()*10)+","+Math.round(box.getY()*10)+","+Math.round(box.getWidth()*10)+","+Math.round(box.getHeight()*10)+","+'
       'Math.round(box.getOriginX()*10)+","+Math.round(box.getOriginY()*10)+","+box.hasParent()+","+box.getActions().size+","+Math.round(box.getScaleX()*100)+","+Math.round(box.getColor().a*100)')


def ts(body):
    return convert(body).replace('for(int ', 'for(let ')


def event(kind, name='e', x=30, y=40, pointer=-1, related='', owner='owner'):
    more = f'{name}.setRelatedActor({related}); ' if related else ''
    return (f'var {name}=new InputEvent(); {name}.setType(Type.{kind}); {name}.setTouchFocus(false); {name}.setStageX({x}); {name}.setStageY({y}); '
            f'{name}.setPointer({pointer}); {more}{owner}.fire({name}); ')


def done(expr):
    return f'var answer=""+({expr}); host.end(); return answer;'


def managers():
    for field, value in (('initialTime', '0.5f'), ('subsequentTime', '0.25f'), ('resetTime', '3'), ('maxWidth', '50'), ('offsetX', '4'), ('offsetY', '6'), ('edgeDistance', '2')):
        yield MANAGER, field, HOST + f'var first=manager.{field}; manager.{field}={value}; ' + done((f'(first>2000000000)+"/"+Math.round(manager.{field}*100)') if field == 'maxWidth' else f'Math.round(first*100)+"/"+Math.round(manager.{field}*100)')
    for field in ('enabled', 'animations'):
        yield MANAGER, field, HOST + f'var first=manager.{field}; manager.{field}=false; ' + done(f'first+"/"+manager.{field}')
    yield MANAGER, '<init>()', HOST + done('manager!=TooltipManager.getInstance()')
    yield MANAGER, 'getInstance()', HOST + done('TooltipManager.getInstance()==TooltipManager.getInstance()')
    yield MANAGER, 'instant()', START + event('enter') + 'manager.instant(); ' + done(BOX)
    yield MANAGER, 'instant()', START + 'manager.instant(); ' + event('enter') + done(BOX)
    yield MANAGER, f'enter({TIP})', START + 'manager.instant(); manager.enter(tip); ' + done(BOX)
    yield MANAGER, f'touchDown({TIP})', START + 'manager.instant(); ' + event('enter') + 'manager.touchDown(tip); ' + done(BOX)
    yield MANAGER, f'hide({TIP})', START + 'manager.instant(); ' + event('enter') + 'manager.hide(tip); ' + done(BOX)
    yield MANAGER, f'hide({TIP})', START + 'manager.hide(tip); ' + done(BOX)
    for enabled in ('true', 'false'):
        yield MANAGER, 'enabled', START + f'manager.instant(); manager.enabled={enabled}; ' + event('enter') + done(BOX)
        yield TIP, 'setAlways(boolean)', START + f'manager.instant(); manager.enabled=false; tip.setAlways({enabled}); ' + event('enter') + done(BOX)
        yield TIP, 'setInstant(boolean)', START + f'tip.setInstant({enabled}); ' + event('enter') + done(BOX)
        for step in ('0.05f', '0.12f', '0.2f', '0.6f'):
            yield MANAGER, 'animations', START + f'manager.animations={enabled}; tip.setInstant(true); ' + event('enter') + f's.act({step}); ' + done(BOX)
    others = 'var last=owner; for(int i=0;i<3;i++) { var other=new Tooltip(new Image(drawArt(t,9,9)),manager); other.setInstant(true); last=new Actor(); s.addActor(last); last.addListener(other); var entered=new InputEvent(); entered.setType(Type.enter); entered.setPointer(-1); last.fire(entered); } '
    yield MANAGER, 'hideAll()', START + others + 'manager.hideAll(); var log=""; var kids=s.getActors(); for(int i=0;i<kids.size;i++) log+=kids.get(i).getActions().size; ' + done('log')
    yield MANAGER, 'hideAll()', START + 'manager.instant(); ' + event('enter') + 'manager.hideAll(); ' + done(BOX)


def tooltips():
    yield TIP, f'<init>({ACTOR})', HOST + 'var art=new Actor(); var tip=new Tooltip(art); ' + done('(tip.getActor()==art)+","+(tip.getManager()==TooltipManager.getInstance())+","+tip.getContainer().getTouchable()')
    yield TIP, f'<init>({ACTOR},{MANAGER})', HOST + 'var tip=new Tooltip(null,manager); ' + done('(tip.getActor()==null)+","+(tip.getManager()==manager)')
    yield TIP, 'getManager()', START + done('tip.getManager()==manager')
    yield TIP, 'getContainer()', START + done('box.getChildren().size')
    yield TIP, 'getActor()', START + done('tip.getActor()==box.getActor()')
    yield TIP, f'setActor({ACTOR})', START + 'var next=new Image(drawArt(t,3,3)); tip.setActor(next); ' + done('(tip.getActor()==next)+","+box.getChildren().size')
    moved = f'mouseMoved({EVENT},float,float)'
    # Every edge of the 120 by 80 stage changes the placement.
    for x, y in ((30, 40), (22, 31), (59, 49), (58, 32)):
        yield TIP, moved, START + event('mouseMoved', x=x, y=y) + done('e.isHandled()+"/"+' + BOX)
        for place in ('owner.setPosition(-10,-6); ', 'owner.setPosition(85,65); ', 'owner.setPosition(5,2); manager.offsetX=-30; ', 'manager.edgeDistance=20; ', 'manager.maxWidth=12; ', 'owner.setScale(2,1.5f); '):
            yield TIP, moved, START + place + event('mouseMoved', x=x, y=y) + done('e.isHandled()+"/"+' + BOX)
            yield TIP, f'enter({EVENT},float,float,int,{ACTOR})', START + place + 'manager.instant(); ' + event('enter', x=x, y=y) + done(BOX)
    yield TIP, moved, START + 'manager.instant(); ' + event('enter') + event('mouseMoved', 'f', 50, 44) + done('f.isHandled()+"/"+' + BOX)
    enter, leave = f'enter({EVENT},float,float,int,{ACTOR})', f'exit({EVENT},float,float,int,{ACTOR})'
    group = HOST + 'var owner=new Group(); owner.setBounds(20,30,40,20); s.addActor(owner); var child=new Actor(); owner.addActor(child); var far=new Actor(); s.addActor(far); var tip=new Tooltip(new Image(drawArt(t,30,14)),manager); var box=tip.getContainer(); owner.addListener(tip); manager.instant(); '
    for related in ('', 'child', 'far', 'owner'):
        for pointer in (-1, 0):
            yield TIP, enter, group + event('enter', pointer=pointer, related=related) + done(BOX)
        yield TIP, leave, group + event('enter') + event('exit', 'f', related=related) + done(BOX)
    yield TIP, leave, START + 'manager.instant(); ' + event('enter') + event('exit', 'f') + 's.act(0.1f); s.act(0.15f); s.act(0.1f); ' + done(BOX)
    yield TIP, 'setTouchIndependent(boolean)', START + 'manager.instant(); tip.setTouchIndependent(true); ' + event('enter') + done(BOX)
    down = f'touchDown({EVENT},float,float,int,int)'
    for setup in ('', 'tip.setInstant(true); '):
        yield TIP, down, START + 'manager.instant(); ' + setup + event('enter') + 'var front=new Actor(); s.addActor(front); ' + event('touchDown', 'f', pointer=0) + done('f.isHandled()+"/"+box.getZIndex()+"/"+' + BOX)
    yield TIP, 'hide()', START + 'manager.instant(); ' + event('enter') + 'tip.hide(); ' + done(BOX)
    yield TIP, 'hide()', START + 'tip.hide(); ' + done(BOX)
    yield TIP, 'getContainer()', START + 'manager.instant(); ' + event('enter') + 'owner.remove(); s.act(0.1f); ' + done('box.hasParent()')


def texts():
    base = HOST + 'var look=new LabelStyle(font,Color.RED); var style=new TextTooltipStyle(look,drawArt(t,5,5)); var skin=new Skin(); skin.add("default",style); skin.add("alt",new TextTooltipStyle(new LabelStyle(font,Color.BLUE),null)); '
    show = done('tip.getActor().getText().toString()+","+tip.getActor().getStyle().fontColor.toString()+","+Math.round(tip.getContainer().getPrefWidth()*10)+","+Math.round(tip.getContainer().getPrefHeight()*10)+","+(tip.getManager()==manager)')
    for params, args in ((f'{STYLE}', 'style'), (SKIN, 'skin'), (f'{SKIN},java.lang.String', 'skin,"alt"')):
        yield TEXTTIP, f'<init>(java.lang.String,{params})', base + f'var tip=new TextTooltip("AB",{args}); ' + show
        yield TEXTTIP, f'<init>(java.lang.String,{MANAGER},{params})', base + f'var tip=new TextTooltip("AB",manager,{args}); ' + show
    yield TEXTTIP, 'getStyle()', base + 'var tip=new TextTooltip("AB",manager,style); ' + done('tip.getStyle()==style')
    for wrap in (0, 12, 90):
        for text in ('AB', 'AB BA AB'):
            yield TEXTTIP, f'setStyle({STYLE})', base + f'var tip=new TextTooltip("{text}",manager,skin); style.wrapWidth={wrap}; tip.setStyle(style); var box=tip.getContainer(); ' + OWNER + 'owner.addListener(tip); manager.instant(); ' + event('enter') + done('tip.getActor().getWrap()+"/"+' + BOX)
    yield TEXTTIP, f'setStyle({STYLE})', base + 'var tip=new TextTooltip("AB",manager,style); var message="accepted"; try { tip.setStyle(null); } catch(Exception e) { message=e.getMessage(); } ' + done('message')


def fixtures():
    yield from managers()
    yield from tooltips()
    yield from texts()


def type_checks():
    for owner in (TIP, MANAGER, TEXTTIP):
        yield owner, '@type', f'tip{owner.split(".")[-1]}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'tooltipCase{i}()'


def helpers(language):
    java = language == 'java'
    for name, value in (('Tooltip', 'new Tooltip(null,manager)'), ('TooltipManager', 'manager'),
                        ('TextTooltip', 'new TextTooltip("A",manager,new TextTooltipStyle(new LabelStyle(font,Color.RED),null))')):
        other = 'manager' if name == 'Tooltip' else 'new Tooltip(null,manager)'
        if java:
            yield f'static Object tip{name}Type() {{ {HOST} Object wide={value}; Object other={other}; var answer=wide instanceof {name} && !(other instanceof {name}); host.end(); return answer; }}\n'
        else:
            yield f'function tip{name}Type() {{ {ts(HOST)} const wide:unknown={value}; const other:unknown={other}; const answer=ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); host.end(); return answer; }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object tooltipCase{i}() {{ {body} }}\n' if java else f'function tooltipCase{i}() {{ {ts(body)} }}\n'
