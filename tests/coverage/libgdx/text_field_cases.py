"""Programmatic editing, clipboard calls, filters and history in Scene2D TextField."""
from label_cases import FONT, UI, SKIN, STRING, ts
from array_selection_cases import ROOT

OWNER=UI+'TextField'
STYLE=OWNER+'$TextFieldStyle'
FILTER=OWNER+'$TextFieldFilter'
DIGITS=FILTER+'$DigitsOnlyFilter'
KEYBOARD=OWNER+'$OnscreenKeyboard'
DEFAULT=OWNER+'$DefaultOnscreenKeyboard'
SETUP=FONT+('var clip=new ClipTrace(); clip.begin(); var bg=new BaseDrawable(); bg.setPadding(3); '
            'var style=new TextFieldStyle(font,Color.RED,null,null,bg); ')
START=SETUP+'var field=new TextField("ABBA",style); clip.end(); '


LISTENER=OWNER+'$TextFieldListener'
CLICK=OWNER+'$TextFieldClickListener'
STAGED=SETUP+('var field=new TextField("ABBA",style); var other=new TextField("AA",style); '
              'var third=new TextField("BA",style); clip.end(); var viewTrace=new ViewTrace(); viewTrace.prepare(); '
              'var batch=trace.batch(new Color()); var stage=new Stage(new FitViewport(120,80),batch); '
              'var group=new Group(); group.setPosition(8,4); field.setPosition(4,20); other.setPosition(10,16); '
              'third.setPosition(22,4); stage.addActor(field); group.addActor(other); stage.addActor(group); '
              'stage.addActor(third); stage.setKeyboardFocus(field); ')


def pointer_cases():
    event=UI[:-3]+'InputEvent'
    base=STAGED+('stage.setKeyboardFocus(other); field.setOnscreenKeyboard(clip); field.setSize(56,25); '
                 'var e=new InputEvent(); e.setListenerActor(field); var listener=(ClickListener)field.getDefaultInputListener(); ')
    for x,button,edit in [(-2,0,''),(9,0,''),(20,0,''),(61,0,''),(14,1,''),(9,0,'field.setDisabled(true);'),
                          (30,0,'field.setAlignment(16); field.draw(batch,1);')]:
        run=base+edit+f'var accepted=listener.touchDown(e,{x},6,0,{button}); '
        for expr in ('accepted','field.getCursorPosition()','stage.getKeyboardFocus()==field','listener.isPressed()'):
            yield CLICK,f'touchDown({event},float,float,int,int)',run+'return '+expr+';'
        yield KEYBOARD,f'show({OWNER})',run+'return clip.shown==field;'
    for x,y in [(2,17),(24,3),(9,9),(15,73)]:
        run=base+f'listener.touchDown(e,{x},6,0,0); listener.touchDragged(e,{y},6,0); '
        for expr in ('field.getSelection()','field.getCursorPosition()','field.getSelectionStart()'):
            yield CLICK,f'touchDragged({event},float,float,int)',run+'return '+expr+';'
        run+=f'listener.touchUp(e,{y},6,0,0); '
        for expr in ('field.getSelection()','listener.isPressed()','listener.getTapCount()'):
            yield CLICK,f'touchUp({event},float,float,int,int)',run+'return '+expr+';'
    for count in (1,2,3,4,6):
        for x in (2,16,30,67):
            run=base+f'field.setOnlyFontChars(false); field.setText("AB BA"); field.setSelection(1,3); listener.setTapCount({count}); listener.clicked(e,{x},6); '
            yield CLICK,f'clicked({event},float,float)',run+'return field.getSelection();'
    yield KEYBOARD,'close()',STAGED+"other.setDisabled(true); third.setDisabled(true); field.setOnscreenKeyboard(clip); stage.keyTyped('\\t'); return clip.closed;"


