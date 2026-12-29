"""Scene2D windows and dialogs: edges, dragging, stage limits, focus and results."""
from pathlib import Path
from label_cases import UI, ts
from nine_patch_cases import BATCH
from draw_cases import LOG, TEXT

ROOT = Path(__file__).resolve().parents[3]
S = 'com.badlogic.gdx.scenes.scene2d.'
WINDOW, DIALOG, STYLE, SKIN = UI+'Window', UI+'Dialog', UI+'Window$WindowStyle', UI+'Skin'
ACTOR, STAGE, BUTTON, LABEL, OBJECT, STRING = S+'Actor', S+'Stage', UI+'Button', UI+'Label', 'java.lang.Object', 'java.lang.String'
ART = ('var bg=drawArt(t,7,7); bg.setPadding(12,5,4,6); bg.setMinSize(20,18); '
       'var style=new WindowStyle(font,Color.RED,bg); ')
START = TEXT + ART + 'var w=new Window("AB",style); '
STAGED = START + 'w.setBounds(10,8,60,50); s.addActor(w); '
SKINS = ('var skin=new Skin(); skin.add("default",style); skin.add("alt",new WindowStyle(font,Color.BLUE,null)); '
         'skin.add("default",new LabelStyle(font,Color.GREEN)); '
         'skin.add("default",new TextButtonStyle(bg,bg,bg,font)); ')


def pointer(kind, x, y, name, target='w', extra=''):
    return (f'var {name}=new InputEvent(); {name}.setType(Type.{kind}); {name}.setTouchFocus(false); {name}.setStageX({x}); '
            f'{name}.setStageY({y}); {extra}var {name}Cancel={target}.fire({name}); ')


def bounds():
    return 'return Math.round(w.getX()*10)+","+Math.round(w.getY()*10)+","+Math.round(w.getWidth()*10)+","+Math.round(w.getHeight()*10);'


def windows():
    for expr in ('getWidth()', 'getHeight()', 'isTouchable()', 'getClip()', 'getChildren().size', 'getTitleLabel().getText().toString()',
                 'getStyle()==style', 'isModal()', 'isMovable()', 'isResizable()', 'isDragging()', 'getTitleTable().getChildren().size', 'getPadTop()',
                 'getTitleLabel().getStyle().fontColor.toString()'):
        yield WINDOW, f'<init>({STRING},{STYLE})', START + f'return w.{expr};'
        name = expr.split('()')[0]
        if name in ('isModal', 'isMovable', 'isResizable', 'isDragging', 'getStyle', 'getTitleTable', 'getTitleLabel'):
            yield WINDOW, name+'()', START + f'return w.{expr};'
    for owner, name in ((WINDOW, 'Window'), (DIALOG, 'Dialog')):
        for extra, args in (('', ''), (',java.lang.String', ',"alt"')):
            yield owner, f'<init>({STRING},{SKIN}{extra})', TEXT + ART + SKINS + f'var w=new {name}("BA",skin{args}); return w.getTitleLabel().getStyle().fontColor.toString()+(w.getSkin()==skin);'
        yield owner, f'<init>({STRING},{STYLE})', TEXT + ART + f'try {{ var w=new {name}(null,style); }} catch(Exception e) {{ return e.getMessage(); }} return "accepted";'
    for name in ('Modal', 'Movable', 'Resizable'):
        for flag in ('true', 'false'):
            yield WINDOW, f'set{name}(boolean)', START + f'w.set{name}({flag}); return w.is{name}();'
    yield WINDOW, f'setStyle({STYLE})', START + 'try { w.setStyle(null); } catch(Exception e) { return e.getMessage(); } return "accepted";'
    for expr in ('w.getStyle()==next', 'w.getBackground()==null', 'w.getPadTop()', 'w.needsLayout()', 'w.getTitleLabel().getStyle().fontColor.toString()'):
        yield WINDOW, f'setStyle({STYLE})', START + 'w.validate(); var next=new WindowStyle(font,Color.BLUE,null); w.setStyle(next); return '+expr+';'
    for text in ('A', 'ABABABABAB'):
        for edit in ('', 'w.add(new Image(bg)).width(70);', 'w.pad(3);'):
            yield WINDOW, 'getPrefWidth()', TEXT + ART + f'var w=new Window("{text}",style); ' + edit + 'return w.getPrefWidth();'


