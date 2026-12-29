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


def fixtures():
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
            text=ts(body).replace('for(int ','for(let ').replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')
            yield f'function fieldCase{i}() {{ {text} }}\n'


def imports(directory):
    (directory/'fixture/ClipTrace.java').write_text('''package probes;
public class ClipTrace implements com.badlogic.gdx.utils.Clipboard {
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
