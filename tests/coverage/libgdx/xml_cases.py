"""Mutable XmlReader elements compared with the 1.14.2 JVM implementation."""

OWNER = 'com.badlogic.gdx.utils.XmlReader$Element'
IMPORTS = [(OWNER.replace('$', '.'), 'records.c')]
S = 'java.lang.String'
ROOT = 'var r = new Element("root",null); '
TREE = (ROOT + 'var a = new Element("entry",null); var b = new Element("entry",r); '
        'var c = new Element("leaf",null); r.addChild(a); r.addChild(b); a.addChild(c); '
        'a.setText("42"); b.setText("-12"); c.setText("true"); ')


def attempt(body):
    return 'try { ' + body + ' } catch (Exception ex) { return "error"; }'


def accessors():
    for suffix, typ, default in [('', S, '"missing"'), ('Int', 'int', '19'),
                                 ('Float', 'float', '-1.25f'), ('Boolean', 'boolean', 'true')]:
        for attr in ('', 'Attribute'):
            method = 'get' + suffix + attr
            for with_default in (False, True):
                sig = method + '(' + S + (',' + typ if with_default else '') + ')'
                call = f'r.{method}("entry"' + (',' + default if with_default else '') + ')'
                check = 'return ' + call + (' ? 1 : 0' if suffix == 'Boolean' else '') + ';'
                for setup in (ROOT, TREE, TREE + 'a.setText(null); '):
                    yield sig, setup + attempt(check)
                for value in ('-9', '3.5', 'tRuE', '2147483648', 'bad', '0x1.2p2'):
                    yield sig, TREE + f'r.setAttribute("entry","{value}"); ' + attempt(check)


def edits():
    for sig, expr in [(f'<init>({S},{OWNER})', 'r.getName()'), ('getName()', 'r.getName()'),
                      ('getAttributes()', 'r.getAttributes() == null ? 1 : 0'),
                      ('getChildren()', 'r.getChildren() == null ? 1 : 0'),
                      ('getText()', 'r.getText() == null ? 1 : 0'), ('getParent()', 'r.getParent() == null ? 1 : 0'),
                      ('getChildCount()', 'r.getChildCount()'), (f'hasAttribute({S})', 'r.hasAttribute("code") ? 1 : 0')]:
        yield sig, ROOT + f'return {expr};'
    yield f'<init>({S},{OWNER})', ROOT + 'var e = new Element("x",r); return e.getParent() == r && r.getChildCount() == 0 ? 1 : 0;'
    yield f'addChild({OWNER})', TREE + 'return a.getParent() == r ? r.getChildCount() : -1;'
    yield 'getChildCount()', TREE + 'return r.getChildCount();'
    yield 'getParent()', TREE + 'return c.getParent() == a ? 1 : 0;'
    yield 'getText()', TREE + 'return c.getText();'
    yield f'setText({S})', TREE + 'c.setText("névé"); return c.getText();'
    attrs = ROOT + 'r.setAttribute("code","1"); '
    yield f'setAttribute({S},{S})', attrs + 'r.setAttribute("code","2"); return r.getAttribute("code");'
    yield f'hasAttribute({S})', attrs + 'return r.hasAttribute("code") ? 1 : 0;'
    yield 'getAttributes()', attrs + 'var map = r.getAttributes(); if (map == null) return -1; map.put("age","9"); return r.getIntAttribute("age");'
    yield 'getChildren()', TREE + 'var kids = r.getChildren(); if (kids == null) return -1; kids.removeIndex(0); return r.getChild(0).getText();'
    for idx in (-1, 0, 1, 2):
        yield 'getChild(int)', TREE + attempt(f'return r.getChild({idx}).getText();')
    for key in ('entry','leaf','missing'):
        for deep in ('','Recursive'):
            yield f'hasChild{deep}({S})', TREE + f'return r.hasChild{deep}("{key}") ? 1 : 0;'
            yield f'getChildByName{deep}({S})', TREE + f'var child = r.getChildByName{deep}("{key}"); return child == null ? "absent" : child.getText();'
            method = 'getChildrenByName' + ('Recursively' if deep else '')
            state = TREE + 'c.addChild(new Element("entry",c)); ' + f'var matches = r.{method}("{key}"); '
            yield f'{method}({S})', state + 'return matches.size;'
            if key == 'entry':
                yield f'{method}({S})', state + 'return matches.get(1) == b ? 1 : 0;'
    for sig, edit in [('remove()', 'a.remove()'), ('removeChild(int)', 'r.removeChild(0)'),
                      (f'removeChild({OWNER})', 'r.removeChild(a)'), (f'removeChild({OWNER})', 'r.removeChild(c)'),
                      (f'replaceChild({OWNER},{OWNER})', 'r.replaceChild(a,d)')]:
        for check in ('r.getChildCount()', 'r.getChild(0).getName()', 'a.getParent() == null ? 1 : 0',
                      'c.getParent() == a ? 1 : 0', 'd.getParent() == r ? 1 : 0'):
            yield sig, TREE + f'var d = new Element("new",null); {edit}; return {check};'
    yield 'remove()', ROOT + attempt('r.remove(); return 0;')
    yield f'replaceChild({OWNER},{OWNER})', TREE + attempt('r.replaceChild(c,b); return 0;')
    yield 'removeChild(int)', TREE + attempt('r.removeChild(3); return 0;')
    for indent in ('','..'):
        sig = f'toString({S})' if indent else 'toString()'
        call = 'r.toString("..")' if indent else 'r.toString()'
        yield sig, ROOT + f'return {call};'
        yield sig, attrs + f'return {call};'
        for tree in (TREE,TREE + 'r.removeChild(a); r.removeChild(b); '):
            yield sig, tree + f'return {call}.replaceAll("\\n","|").replaceAll("\\t","_");'


def fixtures():
    for sig, body in (*accessors(), *edits()):
        yield OWNER, sig, body


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'xmlCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object xmlCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('var ', 'const ').replace('catch (Exception ex)', 'catch (ex)')
            body = body.replace('-1.25f','-1.25')
            yield f'function xmlCase{i}() {{ {body} }}\n'
