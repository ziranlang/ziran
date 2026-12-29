"""TextArea lines and cursor, and TextField keys, paste, key repeat and native input."""
from pathlib import Path
from label_cases import FONT, UI, SKIN, STRING, ts as convert
from draw_cases import VIEW

ROOT = Path(__file__).resolve().parents[3]
AREA, FIELD = UI+'TextArea', UI+'TextField'
STYLE = FIELD+'$TextFieldStyle'
AREA_KEYS, CLICK = AREA+'$TextAreaListener', FIELD+'$TextFieldClickListener'
NATIVE, KEYBOARD, DEFAULT = (FIELD+'$'+name for name in ('NativeOnscreenKeyboard', 'OnscreenKeyboard', 'DefaultOnscreenKeyboard'))
FILTER, LISTENER = FIELD+'$TextFieldFilter', FIELD+'$TextFieldListener'
EVENT = 'com.badlogic.gdx.scenes.scene2d.InputEvent'
IMPORTS = [(AREA, 'scene.c'), (AREA_KEYS, 'scene.c'), (CLICK, 'scene.c'), (NATIVE, 'scene.c'), (KEYBOARD, 'scene.c')]
END = 'keys.close(); host.end(); '
HOST = ('var host=new AppTrace(); host.begin(); ' + FONT + 'd.lineHeight=9; var keys=new EditTrace(); var clip=new ClipTrace(); clip.begin(); '
        'var bg=new BaseDrawable(); bg.setPadding(3); style=new TextFieldStyle(font,Color.RED,null,null,bg); ').replace('style=new', 'var style=new')
STAGE = 'clip.end(); var viewTrace=new ViewTrace(); viewTrace.prepare(); var batch=trace.batch(new Color()); var s=new Stage(new FitViewport(120,80),batch); s.addActor(area); s.setKeyboardFocus(area); '
TEXTS = ('""', '"AB"', '"AB BA"', '"AB BA AB AAB BAB"', '"A\\nBB\\n\\nAB"', '"AB\\n"', '"ABABABABABABABAB"', '"AB ABABABABABABABAB BA"', '"A\\r\\nB"', '"   "')
STATE = 'keys.area(area)'


def ts(body):
    return convert(body).replace('(float)', '').replace('(char)', '')


def area(text='"AB BA AB AAB BAB"', width=40, height=50, extra=''):
    return HOST + f'var area=new TextArea({text},style); ' + STAGE + f'area.setBounds(5,6,{width},{height}); ' + extra + 'area.draw(batch,1); '


def done(expr):
    return f'var answer=""+{expr}; {END} return answer;'


def key(code, *held, name='area'):
    marks = ','.join(map(str, held)) or '0'
    return f'keys.hold(new int[]{{{marks}}}); keys.add({name}.getDefaultInputListener().keyDown(new InputEvent(),{code})); '