def input_cases():
    yield OWNER,'next(boolean)',START+'return field.next(false)==null;'
    for reverse in ('true','false'):
        for edit in ('','other.setDisabled(true);','group.setVisible(false);','third.setFocusTraversal(false);',
                     'other.setFocusTraversal(false); third.setDisabled(true);','group.setPosition(0,60);'):
            run=STAGED+edit+f'var found=field.next({reverse}); '
            for expr in ('found==other','stage.getKeyboardFocus()==third','other.getSelection()','third.getSelection()'):
                yield OWNER,'next(boolean)',run+'return '+expr+';'
    yield OWNER,'getDefaultInputListener()',START+'return field.getDefaultInputListener()==field.getListeners().get(0);'
    for edit in ('','field.setDisabled(true);','stage.setKeyboardFocus(other);','field.setCursorPosition(2);',
                 'field.setSelection(1,3);','field.addListener(new CancelChanges()); field.selectAll();'):
        for char in ('A','?','\\b','\\t'):
            run=STAGED+edit+f"var handled=field.getDefaultInputListener().keyTyped(new InputEvent(),'{char}'); "
            for expr in ('handled','field.getText()','field.getCursorPosition()','field.getSelection()','stage.getKeyboardFocus()==other'):
                yield CLICK,f'keyTyped({UI[:-3]}InputEvent,char)',run+'return '+expr+';'
    for key in (3,123,77):
        for edit in ('','field.setDisabled(true);','stage.setKeyboardFocus(other);'):
            for action in ('keyDown','keyUp'):
                run=STAGED+'field.setSelection(1,3); '+edit+f'var handled=field.getDefaultInputListener().{action}(new InputEvent(),{key}); '
                for expr in ('handled','field.getCursorPosition()','field.getSelection()'):
                    yield CLICK,f'{action}({UI[:-3]}InputEvent,int)',run+'return '+expr+';'
    for char in ('A','?','B'):
        run=STAGED+f"field.setTextFieldListener(clip); stage.keyTyped('{char}'); "
        yield OWNER,f'setTextFieldListener({LISTENER})',run+'return clip.last;'
        yield LISTENER,f'keyTyped({OWNER},char)',run+'return clip.after;'


def draw_cases():
    method='draw(com.badlogic.gdx.graphics.g2d.Batch,float)'
    for width in (21,60):
        for align in (1,8,16):
            for edit in ('','field.setCursorPosition(4);', 'field.setText(""); field.setMessageText("BA");',
                         'style.disabledFontColor=Color.GREEN; field.setDisabled(true);'):
                run=START+edit+f'field.setBounds(4,7,{width},29); field.setAlignment({align}); var batch=trace.batch(new Color()); field.draw(batch,0.5f); '
                for expr in ('trace.count','trace.vertices[0]','trace.vertices[1]','trace.vertices[2]','font.getColor().toString()', 'd.markupEnabled'):
                    yield OWNER,method,run+'return '+expr+';'
    for mask in ('A','B','?'):
        run=START+f"field.setPasswordCharacter('{mask}'); field.setPasswordMode(true); var batch=trace.batch(new Color()); field.draw(batch,1); "
        for expr in ('trace.vertices[3]','trace.vertices[23]','trace.vertices[5]','field.getText()'):
            yield OWNER,'setPasswordCharacter(char)',run+'return '+expr+';'
    for part in ('selection','cursor'):
        for align in (1,8,16):
            run=STAGED+f'style.{part}=new TextureRegionDrawable(region); field.setBounds(3,6,56,25); field.setAlignment({align}); field.setSelection(1,3); field.draw(batch,1); '
            for i in range(4):
                yield OWNER,method,run+f'return trace.values[{i}];'


