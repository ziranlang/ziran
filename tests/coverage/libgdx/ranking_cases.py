"""Observe stable sorting, ranked selection and the resulting element order."""
import re

PACKAGE = 'com.badlogic.gdx.utils.'
ARRAY = PACKAGE + 'Array'
SORT = PACKAGE + 'Sort'
SELECT = PACKAGE + 'Select'
QUICK = PACKAGE + 'QuickSelect'
COMPARATOR = 'java.util.Comparator'
RAW = 'java.lang.Object[]'


def fixtures():
    for name in ('Sort', 'Select'):
        yield PACKAGE + name, '<init>()', f'return new {name}() != new {name}();'
        yield PACKAGE + name, 'instance()', f'return {name}.instance() == {name}.instance();'
    yield QUICK, '<init>()', 'return new QuickSelect<String>() != new QuickSelect<String>();'
    values = ('"four"', '"aa"', '"zero"', '"b"', '"ccc"', '"five!"', '"dd"')
    raw = 'var a = new String[]{' + ', '.join((*values, '"spare"')) + '}; '
    wrapped = 'var a = new Array<String>(true, 10); ' + ''.join(f'a.add({x}); ' for x in values)
    text = 'return ""' + ''.join(f' + "|" + a[{i}]' for i in range(8)) + ';'
    for order in ('x.length() - y.length()', 'y.length() - x.length()'):
        comparator = f'java.util.Comparator<String> c = (x, y) -> {order}; '
        for params, args in (('', ''), (',int,int', ', 1, 6'), (',int,int', ', 2, 2'),
                             (',' + COMPARATOR, ', c'), (',' + COMPARATOR + ',int,int', ', c, 2, 7')):
            signature = f'sort({RAW}{params})'
            yield SORT, signature, comparator + raw + f'Sort.instance().sort(a{args}); ' + text
        for params, args in (('', ''), (',' + COMPARATOR, ', c')):
            yield SORT, f'sort({ARRAY}{params})', comparator + wrapped + f'new Sort().sort(a{args}); return a.toString();'
        yield ARRAY, f'sort({COMPARATOR})', comparator + wrapped + 'a.sort(c); return a.toString();'
        for rank in (1, 2, 3, 4, 6, 7):
            for method in ('selectRanked', 'selectRankedIndex'):
                body = comparator + wrapped + f'var result = a.{method}(c, {rank}); '
                yield ARRAY, f'{method}({COMPARATOR},int)', body + 'return result;'
                yield ARRAY, f'{method}({COMPARATOR},int)', body + 'return a.toString();'
            for owner, method, create in ((QUICK, 'select', 'new QuickSelect<String>()'),
                                          (SELECT, 'select', 'Select.instance()'),
                                          (SELECT, 'selectIndex', 'new Select()')):
                call = f'{create}.{method}(a, c, {rank}, 7)'
                signature = f'{method}({RAW},{COMPARATOR},int,int)'
                yield owner, signature, comparator + raw + 'return ' + call + ';'
                yield owner, signature, comparator + raw + call + '; ' + text
    for lo, hi in ((-1, 3), (0, 9), (3, 2)):
        yield SORT, f'sort({RAW},int,int)', raw + (
            f'try {{ Sort.instance().sort(a, {lo}, {hi}); return false; }} catch (Exception e) {{ return true; }}')
    for rank in (0, -1, 8):
        for method in ('selectRanked', 'selectRankedIndex'):
            yield ARRAY, f'{method}({COMPARATOR},int)', comparator + wrapped + (
                f'try {{ a.{method}(c, {rank}); return false; }} catch (Exception e) {{ return true; }}')
    for rank, size in ((1, 0), (8, 7)):
        yield SELECT, f'selectIndex({RAW},{COMPARATOR},int,int)', comparator + raw + (
            f'try {{ Select.instance().selectIndex(a, c, {rank}, {size}); return false; }} '
            'catch (Exception e) { return true; }')


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object rankingCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('java.util.Comparator<String> c', 'const c').replace(' -> ', ' => ')
            body = body.replace('(x, y)', '(x: string, y: string)').replace('.length()', '.length')
            body = re.sub(r'new String\[\]\{(.*?)\}', r'[\1]', body).replace('var ', 'const ')
            body = body.replace('new Array<String>', 'new GdxArray<string>').replace('QuickSelect<String>', 'QuickSelect<string>')
            body = body.replace('catch (Exception e)', 'catch (e)')
            yield f'function rankingCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'rankingCase{i}()'