def areas():
    for text in TEXTS:
        for width in (21, 40, 200):
            run = area(text, width)
            for method in ('getLines()', 'getLinesShowing()', 'getCursorLine()', 'getFirstLineShowing()', 'newLineAtEnd()', 'getCursorX()', 'getCursorY()'):
                yield AREA, method, run + 'area.setCursorPosition(4); area.setSelection(0,3); ' + done(STATE if method == 'getLines()' else f'keys.show(area.{method})')
        for method in ('getLines()', 'getLinesShowing()', 'getCursorLine()', 'getFirstLineShowing()'):
            yield AREA, method, HOST + f'var area=new TextArea({text},style); clip.end(); ' + done(f'keys.show(area.{method})')
        for line in (-1, 0, 1, 2, 3, 9):
            for start in (0, 2, 4):
                yield AREA, 'moveCursorLine(int)', area(text, 40, 30) + f'area.setCursorPosition({start}); area.setSelection({start},{start}); area.moveCursorLine({line}); ' + done(STATE)
        yield AREA, 'moveCursorLine(int)', area(text) + 'area.setSelection(0,2); area.moveCursorLine(1); area.moveCursorLine(0); area.moveCursorLine(2); area.moveCursorLine(1); ' + done(STATE)
    for line in (1, 2, 3, 4):
        for back in (0, 1, 3):
            yield AREA, 'getFirstLineShowing()', area(height=30) + f'area.moveCursorLine({line}); area.moveCursorLine({back}); ' + done('keys.show(area.getFirstLineShowing())')
    for a, b in ((0, 3), (2, 9), (9, 2), (6, 6), (0, 99)):
        yield AREA, 'setSelection(int,int)', area(height=30) + f'area.setSelection({a},{b}); ' + done(STATE)
    for kind, signature, value in (('', f'{STRING},{STYLE}', 'style'), ('', f'{STRING},{SKIN}', 'skin'), (',"alt"', f'{STRING},{SKIN},{STRING}', 'skin')):
        make = 'var skin=new Skin(); skin.add("default",style); var alt=new TextFieldStyle(style); alt.background=null; skin.add("alt",alt); '
        for text in ('null', '"A\\nB"', '"A?B"'):
            yield AREA, f'<init>({signature})', HOST + make + f'var area=new TextArea({text},{value}{kind}); clip.end(); ' + done(f'{STATE}+Math.round(area.getHeight()*10)+keys.edit(area)')
    for rows in (-1, 0, 0.5, 2, 3.25):
        for back in ('', 'style.background=null; ', 'bg.setMinHeight(90); '):
            for method in ('setPrefRows(float)', 'getPrefHeight()'):
                yield AREA, method, HOST + back + f'var area=new TextArea("AB",style); clip.end(); area.setPrefRows({rows}f); ' + done('keys.show(area.getPrefHeight())')
    alt = 'var other=new TextFieldStyle(style); other.background=null; area.setStyle(other); '
    yield AREA, f'setStyle({STYLE})', area() + alt + 'area.setSize(40,49); area.draw(batch,1); ' + done(f'{STATE}+keys.show(area.getPrefHeight())')
    yield AREA, f'setStyle({STYLE})', area() + 'try { area.setStyle(null); } catch(Exception e) { keys.log+=e.getMessage(); } ' + done('keys.log')
    art = ('var mark=new BaseDrawable(); style.selection=new TextureRegionDrawable(region); style.cursor=new TextureRegionDrawable(region); ')
    for text in TEXTS:
        for pick in ('0,0', '1,4', '0,99'):
            for height in (30, 50):
                run = HOST + art + f'var area=new TextArea({text},style); ' + STAGE + f'area.setBounds(5,6,40,{height}); area.setSelection({pick}); trace.events=""; '
                yield AREA, 'getCursorY()', run + 'area.draw(batch,0.5f); area.draw(batch,1); ' + done('trace.events')