def fixtures():
    yield from pointer_cases()
    yield from draw_cases()
    yield from input_cases()
    for value in ('null','""','"A?B"','"A\\r\\nBA"','"ABA"'):
        for expr in ('getText()', 'getCursorPosition()', 'getHeight()'):
            yield OWNER,f'<init>({STRING},{STYLE})',SETUP+f'var field=new TextField({value},style); clip.end(); return field.{expr};'
    for suffix,arg in [('', ''), (','+STRING,',"alt"')]:
        base=SETUP+'var skin=new Skin(); skin.add("default",style); var alt=new TextFieldStyle(style); alt.background=null; skin.add("alt",alt); '
        yield OWNER,f'<init>({STRING},{SKIN}{suffix})',base+f'var field=new TextField("AB",skin{arg}); clip.end(); return field.getHeight();'
    for method in ('getPrefWidth','getPrefHeight','getCursorPosition','getSelectionStart','getSelection','getText','isPasswordMode',
                   'getAlignment','getMessageText','getMaxLength','getProgrammaticChangeEvents','getFocusTraversal','isDisabled'):
        yield OWNER,method+'()',START+f'return field.{method}();'
    for method,value,getter in [('setMaxLength(int)','-3','getMaxLength'),('setPasswordMode(boolean)','true','isPasswordMode'),
                                ('setProgrammaticChangeEvents(boolean)','true','getProgrammaticChangeEvents'),('setAlignment(int)','16','getAlignment'),
                                ('setFocusTraversal(boolean)','false','getFocusTraversal'),('setDisabled(boolean)','true','isDisabled'),
                                (f'setMessageText({STRING})','"enter"','getMessageText')]:
        yield OWNER,method,START+f'field.{method.split("(")[0]}({value}); return field.{getter}();'
    for prop in ('undoMax','keyRepeatInitialTime','keyRepeatTime'):
        yield OWNER,prop,f'return TextField.{prop};'
    yield OWNER,'DEFAULT_ONSCREEN_KEYBOARD',START+'return TextField.DEFAULT_ONSCREEN_KEYBOARD==field.getOnscreenKeyboard();'
    yield OWNER,'getOnscreenKeyboard()',START+'return field.getOnscreenKeyboard()!=null;'
    change=START+'var keyboard=new DefaultOnscreenKeyboard(); field.setOnscreenKeyboard(keyboard); '
    yield OWNER,f'setOnscreenKeyboard({KEYBOARD})',change+'return field.getOnscreenKeyboard()==keyboard;'
    yield DEFAULT,'<init>()',change+'return field.getOnscreenKeyboard()!=TextField.DEFAULT_ONSCREEN_KEYBOARD;'
    yield OWNER,'getStyle()',START+'return field.getStyle()==style;'
    for name in ('background','disabledBackground','focusedBackground'):
        for height in (0,30):
            base=START+f'var alt=new TextFieldStyle(style); var art=new BaseDrawable(); art.setPadding(5); art.setMinSize(8,{height}); alt.{name}=art; field.setStyle(alt); '
            yield OWNER,f'setStyle({STYLE})',base+'return field.getPrefHeight();'
    yield OWNER,f'setStyle({STYLE})',START+'try {field.setStyle(null);} catch(Exception e){return e.getMessage();} return "accepted";'
    for a,b in [(0,4),(3,1),(1,6),(6,8),(2,2),(-1,2),(2,-1)]:
        for getter in ('getSelection','getCursorPosition','getSelectionStart'):
            yield OWNER,'setSelection(int,int)',START+f'field.setCursorPosition(1); try {{field.setSelection({a},{b});}} catch(Exception e){{return e.getMessage();}} return field.{getter}();'
    for i in (-1,0,1,4,20):
        yield OWNER,'setCursorPosition(int)',START+f'field.selectAll(); try {{field.setCursorPosition({i});}} catch(Exception e){{return e.getMessage();}} return field.getCursorPosition();'
    for method in ('selectAll','clearSelection'):
        for getter in ('getSelection','getCursorPosition','getSelectionStart'):
            yield OWNER,method+'()',START+f'field.setSelection(1,3); field.{method}(); return field.{getter}();'
    for name in ('setText','appendText'):
        for limit in (-1,0,2,5,12):
            for value in ('null','"B?A"','"ABBA"'):
                for expr in ('getText()','getCursorPosition()','getSelection()'):
                    yield OWNER,f'{name}({STRING})',START+f'field.setMaxLength({limit}); field.selectAll(); field.{name}({value}); return field.{expr};'
        yield OWNER,f'{name}({STRING})',START+f'field.addListener(new CancelChanges()); field.setProgrammaticChangeEvents(true); field.{name}("B"); return field.getText();'
    for only in ('true','false'):
        yield OWNER,'setOnlyFontChars(boolean)',START+f'field.setOnlyFontChars({only}); field.setText("A?B\\n9"); return field.getText();'
    yield OWNER,'copy()',START+'field.selectAll(); field.copy(); return clip.getContents();'
    board='com.badlogic.gdx.utils.Clipboard'
    yield 'com.badlogic.gdx.Application','getClipboard()',START+'field.selectAll(); field.copy(); return clip.getContents();'
    for text in ('"x"','""'):
        for method in ('getContents()', 'hasContents()'):
            yield board, method, START + f'field.setText({text}); field.selectAll(); field.copy(); return clip.{method};'
        yield board,f'setContents({STRING})',START+f'field.setText({text}); field.selectAll(); field.copy(); return clip.getContents();'
    for password in ('true','false'):
        for method in ('copy','cut'):
            for expr in ('clip.getContents()','field.getText()','field.getSelection()','field.getCursorPosition()'):
                yield OWNER,method+'()',START+f'field.setClipboard(clip); field.setPasswordMode({password}); field.setSelection(1,3); field.{method}(); return {expr};'
    yield OWNER,'setClipboard(com.badlogic.gdx.utils.Clipboard)',START+'field.setClipboard(clip); field.selectAll(); field.copy(); return clip.getContents();'
    for edits in ('field.appendText("A"); field.appendText("B");','field.setClipboard(clip); field.setSelection(1,3); field.cut();',
                  'field.appendText("B"); field.setText("AB");','field.appendText("B"); field.undo(); field.appendText("A");',
                  'for(int i=0;i<13;i++){field.appendText("B");} for(int j=0;j<9;j++){field.undo();}'):
        for op in ('undo','redo'):
            run=START+edits+'field.undo(); '+('field.redo(); ' if op=='redo' else '')
            for expr in ('getText()','getSelection()','getCursorPosition()','getSelectionStart()'):
                yield OWNER,op+'()',run+'return field.'+expr+';'
    digits=START+'var filter=new DigitsOnlyFilter(); field.setOnlyFontChars(false); field.setTextFieldFilter(filter); '
    yield DIGITS,'<init>()',digits+'return field.getTextFieldFilter()==filter;'
    yield OWNER,'getTextFieldFilter()',digits+'return field.getTextFieldFilter()==filter;'
    yield OWNER,f'setTextFieldFilter({FILTER})',digits+'field.setText("A1.2B3"); return field.getText();'
    for char in ('1','A','0','²','٣','９','-'):
        yield DIGITS,f'acceptChar({OWNER},char)',digits+f"return filter.acceptChar(field,'{char}');"