def input_cases():
    # The padding is 12 above, 5 left, 4 below and 6 right of a 60 by 50 window.
    points = [(15, 12), (13, 40), (64, 14), (66, 30), (40, 12), (40, 52), (12, 56), (40, 30), (15, 34), (90, 90)]
    setups = ('', 'w.setResizable(true);', 'w.setResizable(true); w.setMovable(false);', 'w.setResizable(true); w.setResizeBorder(20);',
              'w.setModal(true);', 'w.setResizable(true); w.setKeepWithinStage(false);')
    methods = ('isDragging()', 'setResizable(boolean)', 'setMovable(boolean)', 'setResizeBorder(int)', 'setModal(boolean)', 'setKeepWithinStage(boolean)')
    for setup, method in zip(setups, methods):
        for x, y in points:
            down = STAGED + setup + pointer('touchDown', x, y, 'p')
            yield WINDOW, 'isDragging()', down + 'return w.isDragging()+","+p.isHandled();'
            for dx, dy in ((9, 7), (-40, -35), (200, 90)):
                yield WINDOW, method, down + pointer('touchDragged', x+dx, y+dy, 'q') + bounds()
        for kind in ('mouseMoved', 'keyDown', 'keyUp', 'keyTyped', 'scrolled'):
            yield WINDOW, 'isModal()', STAGED + setup + pointer(kind, 40, 30, 'p') + 'return p.isHandled();'
    drag = STAGED + pointer('touchDown', 40, 52, 'p') + pointer('touchDragged', 47, 50, 'q')
    yield WINDOW, 'isDragging()', drag + pointer('touchUp', 47, 50, 'r') + 'return w.isDragging();'
    yield WINDOW, 'isDragging()', drag + pointer('touchUp', 47, 50, 'r') + pointer('touchDragged', 90, 60, 'u') + bounds()
    yield WINDOW, 'isDragging()', STAGED + pointer('touchDown', 40, 52, 'p', extra='p.setButton(1); ') + 'return w.isDragging()+","+p.isHandled();'
    yield WINDOW, 'isDragging()', STAGED + 'var other=new Actor(); s.addActor(other); ' + pointer('touchDown', 40, 52, 'p') + 'return w.getZIndex();'
    minimum = STAGED + 'w.setResizable(true); w.add(new Image(bg)).minSize(30,20); '
    for x, y in ((15, 12), (64, 14)):
        yield WINDOW, 'setResizable(boolean)', minimum + pointer('touchDown', x, y, 'p') + pointer('touchDragged', 40, 90, 'q') + bounds()


def limits():
    spots = ((-20, -30), (90, 60), (20, 10), (-5, 70), (100, -3))
    for x, y in spots:
        place = STAGED + f'w.setPosition({x},{y}); '
        for edit in ('', 'var cam=(OrthographicCamera)s.getCamera(); cam.zoom=2; ', 'var cam=(OrthographicCamera)s.getCamera(); cam.position.x=80; cam.position.y=20; ',
                     'w.setKeepWithinStage(false); ', 'w.remove(); ', 'var g=new Group(); s.addActor(g); g.addActor(w); '):
            yield WINDOW, 'keepWithinStage()', place + edit + 'w.keepWithinStage(); ' + bounds()
        far = START + ('var view=new ScalingViewport(Scaling.fit,120,80,new PerspectiveCamera(67,120,80)); '
                       f'var far=new Stage(view,batch); w.setBounds({x},{y},60,50); ')
        yield WINDOW, 'keepWithinStage()', far + 'far.addActor(w); w.keepWithinStage(); ' + bounds()
        yield WINDOW, 'keepWithinStage()', far + 'var g=new Group(); far.addActor(g); g.addActor(w); w.keepWithinStage(); ' + bounds()


def hits():
    base = STAGED + 'var body=new Actor(); body.setTouchable(Touchable.enabled); w.add(body).size(30,30); w.validate(); '
    for setup in ('', 'w.setModal(true); ', 'w.setModal(true); w.setTouchable(Touchable.disabled); ', 'w.setVisible(false); w.setModal(true); ',
                  'body.setY(20); body.setHeight(40); '):
        for x, y in ((30, 20), (30, 45), (3, 3), (-8, 4), (80, 90)):
            for touch in ('true', 'false'):
                yield WINDOW, 'hit(float,float,boolean)', base + setup + f'var hit=w.hit({x},{y},{touch}); return hit==null ? "none" : hit==w ? "window" : hit==body ? "body" : "other";'


def drawing():
    start = STAGED + 'w.add(new Image(drawArt(t,4,6))).size(20,10); '
    edits = ('', 'w.setColor(1,1,1,0.5f);', 'style.stageBackground=drawArt(t,3,3);', 'w.setTransform(false);', 'w.setPosition(-30,60);', 'w.setBackground(drawArt(t,2,2));',
             'w.setTransform(false); w.setClip(false); w.getTitleTable().setBackground(bg);', 'w.remove();')
    for edit in edits:
        for alpha in ('1', '0.5f'):
            yield WINDOW, f'draw({BATCH},float)', start + edit + f'w.draw(batch,{alpha}); ' + LOG
        yield WINDOW, f'draw({BATCH},float)', start + edit + 'w.draw(batch,1); return (s.getKeyboardFocus()==w)+","+Math.round(w.getTitleTable().getColor().a*100);'
    yield WINDOW, f'draw({BATCH},float)', start + 'var prior=new Actor(); s.addActor(prior); s.setKeyboardFocus(prior); w.draw(batch,1); return s.getKeyboardFocus()==prior;'
    yield WINDOW, 'getTitleTable()', start + 'w.getTitleTable().draw(batch,1); return trace.events;'