def presses():
    codes = {'left': 21, 'right': 22, 'home': 3, 'end': 123, 'up': 19, 'down': 20, 'a': 29, 'c': 31, 'x': 52, 'v': 50, 'z': 54, 'y': 53, 'insert': 124, 'delete': 112, 'other': 77}
    down = f'keyDown({EVENT},int)'
    for owner, make in ((CLICK, HOST + 'var area=new TextField("AB BA.A9 B",style); ' + STAGE + 'area.setClipboard(clip); clip.setContents("B\\nA?"); '),
                        (AREA_KEYS, area('"AB BA AB AAB\\nBAB A9"') + 'area.setClipboard(clip); clip.setContents("B\\nA?"); ')):
        for held in ((), (59,), (129,), (130, 60)):
            for code in codes.values():
                for start in ('area.setCursorPosition(3); ', 'area.setSelection(2,6); '):
                    yield owner, down, make + start + key(code, *held) + done(f'keys.log+keys.edit(area)+keys.text(clip.getContents())')
        for code, held in ((21, (129,)), (22, (129,)), (21, (129, 59)), (22, ()), (20, ()), (20, (59,)), (19, ())):
            yield owner, down, make + 'area.setCursorPosition(5); ' + key(code, *held)*4 + done('keys.log+keys.edit(area)')
        yield owner, down, make + 'area.setPasswordMode(true); area.setCursorPosition(3); ' + key(22, 129) + key(50, 129) + key(52, 129) + done('keys.log+keys.edit(area)')
        yield owner, down, make + 'area.setMaxLength(12); area.selectAll(); ' + key(50, 129) + key(124, 59) + key(54, 129) + key(53, 129) + done('keys.log+keys.edit(area)')
        yield owner, down, make + 'area.setDisabled(true); ' + key(22) + done('keys.log+keys.edit(area)')
        yield owner, down, make + 's.setKeyboardFocus(null); ' + key(22) + done('keys.log+keys.edit(area)')
        yield owner, down, make + 'area.addListener(keys.refuse()); area.setSelection(1,4); ' + key(50, 129) + key(52, 129) + done('keys.log+keys.edit(area)')
        typed = f'keyTyped({EVENT},char)'
        for char in ("'A'", "'\\n'", "'\\b'", "'\\t'", "'?'", '(char)127'):
            for start in ('area.setCursorPosition(3); ', 'area.setSelection(2,6); '):
                yield owner, typed, make + start + f"keys.add(area.getDefaultInputListener().keyTyped(new InputEvent(),{char})); " + done('keys.log+keys.edit(area)')
        maker = 'TextArea' if owner == AREA_KEYS else 'TextField'
        yield owner, f'<init>({AREA if owner == AREA_KEYS else FIELD})', make + f'var second=EditTrace.listen{maker}(area); area.setCursorPosition(1); second.keyDown(new InputEvent(),22); keys.add(second!=area.getDefaultInputListener()); ' + done('keys.log+keys.edit(area)')
    touch = area('"AB BA AB AAB\\nBAB A9"', 40, 40) + 'area.setOnscreenKeyboard(clip); var e=new InputEvent(); e.setListenerActor(area); var l=EditTrace.listenTextArea(area); '
    for x, y in ((0, 0), (9, 30), (22, 20), (80, 12), (14, -9), (14, 99)):
        yield AREA_KEYS, '<init>('+AREA+')', touch + f'l.touchDown(e,{x},{y},0,0); ' + done('keys.edit(area)+keys.area(area)')
        yield AREA_KEYS, '<init>('+AREA+')', touch + f'l.touchDown(e,4,33,0,0); l.touchDragged(e,{x},{y},0); l.touchUp(e,{x},{y},0,0); ' + done('keys.edit(area)+keys.area(area)')
        yield AREA_KEYS, '<init>('+AREA+')', touch + f'l.setTapCount(2); l.clicked(e,{x},{y}); ' + done('keys.edit(area)+keys.area(area)')
    for size in ('area.setSize(90,50); ', 'area.setWidth(21); ', 'area.setHeight(12); ', 'area.setText("B"); '):
        yield AREA, 'getLinesShowing()', area() + size + 'area.draw(batch,1); ' + done(STATE)


