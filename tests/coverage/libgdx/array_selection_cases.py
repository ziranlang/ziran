"""Drive libGDX ArraySelection with key transitions and live array edits."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SELECTION = 'com.badlogic.gdx.scenes.scene2d.utils.Selection'
OWNER = 'com.badlogic.gdx.scenes.scene2d.utils.ArraySelection'
START = ('var v = new Array<String>(); v.add("a"); v.add("b"); v.add("c"); v.add("d"); '
         'var s = new ArraySelection<String>(v); ')


def fixtures():
    yield '<init>(com.badlogic.gdx.utils.Array)', START + 'return s.getRangeSelect() && s.isEmpty();'
    for enabled in ('true', 'false'):
        setup = START + f's.setRangeSelect({enabled}); '
        yield 'getRangeSelect()', setup + 'return s.getRangeSelect();'
        yield 'setRangeSelect(boolean)', setup + 's.validate(); return s.getRangeSelect();'
        for choice in ('', 's.add("b");', 's.add("a"); s.add("b"); s.add("z");'):
            for edit in ('v.clear();', 'v.removeIndex(1);', 'v.removeIndex(0);', 'v.add("z");'):
                run = START + f's.setRequired({enabled}); ' + choice + edit + 's.validate(); '
                for result in ('toString()', 'getLastSelected()'):
                    yield 'validate()', run + f'return s.{result};'
    for first, last in [('a', 'c'), ('d', 'b'), ('b', 'b')]:
        for shift, ctrl in [(59, 129), (60, 130)]:
            for extra in ('', 's.setRangeSelect(false);', 's.setDisabled(true);',
                          's.setMultiple(false);', 's.add("c");', 's.validate();',
                          f'keys.key({ctrl},true);', 'var actor = new Actor(); actor.addListener(new CancelChanges()); s.setActor(actor);'):
                setup = START + 'var keys = new KeyTrace(); s.setMultiple(true); '
                run = setup + f's.choose("{first}"); keys.key({shift},true); ' + extra
                run += f's.choose("{last}"); keys.key({shift},false); keys.close(); '
                yield 'choose(java.lang.Object)', run + 'return s.toString();'
    yield 'choose(java.lang.Object)', START + 'try { s.choose(null); } catch (Exception e) { return e.getMessage(); } return "accepted";'


def type_checks():
    for name, owner in [('Selection', SELECTION), ('ArraySelection', OWNER)]:
        yield owner, '@type', f'arraySelectionIdentity{name}()'


def cases():
    yield from type_checks()
    for index, (method, _) in enumerate(fixtures()):
        yield OWNER, method, f'arraySelectionCase{index}()'


def helpers(language):
    for name in ('Selection', 'ArraySelection'):
        if language == 'java':
            yield (f'static Object arraySelectionIdentity{name}() {{ {START} Object wide=s; Object other=v; '
                   f'if (!(wide instanceof {name}) || other instanceof {name}) return false; '
                   f'var alias=({name}<String>)wide; alias.add("c"); return s.contains("c"); }}\n')
        else:
            start = START.replace('new Array<', 'new GdxArray<').replace('<String>', '<string>')
            yield (f'function arraySelectionIdentity{name}() {{ {start} const wide:unknown=s; '
                   f'if (!ClassReflection.isInstance({name},wide) || ClassReflection.isInstance({name},v)) return false; '
                   f'const alias=wide as {name}<string>; alias.add("c"); return s.contains("c"); }}\n')
    for index, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object arraySelectionCase{index}() {{ {body} }}\n'
        else:
            body = body.replace('new Array<', 'new GdxArray<').replace('<String>', '<string>')
            body = body.replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')
            body = body.replace('catch (Exception e)', 'catch (e)').replace('e.getMessage()', '(e as Error).message')
            yield f'function arraySelectionCase{index}() {{ {body} }}\n'


def imports(directory):
    directory = Path(directory)
    (directory / 'fixture').mkdir(exist_ok=True)
    (directory / 'fixture/KeyTrace.java').write_text('''package probes;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.Input;
import java.lang.reflect.Proxy;
import java.util.HashSet;
public class KeyTrace {
    private final Input saved = Gdx.input;
    private final HashSet<Integer> pressed = new HashSet<>();
    public KeyTrace() {
        Gdx.input = (Input)Proxy.newProxyInstance(Input.class.getClassLoader(), new Class<?>[]{Input.class},
            (proxy, method, args) -> {
                if (method.getName().equals("isKeyPressed")) return pressed.contains(args[0]);
                return method.invoke(saved, args);
            });
    }
    public void key(int code, boolean down) { if (down) pressed.add(code); else pressed.remove(code); }
    public void close() { Gdx.input = saved; }
}
''')
    (directory / 'keys.ts').write_text(f'import {{createApplication, Game}} from "{ROOT}/modules/gdx/game.c";\n' + '''
export class KeyTrace {
    host = createApplication(new Game());
    key(code:number, down:boolean) { this.host.key(code,down); }
    close() { this.host.dispose(); }
}
''')
    with (directory / 'java.bindings').open('a') as bindings:
        bindings.write('probes.KeyTrace keys.ts\n')
    return f'import probes.KeyTrace;\nimport {OWNER};\n', 'import {KeyTrace} from "./keys.ts";\n'