def dialogs():
    plain = TEXT + ART + 'var w=new ResultDialog("AB",style); '
    skin = TEXT + ART + SKINS + 'var w=new Dialog("AB",skin); '
    for expr in ('isModal()', 'getChildren().size', 'getContentTable().getChildren().size', 'getButtonTable().getChildren().size', 'getPrefHeight()', 'getPrefWidth()'):
        yield DIALOG, f'<init>({STRING},{STYLE})', plain + f'return w.{expr};'
        yield DIALOG, f'<init>({STRING},{SKIN})', skin + f'return w.{expr};'
    yield DIALOG, 'getContentTable()', plain + 'return w.getCell(w.getContentTable())!=null;'
    yield DIALOG, 'getButtonTable()', plain + 'return w.getCell(w.getButtonTable())!=null;'
    label = 'var look=new LabelStyle(font,Color.BLUE); '
    press = 'var face=new TextButtonStyle(bg,bg,bg,font); '
    texts = [(f'text({STRING})', 'w.text("BAB")', ''), (f'text({STRING},{LABEL}$LabelStyle)', 'w.text("BAB",look)', label),
             (f'text({LABEL})', 'w.text(new Label("BAB",look))', label)]
    for method, call, setup in texts:
        for base in (skin, plain):
            yield DIALOG, method, base + setup + f'try {{ return ({call}==w)+","+w.getContentTable().getChildren().size+","+Math.round(w.getPrefWidth()); }} catch(Exception e) {{ return e.getMessage(); }}'
    buttons = [(f'button({STRING})', 'w.button("BA")', ''), (f'button({STRING},{OBJECT})', 'w.button("BA","yes")', ''),
               (f'button({STRING},{OBJECT},{UI}TextButton$TextButtonStyle)', 'w.button("BA","yes",face)', press),
               (f'button({BUTTON})', 'w.button(new Button(bg))', ''), (f'button({BUTTON},{OBJECT})', 'w.button(new Button(bg),"yes")', '')]
    for method, call, setup in buttons:
        for base in (skin, plain):
            yield DIALOG, method, base + setup + f'try {{ return ({call}==w)+","+w.getButtonTable().getChildren().size+","+Math.round(w.getPrefWidth()); }} catch(Exception e) {{ return e.getMessage(); }}'
    shown = plain + 'var yes=new Button(bg); w.button(yes,"yes"); var other=new Button(bg); w.button(other); w.show(s,null); '
    for toggle in ('yes.toggle();', 'other.toggle();', 'w.keep=true; yes.toggle();', 'w.keep=true; yes.toggle(); w.keep=false; other.toggle();'):
        yield DIALOG, f'button({BUTTON},{OBJECT})', shown + toggle + 'return w.log+w.getActions().size;'
        yield DIALOG, 'cancel()', shown + toggle + 's.act(1); s.act(1); return w.getStage()==null;'
    yield DIALOG, 'cancel()', shown + 'w.cancel(); yes.toggle(); yes.toggle(); return w.log+w.getActions().size;'
    nested = shown + 'var box=new Container(); var inner=new Button(bg); box.setActor(inner); w.getButtonTable().add(box); '
    for target in ('inner', 'box', 'w.getContentTable()'):
        yield DIALOG, f'setObject({ACTOR},{OBJECT})', nested + f'w.setObject({target},"deep"); inner.toggle(); return w.log+w.getActions().size;'
    yield DIALOG, f'setObject({ACTOR},{OBJECT})', shown + 'w.setObject(yes,"no"); yes.toggle(); return w.log;'
    key = 'viewTrace.desktop(); w.key(66,"enter").key(111,null); w.show(s,null); '
    for code in (66, 111, 20):
        yield DIALOG, f'key(int,{OBJECT})', plain + key + f's.keyDown({code}); viewTrace.restore(); return w.log+w.getActions().size;'
    focus = plain + 'var old=new Actor(); s.addActor(old); var next=new Actor(); s.addActor(next); s.setKeyboardFocus(old); s.setScrollFocus(old); '
    show, hide = f'show({STAGE},{S}Action)', f'hide({S}Action)'
    for call, method in (('w.show(s);', f'show({STAGE})'), ('w.show(s,null);', show), ('w.show(s,Actions.alpha(0.25f));', show)):
        for expr in ('w.getX()', 'w.getY()', 'w.getWidth()', 'w.getActions().size', 's.getKeyboardFocus()==w', 's.getScrollFocus()==w', 'w.getColor().a'):
            yield DIALOG, method, focus + call + 's.act(0.2f); return ' + expr + ';'
        for steal in ('next', 'old', 'w.getButtonTable()', 'null'):
            yield DIALOG, method, focus + call + f'var ok=s.setKeyboardFocus({steal}); return ok+","+(s.getKeyboardFocus()==w);'
        steal = focus + call + 'w.setModal(false); s.setScrollFocus(next); return s.getScrollFocus()==next;'
        yield DIALOG, method, steal
        yield DIALOG, method, focus + call + 's.addActor(next); s.setKeyboardFocus(next); return s.getKeyboardFocus()==next;'
        for close, name in (('w.hide();', 'hide()'), ('w.hide(null);', hide), ('w.hide(Actions.alpha(0.5f,1));', hide)):
            for edit in ('', 'old.remove(); ', 'w.setModal(false); s.setKeyboardFocus(next); '):
                run = focus + call + edit + close
                yield DIALOG, name, run + 'return (s.getKeyboardFocus()==old)+","+(s.getScrollFocus()==old)+","+(s.getKeyboardFocus()==next);'
                yield DIALOG, name, run + 's.act(0.3f); s.act(0.8f); s.act(0.1f); return w.getStage()==null;'
            yield DIALOG, name, focus + call + close + 'w.pack(); ' + pointer('touchDown', 'w.getX()+9', 'w.getY()+5', 'p') + 'return p.isCancelled();'
    yield DIALOG, hide, plain + 'w.hide(null); w.hide(); return w.getActions().size;'