def native():
    make = HOST + 'var area=new TextField("AB",style); var next=new TextField("B",style); clip.end(); var keyboard=new NativeOnscreenKeyboard(); area.setOnscreenKeyboard(keyboard); '
    types = 'OnscreenKeyboardType.'
    show, base = f'show({FIELD})', done('keys.config()')
    for edit, method in (('', None), ('area.setPasswordMode(true); ', None), ('area.setMaxLength(7); ', None), ('area.setMessageText("hint"); ', None), ('area=new TextArea("A\\nB",style); ', None),
                         (f'area.setKeyboardType({types}NumberPad); ', 'setKeyboardType(com.badlogic.gdx.Input$OnscreenKeyboardType)'), (f'area.setKeyboardType({types}Email); area.setPasswordMode(true); ', 'setKeyboardType(com.badlogic.gdx.Input$OnscreenKeyboardType)'),
                         ('area.setPreventAutoCorrection(true); ', 'setPreventAutoCorrection(boolean)'), ('area.setAutocompleteOptions(new String[]{"AB","BA"}); ', 'setAutocompleteOptions(java.lang.String[])')):
        body = make.replace('clip.end(); ', '') + edit + 'clip.end(); keyboard.show(area); ' + base
        yield (NATIVE, show, body) if method is None else (FIELD, method, body)
        if method is None:
            yield KEYBOARD, show, body
    yield NATIVE, '<init>()', make + 'keyboard.show(area); keyboard.close(); ' + done('keys.log')
    yield NATIVE, 'close()', make + 'keyboard.close(); ' + done('keys.log')
    yield NATIVE, show, make + 'keys.opened=true; keyboard.show(area); ' + done('keys.log+keys.config()')
    for write in ('"BA",1,2', '" A B ",5,5', '"",0,0', '"ABBA",3,1'):
        for plain in ('true', 'false'):
            yield FIELD, 'setPreventAutoCorrection(boolean)', make + f'area.setPreventAutoCorrection({plain}); keyboard.show(area); keys.write({write}); ' + done('keys.edit(area)')
    for text in ('"12"', '"1A"', '""'):
        yield FILTER, f'acceptChar({FIELD},char)', make + f'area.setTextFieldFilter(new DigitsOnlyFilter()); keyboard.show(area); ' + done(f'keys.valid({text})')
    group = make + 'var viewTrace=new ViewTrace(); viewTrace.prepare(); var batch=trace.batch(new Color()); var s=new Stage(new FitViewport(120,80),batch); s.addActor(area); next.setPosition(0,-9); next.setOnscreenKeyboard(clip); '
    for more in ('s.addActor(next); ', ''):
        for confirm in ('true', 'false'):
            yield NATIVE, show, group + more + f'keyboard.show(area); keys.add(keys.finish({confirm})); keys.add(clip.shown==next); keys.add(s.getKeyboardFocus()==next); ' + done('keys.log')
    default = HOST + 'var area=new TextField("AB",style); clip.end(); var keyboard=new DefaultOnscreenKeyboard(); '
    yield DEFAULT, show, default + 'keyboard.show(area); ' + done('keys.log')
    yield DEFAULT, 'close()', default + 'keyboard.close(); ' + done('keys.log')
    script = FONT + 'var viewTrace=new ViewTrace(); viewTrace.prepare(); var app=new AppTrace(); app.stopAfter=1; app.run(new EditScript(app,{mode},font)); return app.log;'
    yield FIELD, 'setBlinkTime(float)', script.format(mode=0)
    yield FIELD, 'setBlinkTime(float)', script.format(mode=1)
    for mode in (2, 3, 4):
        yield CLICK, f'keyDown({EVENT},int)', script.format(mode=mode)
        yield CLICK, f'keyUp({EVENT},int)', script.format(mode=mode)


def flags():
    ctrl = HOST.split('var clip')[0]
    for code in (0, 113, 129, 130, 131):
        yield 'com.badlogic.gdx.scenes.scene2d.utils.UIUtils', 'ctrl(int)', f'return UIUtils.ctrl({code});'
        yield 'com.badlogic.gdx.scenes.scene2d.utils.UIUtils', 'ctrl()', ctrl + f'keys.hold(new int[]{{{code}}}); ' + done('UIUtils.ctrl()')


def fixtures():
    for part in (areas, presses, native, flags):
        yield from part()


def type_checks():
    for owner in (AREA, AREA_KEYS, CLICK, NATIVE, KEYBOARD):
        yield owner, '@type', f'edit{owner.replace("$", ".").split(".")[-1]}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'editCase{i}()'


def helpers(language):
    java = language == 'java'
    make = HOST + 'var area=new TextArea("A",style); var field=new TextField("A",style); clip.end(); '
    values = {'TextArea': ('area', 'field'), 'TextAreaListener': ('area.getDefaultInputListener()', 'field.getDefaultInputListener()'), 'TextFieldClickListener': ('field.getDefaultInputListener()', 'area'),
              'NativeOnscreenKeyboard': ('new NativeOnscreenKeyboard()', 'new DefaultOnscreenKeyboard()'), 'OnscreenKeyboard': ('new DefaultOnscreenKeyboard()', 'area')}
    for name, (value, other) in values.items():
        if java:
            yield f'static Object edit{name}Type() {{ {make} Object wide={value}; Object other={other}; var answer=wide instanceof {name} && !(other instanceof {name}); {END} return answer; }}\n'
        else:
            yield f'function edit{name}Type() {{ {ts(make)} const wide:unknown={value}; const other:unknown={other}; const answer=ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); {END} return answer; }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object editCase{i}() {{ {body} }}\n'
        else:
            text = ts(body)
            for kind in ('int', 'String'):
                while f'new {kind}[]{{' in text:
                    head, tail = text.split(f'new {kind}[]{{', 1)
                    items, tail = tail.split('}', 1)
                    text = f'{head}[{items}]{tail}'
            yield f'function editCase{i}():any {{ {text} }}\n'


