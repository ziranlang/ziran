"""Exercise ButtonGroup membership, limits and the order of live checked items."""
from button_cases import OWNER as BUTTON

GROUP = BUTTON + 'Group'
BUTTONS = 'var a=new Button(); var b=new Button(); var c=new Button(); '
EMPTY = BUTTONS + 'var g=new ButtonGroup<Button>(); '
START = EMPTY + 'g.add(a,b,c); '
SELECT = 'b.setChecked(true); c.setChecked(true); '


def fixtures():
    yield GROUP, '<init>()', EMPTY + 'g.add(a); return a.isChecked();'
    for pre in ('', 'b.setChecked(true); ', 'a.setChecked(true); c.setChecked(true); '):
        yield GROUP, f'<init>({BUTTON}[])', BUTTONS + pre + 'var g=new ButtonGroup<Button>(a,b,c); return g.getCheckedIndex();'
    for edit in ('', 'g.remove(a); ', 'g.clear(); '):
        yield BUTTON, 'getButtonGroup()', START + edit + 'return a.getButtonGroup()==g;'
    for method, edit, result in [
            (f'add({BUTTON})', 'g.add(a); g.add(b);', 'a.isChecked() && !b.isChecked()'),
            (f'add({BUTTON}[])', 'g.add(a,b,c);', 'g.getButtons().get(2)==c'),
            (f'remove({BUTTON})', 'g.add(a,b,c); g.remove(a);', 'g.getCheckedIndex()'),
            (f'remove({BUTTON}[])', 'g.add(a,b,c); g.remove(a,c);', 'g.getButtons().get(0)==b'),
            ('clear()', 'g.add(a,b); g.clear();', 'g.getButtons().size+g.getAllChecked().size'),
            ('uncheckAll()', 'g.add(a,b); g.uncheckAll();', '!a.isChecked() && g.getChecked()==null'),
            ('getButtons()', 'var items=g.getButtons(); g.add(a,b,c); g.remove(b);', 'items.size'),
            ('getAllChecked()', 'var items=g.getAllChecked(); g.add(a,b,c); b.toggle();', 'items.get(0)==b')]:
        yield GROUP, method, EMPTY + edit + ' return ' + result + ';'
    for limit in (0, 1, 2, -1):
        for last in ('true', 'false'):
            run = START + f'g.setMaxCheckCount({limit}); g.setUncheckLast({last}); ' + SELECT
            for method, result in [('setMaxCheckCount(int)', 'g.getAllChecked().size'),
                                   ('setUncheckLast(boolean)', 'c.isChecked()'),
                                   ('getCheckedIndex()', 'g.getCheckedIndex()'),
                                   ('getChecked()', 'g.getChecked()==a')]:
                yield GROUP, method, run + 'return ' + result + ';'
    for count in (0, 1, 2, 3):
        yield GROUP, 'setMinCheckCount(int)', EMPTY + f'g.setMinCheckCount({count}); g.setMaxCheckCount(3); g.add(a,b,c); a.toggle(); return g.getAllChecked().size;'


def type_checks():
    yield GROUP, '@type', 'buttonGroupType()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'buttonGroupCase{i}()'


def helpers(language):
    if language == 'java':
        yield (f'static Object buttonGroupType() {{ {EMPTY} Object wide=g; Object other=b; '
               'if (!(wide instanceof ButtonGroup) || other instanceof ButtonGroup) return false; '
               'var alias=(ButtonGroup<Button>)wide; alias.add(a); return g.getChecked()==a; }\n')
    else:
        yield (f'function buttonGroupType() {{ {EMPTY} const wide:unknown=g; '
               'if (!ClassReflection.isInstance(ButtonGroup,wide) || ClassReflection.isInstance(ButtonGroup,b)) return false; '
               'const alias=wide as ButtonGroup<Button>; alias.add(a); return g.getChecked()==a; }\n')
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object buttonGroupCase{i}() {{ {body} }}\n'
        else:
            yield f'function buttonGroupCase{i}() {{ {body} }}\n'