def hosted(body):
    """Stage.act reads the application type, so give those probes a desktop host."""
    if 's.act(' not in body:
        return body
    setup, answer = body.rsplit('return ', 1)
    return (setup.replace('viewTrace.prepare(); ', 'viewTrace.prepare(); viewTrace.desktop(); ', 1) + f'var answer={answer} viewTrace.restore(); return answer;')


def fixtures():
    for part in (windows, input_cases, limits, hits, drawing, dialogs):
        for owner, method, body in part():
            yield owner, method, hosted(body)


def type_checks():
    yield WINDOW, '@type', 'sceneWindowType()'
    yield DIALOG, '@type', 'sceneDialogType()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'sceneWindowCase{i}()'


def convert(body):
    return ts(body).replace('(OrthographicCamera)s.getCamera()', 's.getCamera() as OrthographicCamera')


def helpers(language):
    java = language == 'java'
    dialog = TEXT + ART + 'var w=new Dialog("AB",style); '
    for name, start, kind, other in (('sceneWindowType', START, 'Window', 'new Group()'), ('sceneDialogType', dialog, 'Dialog', 'new Window("A",style)')):
        if java:
            yield (f'static Object {name}() {{ {start} Object wide=w; Object other={other}; if (!(wide instanceof {kind}) || other instanceof {kind}) return false; '
                   f'var alias=({kind})wide; alias.setResizable(true); return w.isResizable(); }}\n')
        else:
            yield (f'function {name}() {{ {convert(start)} const wide:unknown=w; if (!ClassReflection.isInstance({kind},wide) || ClassReflection.isInstance({kind},{other})) return false; '
                   f'const alias=wide as {kind}; alias.setResizable(true); return w.isResizable(); }}\n')
    for i, (_, _, body) in enumerate(fixtures()):
        yield (f'static Object sceneWindowCase{i}() {{ {body} }}\n' if java else f'function sceneWindowCase{i}() {{ {convert(body)} }}\n')


def imports(directory):
    """Record Dialog.result, a protected callback, and optionally keep the dialog open."""
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/ResultDialog.java').write_text('''package probes;
import com.badlogic.gdx.scenes.scene2d.ui.Dialog;
public class ResultDialog extends Dialog {
    public String log = "";
    public boolean keep;
    public ResultDialog(String title, WindowStyle style) { super(title, style); }
    protected void result(Object value) { log += "<" + value + ">"; if (keep) cancel(); }
}
''')
    (directory/'dialogs.ts').write_text(f'import {{Dialog}} from "{ROOT}/modules/gdx/scene.c";\n' + '''
export interface ResultDialog extends Dialog {log:string;keep:boolean}
function open(title:string,style:any):ResultDialog {
    const dialog=new Dialog(title,style) as ResultDialog;
    dialog.log="";
    dialog.keep=false;
    dialog.result=(value:unknown)=>{ dialog.log+="<"+value+">"; if(dialog.keep)dialog.cancel(); };
    return dialog;
}
export const ResultDialog: {new(title:string,style:any):ResultDialog} = open as any;
''')
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ResultDialog dialogs.ts\n')
    return f'import probes.ResultDialog;\nimport {WINDOW};\nimport {DIALOG};\n', 'import {ResultDialog} from "./dialogs.ts";\n'