JAVA = {
    'EditTrace': '''import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.Input;
import com.badlogic.gdx.backends.headless.mock.input.MockInput;
import com.badlogic.gdx.input.NativeInputConfiguration;
import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.ui.*;
import com.badlogic.gdx.scenes.scene2d.utils.*;
public class EditTrace {
    public String log = "";
    public boolean opened;
    private int[] held = new int[0];
    private NativeInputConfiguration config;
    private final Input saved = Gdx.input;
    public EditTrace() {
        Gdx.input = new MockInput() {
            public boolean isKeyPressed(int key) { for (int code : held) if (code == key && code != 0) return true; return false; }
            public void setOnscreenKeyboardVisible(boolean visible) { log += "visible " + visible + ";"; }
            public void openTextInputField(NativeInputConfiguration next) { log += "open;"; config = next; }
            public boolean isTextInputFieldOpened() { return opened; }
            public void closeTextInputField(boolean confirm) { log += "close " + confirm + ";"; }
            public void closeTextInputField(boolean confirm, NativeInputConfiguration.NativeInputCloseCallback callback) { log += "closing " + confirm + ";"; add(callback.onClose(confirm)); }
        };
    }
    public void close() { Gdx.input = saved; }
    public void hold(int[] codes) { held = codes; }
    public void add(boolean value) { log += value ? "+" : "-"; }
    public String show(float value) { return "" + Math.round(value * 100); }
    public String show(boolean value) { return value ? "+" : "-"; }
    /** Moving past an empty text leaves line -1, where libGDX cannot place the cursor. */
    public String area(TextArea area) {
        if (area.getCursorLine() < 0) return "line " + area.getCursorLine() + "/" + area.getCursorPosition();
        return area.getLines() + "/" + area.getLinesShowing() + "/" + area.getCursorLine() + "/" + area.getFirstLineShowing() + "/" + area.getCursorPosition() + "/" + show(area.getCursorX()) + "/" + show(area.getCursorY()) + show(area.newLineAtEnd());
    }
    /** Line breaks would split the answer of a probe. */
    public String text(String value) { return value.replace('\\n', '^').replace('\\r', '~'); }
    public String edit(TextField field) { return "[" + text(field.getText()) + "]" + field.getSelectionStart() + "," + field.getCursorPosition() + "<" + text(field.getSelection()) + ">"; }
    public EventListener refuse() { return new ChangeListener() { public void changed(ChangeEvent event, Actor actor) { event.cancel(); } }; }
    public String config() {
        var options = config.getAutoComplete();
        return config.getType() + "," + show(config.isPreventCorrection()) + show(config.isMultiLine()) + show(config.isMaskInput()) + show(config.isShowUnmaskButton()) + show(config.getValidator() != null) + config.getMaxLength() + config.getPlaceholder()
            + (options == null ? "none" : options.length + options[0]) + text(config.getTextInputWrapper().getText()) + config.getTextInputWrapper().getSelectionStart() + config.getTextInputWrapper().getSelectionEnd();
    }
    public void write(String text, int start, int end) { config.getTextInputWrapper().writeResults(text, start, end); }
    public boolean valid(String text) { return config.getValidator().validate(text); }
    public boolean finish(boolean confirm) { return config.getCloseCallback().onClose(confirm); }
    public static ClickListener listenTextArea(TextArea area) { return area.new TextAreaListener(); }
    public static ClickListener listenTextField(TextField field) { return field.new TextFieldClickListener(); }
}
''',
    'EditScript': '''import com.badlogic.gdx.graphics.Color;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.ui.TextField;
import com.badlogic.gdx.scenes.scene2d.utils.*;
import com.badlogic.gdx.utils.viewport.FitViewport;
/** Watches the blinking cursor and held keys while an application runs. */
public class EditScript implements AppStep {
    private final AppTrace trace; private final int mode; private final BitmapFont font; private final TextureTrace art = new TextureTrace();
    private TextField field; private Batch batch; private String seen; private boolean last; private int changes, cursors; private long start;
    public EditScript(AppTrace trace, int mode, BitmapFont font) { this.font = font; this.trace = trace; this.mode = mode; }
    private boolean blink() { cursors = 0; field.draw(batch, 1); return cursors > 0; }
    public void at(int frame) {
        if (frame == 0) {
            var style = new TextField.TextFieldStyle(font, Color.RED, null, null, null);
            style.cursor = new BaseDrawable() { public void draw(Batch batch, float x, float y, float width, float height) { cursors++; } };
            field = new TextField("AAAAAAAAAAAA", style);
            batch = art.batch(new Color());
            var stage = new Stage(new FitViewport(120, 80), batch);
            stage.addActor(field); stage.setKeyboardFocus(field);
            field.setBlinkTime(mode == 0 ? 0.03f : 60);
            TextField.keyRepeatInitialTime = 0.05f; TextField.keyRepeatTime = 0.02f;
            last = blink(); seen = "" + last;
            if (mode > 1) field.getDefaultInputListener().keyDown(new InputEvent(), 22);
            if (mode == 3) field.getDefaultInputListener().keyUp(new InputEvent(), 22);
            if (mode == 4) field.remove();
            start = System.nanoTime();
            return;
        }
        boolean shown = mode < 2 && blink();
        if (mode < 2 && shown != last) { last = shown; changes++; seen += "/" + shown; }
        boolean late = System.nanoTime() - start > 200000000L;
        if (mode == 0 ? changes == 3 : mode == 2 ? field.getCursorPosition() == 12 : late) {
            TextField.keyRepeatInitialTime = 0.4f; TextField.keyRepeatTime = 0.1f;
            trace.add(seen + "/" + field.getCursorPosition());
        }
    }
}
''',
}

