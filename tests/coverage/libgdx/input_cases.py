"""Onscreen input configuration, callback ownership and validation."""
import re

PKG = 'com.badlogic.gdx.'
OWNER = PKG + 'input.NativeInputConfiguration'
TYPE = PKG + 'Input$OnscreenKeyboardType'
WRAPPER = PKG + 'input.TextInputWrapper'
VALIDATOR = PKG + 'Input$InputStringValidator'
CLOSE = OWNER + '$NativeInputCloseCallback'
S = 'java.lang.String'
CLASSES = (OWNER, WRAPPER, VALIDATOR, CLOSE)
IMPORTS = [(name.replace('$', '.'), 'records.c') for name in CLASSES] + [(TYPE.replace('$', '.'), 'contracts.c')]
NEW = 'var cfg = new NativeInputConfiguration(); '


def fixtures():
    for field, typ, value in [('Type', TYPE, 'OnscreenKeyboardType.Email'), ('MaxLength', 'int', '17'),
                              ('Placeholder', S, '"名"'), ('AutoComplete', S+'[]', 'new String[]{"one","two"}'),
                              ('TextInputWrapper', WRAPPER, 'new InputBuffer()'),
                              ('Validator', VALIDATOR, 'new InputCheck()'), ('CloseCallback', CLOSE, 'new InputClose()'),
                              *((name, 'boolean', 'true') for name in ('MultiLine','MaskInput','ShowUnmaskButton','PreventCorrection'))]:
        getter = ('is' if typ == 'boolean' else 'get') + field + '()'
        call = 'cfg.' + getter
        default = call if typ in ('int',S) else call + ' ? 1 : 0' if typ == 'boolean' else call + ' == null ? 1 : 0'
        yield OWNER, '<init>()', NEW + f'return {default};'
        yield OWNER, getter, NEW + f'return {default};'
        setter = f'set{field}({typ})'
        state = NEW + f'var value = {value}; var result = cfg.set{field}(value); '
        yield OWNER, setter, state + 'return result == cfg ? 1 : 0;'
        for sig in (setter, getter):
            yield OWNER, sig, state + f'return {call} == value ? 1 : 0;'
        if typ not in ('int','boolean'):
            yield OWNER, setter, state + f'cfg.set{field}(null); return {call} == null ? 1 : 0;'
    for name in ('Default','NumberPad','PhonePad','Email','Password','URI'):
        yield OWNER, 'getType()', NEW + f'cfg.setType(OnscreenKeyboardType.{name}); var t = cfg.getType(); return t == null ? -1 : t.ordinal();'
    for confirm in ('true','false'):
        for setup in ('', 'cfg.setCloseCallback(new InputClose()); '):
            sig = 'getCloseCallback()' if setup else 'onClose(boolean)'
            yield OWNER if setup else CLOSE, sig, NEW + setup + 'var callback = cfg.getCloseCallback(); if (callback == null) return -1; ' + f'return callback.onClose({confirm}) ? 1 : 0;'
    yield OWNER, 'getAutoComplete()', NEW + 'var options = new String[]{"a","b"}; cfg.setAutoComplete(options); options[0] = "edit"; var values = cfg.getAutoComplete(); return values == null ? "missing" : values[0];'
    yield OWNER, 'getTextInputWrapper()', NEW + 'cfg.setTextInputWrapper(new InputBuffer()); var text = cfg.getTextInputWrapper(); if (text == null) return -1; text.writeResults("score",1,4); return text.getText();'
    yield OWNER, 'getValidator()', NEW + 'cfg.setValidator(new InputCheck()); var check = cfg.getValidator(); if (check == null) return -1; return check.validate("abcd") ? 1 : 0;'
    for text in ('abcd', ''):
        yield 'com.badlogic.gdx.Input$InputStringValidator', 'validate(java.lang.String)', NEW + f'cfg.setValidator(new InputCheck()); var check = cfg.getValidator(); if (check == null) return -1; return check.validate("{text}") ? 1 : 0;'
    complete = 'cfg.setAutoComplete(new String[]{"x"}); '
    for prefix in ('','cfg.setTextInputWrapper(new InputBuffer()); '):
        for edit in ('','cfg.setType(null); ', 'cfg.setShowUnmaskButton(true); ',
                     'cfg.setShowUnmaskButton(true).setMaskInput(true); ', 'cfg.setPlaceholder(null); ',
                     complete, complete + 'cfg.setType(OnscreenKeyboardType.PhonePad); ',
                     complete + 'cfg.setMultiLine(true); ', 'cfg.setCloseCallback(null); ',
                     complete + 'cfg.setMultiLine(true).setCloseCallback(null); '):
            yield OWNER, 'validate()', NEW + prefix + edit + 'try { cfg.validate(); return "ok"; } catch (IllegalArgumentException ex) { return ex.getMessage(); }'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'inputCase{i}()'


def helpers(language):
    if language == 'java':
        yield '''static class InputBuffer implements TextInputWrapper {
    String text = ""; int start; int end;
    public String getText() {return text;}
    public int getSelectionStart() {return start;}
    public int getSelectionEnd() {return end;}
    public void writeResults(String value, int a, int b) {text=value; start=a; end=b;}
}
static class InputClose implements NativeInputCloseCallback {public boolean onClose(boolean confirm) {return confirm;}}
static class InputCheck implements InputStringValidator {public boolean validate(String value) {return value.length()>2;}}
'''
    else:
        yield '''class InputBuffer {
    text = ""; start = 0; end = 0;
    getText() {return this.text;}
    getSelectionStart() {return this.start;}
    getSelectionEnd() {return this.end;}
    writeResults(value: string, a: number, b: number) {this.text=value; this.start=a; this.end=b;}
}
class InputClose {onClose(confirm: boolean) {return confirm;}}
class InputCheck {validate(value: string) {return value.length>2;}}
'''
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object inputCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new String\[\]\{([^}]*)\}', r'[\1]', body)
            body = body.replace('var ', 'const ').replace('catch (IllegalArgumentException ex)', 'catch (ex)')
            body = body.replace('ex.getMessage()', '(ex as { message: string }).message')
            yield f'function inputCase{i}() {{ {body} }}\n'