def type_checks():
    yield OWNER,'@type','fieldIdentity()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'fieldCase{i}()'


def helpers(language):
    if language=='java':
        yield f'static Object fieldIdentity() {{ {START} Object wide=field; Object other=new Button(); if (!(wide instanceof TextField) || other instanceof TextField) return false; var alias=(TextField)wide; alias.setText("B"); return field.getText(); }}\n'
    else:
        yield f'function fieldIdentity() {{ {ts(START)} const wide:unknown=field; if (!ClassReflection.isInstance(TextField,wide) || ClassReflection.isInstance(TextField,new Button())) return false; const alias=wide as TextField; alias.setText("B"); return field.getText(); }}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object fieldCase{i}() {{ {body} }}\n'
        else:
            text=ts(body).replace('(ClickListener)field.getDefaultInputListener()','(field.getDefaultInputListener() as ClickListener)').replace('for(int ','for(let ').replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')
            yield f'function fieldCase{i}() {{ {text} }}\n'


def imports(directory):
    (directory/'fixture/ClipTrace.java').write_text('''package probes;
public class ClipTrace implements com.badlogic.gdx.utils.Clipboard, com.badlogic.gdx.scenes.scene2d.ui.TextField.OnscreenKeyboard, com.badlogic.gdx.scenes.scene2d.ui.TextField.TextFieldListener {
    public com.badlogic.gdx.scenes.scene2d.ui.TextField shown;
    public boolean closed;
    public void show(com.badlogic.gdx.scenes.scene2d.ui.TextField field){shown=field;}
    public void close(){closed=true;}
    public int last=-1;
    public String after="";
    public void keyTyped(com.badlogic.gdx.scenes.scene2d.ui.TextField field,char ch){last=ch; after=field.getText();}
    private String value="";
    public void begin(){
        saved=com.badlogic.gdx.Gdx.app;
        com.badlogic.gdx.Gdx.app=(com.badlogic.gdx.Application)java.lang.reflect.Proxy.newProxyInstance(
            getClass().getClassLoader(),new Class<?>[]{com.badlogic.gdx.Application.class},(proxy,method,args)->{
                if(method.getName().equals("getClipboard")) return this;
                return method.invoke(saved,args);
            });
    }
    public void end(){com.badlogic.gdx.Gdx.app=saved;}
    private com.badlogic.gdx.Application saved;
    public void setContents(String text){value=text;}
    public String getContents(){return value;}
    public boolean hasContents(){return !value.isEmpty();}
}
''')
    (directory/'clip.ts').write_text(f'import {{Gdx}} from "{ROOT}/modules/gdx/game.c";\n'+'''
export class ClipTrace {
    shown:any=null;
    closed=false;
    show(field:any){this.shown=field;}
    close(){this.closed=true;}
    last=-1;
    after="";
    keyTyped(field:{getText():string},ch:number){this.last=ch;this.after=field.getText();}
    value="";
    saved:any=null;
    begin(){this.saved=Gdx.app; const clip=this; Gdx.app={getClipboard(){return clip;}} as any;}
    end(){Gdx.app=this.saved;}
    setContents(text:string){this.value=text;}
    getContents(){return this.value;}
    hasContents(){return this.value.length!=0;}
}
''')
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ClipTrace clip.ts\n')
    return ('import probes.ClipTrace;\n'+f'import {OWNER};\nimport {OWNER}.DefaultOnscreenKeyboard;\nimport {OWNER}.TextFieldFilter.DigitsOnlyFilter;\n',
            'import {ClipTrace} from "./clip.ts";\n')