TS = '''
const listenArea=(area:any)=>new TextAreaListener(area);
const listenField=(field:any)=>new TextFieldClickListener(field);
export class EditTrace {
    static listenTextArea=listenArea;
    static listenTextField=listenField;
    log=""; opened=false; held:number[]=[]; next:any=null; saved:any={};
    constructor(){
        const input=Gdx.input as any, trace=this;
        for(const name of ["isKeyPressed","setOnscreenKeyboardVisible","openTextInputField","isTextInputFieldOpened","closeTextInputField"]) this.saved[name]=input[name];
        input.isKeyPressed=(key:number)=>key!==0 && trace.held.indexOf(key)>=0;
        input.setOnscreenKeyboardVisible=(visible:boolean)=>{ trace.log+="visible "+visible+";"; };
        input.openTextInputField=(next:any)=>{ trace.log+="open;"; trace.next=next; };
        input.isTextInputFieldOpened=()=>trace.opened;
        input.closeTextInputField=(confirm:boolean,callback?:any)=>{
            trace.log+=(callback ? "closing " : "close ")+confirm+";";
            if(callback) trace.add(callback.onClose(confirm));
        };
    }
    close(){ const input=Gdx.input as any; for(const name of Object.keys(this.saved)) input[name]=this.saved[name]; }
    hold(codes:number[]){ this.held=codes; }
    add(value:boolean){ this.log+=value?"+":"-"; }
    show(value:number|boolean){ return typeof value==="boolean" ? (value?"+":"-") : ""+Math.round(value*100); }
    area(area:any){
        if(area.getCursorLine()<0) return "line "+area.getCursorLine()+"/"+area.getCursorPosition();
        return area.getLines()+"/"+area.getLinesShowing()+"/"+area.getCursorLine()+"/"+area.getFirstLineShowing()+"/"+area.getCursorPosition()+"/"+this.show(area.getCursorX())+"/"+this.show(area.getCursorY())+this.show(area.newLineAtEnd());
    }
    text(value:string){ return value.split("\\n").join("^").split("\\r").join("~"); }
    edit(field:any){ return "["+this.text(field.getText())+"]"+field.getSelectionStart()+","+field.getCursorPosition()+"<"+this.text(field.getSelection())+">"; }
    refuse(){ return {handle:(event:any)=>{ event.cancel(); return true; }}; }
    config(){
        const c=this.next, options=c.getAutoComplete(), wrap=c.getTextInputWrapper();
        return c.getType().toString()+","+this.show(c.isPreventCorrection())+this.show(c.isMultiLine())+this.show(c.isMaskInput())+this.show(c.isShowUnmaskButton())+this.show(c.getValidator()!=null)+c.getMaxLength()+c.getPlaceholder()
            +(options==null ? "none" : options.length+options[0])+this.text(wrap.getText())+wrap.getSelectionStart()+wrap.getSelectionEnd();
    }
    write(text:string,start:number,end:number){ this.next.getTextInputWrapper().writeResults(text,start,end); }
    valid(text:string){ return this.next.getValidator().validate(text); }
    finish(confirm:boolean){ return this.next.getCloseCallback().onClose(confirm); }
}
export class EditScript {
    art=new TextureTrace(); field:any=null; batch:any=null; seen=""; last=false; changes=0; cursors=0; start=0;
    constructor(public trace:AppTrace, public mode:number, public font:any){}
    blink(){ this.cursors=0; this.field.draw(this.batch,1); return this.cursors>0; }
    at(frame:number){
        const mode=this.mode, trace=this.trace, script=this;
        if(frame===0){
            const style=new TextFieldStyle(this.font,Color.RED,null,null,null);
            const cursor=new BaseDrawable() as any; cursor.draw=()=>{ script.cursors++; }; style.cursor=cursor;
            const field=new TextField("AAAAAAAAAAAA",style as any); this.field=field;
            this.batch=this.art.batch(new Color());
            const stage=new Stage(new FitViewport(120,80),this.batch);
            stage.addActor(field); stage.setKeyboardFocus(field);
            field.setBlinkTime(mode===0 ? 0.03 : 60);
            TextField.keyRepeatInitialTime=0.05; TextField.keyRepeatTime=0.02;
            this.last=this.blink(); this.seen=""+this.last;
            if(mode>1) field.getDefaultInputListener().keyDown(new InputEvent(),22);
            if(mode===3) field.getDefaultInputListener().keyUp(new InputEvent(),22);
            if(mode===4) field.remove();
            this.start=Date.now();
            return;
        }
        const shown=mode<2 && this.blink();
        if(mode<2 && shown!==this.last){ this.last=shown; this.changes++; this.seen+="/"+shown; }
        const late=Date.now()-this.start>200;
        if(mode===0 ? this.changes===3 : mode===2 ? this.field.getCursorPosition()===12 : late){
            TextField.keyRepeatInitialTime=0.4; TextField.keyRepeatTime=0.1;
            trace.add(this.seen+"/"+this.field.getCursorPosition());
        }
    }
}
'''


def imports(directory):
    directory = Path(directory)
    for name, source in JAVA.items():
        (directory/f'fixture/{name}.java').write_text('package probes;\n' + source)
    module = f'{ROOT}/modules/gdx'
    (directory/'edit.ts').write_text(f'import {{Gdx, FitViewport}} from "{module}/game.c";\nimport {{Color}} from "{module}/color.c";\n'
                                     f'import {{Stage, InputEvent, TextField, TextAreaListener, TextFieldClickListener}} from "{module}/scene.c";\n'
                                     f'import {{BaseDrawable, TextFieldStyle}} from "{module}/records.c";\n'
                                     'import {AppTrace} from "./app-trace.ts";\nimport {TextureTrace} from "./textures.ts";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.writelines(f'probes.{name} edit.ts\n' for name in JAVA)
    return (''.join(f'import probes.{name};\n' for name in JAVA) + ''.join(f'import {owner.replace("$", ".")};\n' for owner, _ in IMPORTS),
            'import {EditTrace, EditScript} from "./edit.ts";\n')
