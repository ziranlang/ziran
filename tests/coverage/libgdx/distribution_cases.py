"""libGDX weighted choices, including search ties and stale frequencies."""
import re


def fixtures():
    empty = 'var d = new CumulativeDistribution<Object>(); '
    yield '<init>()', empty + 'return d.size();'
    yield 'add(java.lang.Object)', empty + 'd.add("x"); return d.getInterval(0);'
    yield 'add(java.lang.Object,float)', empty + 'd.add("x", -1.25f); return d.getInterval(0);'
    yield 'getValue(int)', empty + 'd.add(null); return d.getValue(0) == null;'
    grown = empty + ''.join(f'd.add("item{i}", {i}); ' for i in range(22))
    yield 'size()', grown + 'return d.size();'
    yield 'clear()', grown + 'd.clear(); return d.size();'
    yield 'clear()', grown + 'd.clear(); d.add("new"); d.generateUniform(); return d.value(0.8f);'
    for i in (0, 9, 10, 16, 17, 21):
        yield 'getValue(int)', grown + f'return d.getValue({i});'
        yield 'getInterval(int)', grown + f'return d.getInterval({i});'
    distinct = empty + ('var a = new Vector2(2, 3); var b = new Vector2(2, 3); '
                        'd.add(a, 4); d.add(b, 5); d.add(b, 6); ')
    for obj in ('a', 'b', 'new Vector2(2, 3)'):
        for i in range(3):
            yield 'setInterval(java.lang.Object,float)', distinct + f'd.setInterval({obj}, 7); return d.getInterval({i});'
    yield 'getValue(int)', distinct + 'return d.getValue(1) == b;'
    yield 'setInterval(java.lang.Object,float)', empty + 'd.add(null); d.setInterval(null, 8); return d.getInterval(0);'
    weighted = empty + 'd.add("a", 1); d.add("b", 2); d.add("c", 1); '
    for i in range(3):
        yield 'setInterval(int,float)', weighted + f'd.setInterval({i}, 3.25f); return d.getInterval({i});'
    changed = weighted + 'd.generateNormalized(); d.setInterval(0, 99); '
    yield 'setInterval(int,float)', changed + 'return d.value(0.6f);'
    yield 'generateNormalized()', changed + 'd.generateNormalized(); return d.value(0.6f);'
    for weights in ((1, 2, 1), (0, 0, 0), (1, 0, 3, 0), (5,), (1, -2, 3), (1, 1, 1, 1, 1, 1)):
        init = empty + ''.join(f'd.add("item{i}", {w}); ' for i, w in enumerate(weights))
        for method in ('generate', 'generateNormalized', 'generateUniform'):
            start = init + f'd.{method}(); '
            for i in range(len(weights)):
                yield method + '()', start + f'return d.getInterval({i});'
            for p in ('-0.1f', '0', '0.24999999f', '0.25f', '0.25000003f', '0.5f', '0.74999f', '0.75f', '0.99f', '1', '2.5f', '4', '8'):
                sample = f'try {{ return d.value({p}); }} catch (Exception e) {{ return "outside"; }}'
                yield method + '()' if p in ('0.5f', '0.99f', '2.5f') else 'value(float)', start + sample
    for seed in (-91, 0, 1, 43, 1001, 12345):
        start = weighted + f'd.generateNormalized(); MathUtils.random.setSeed({seed}); '
        yield 'value()', start + 'return d.value();'
        yield 'value()', start + 'd.value(); return d.value();'
        yield 'value()', start + 'd.value(); return "draw=" + MathUtils.random.nextInt();'
    for method, action in (('getValue(int)', 'd.getValue(-1)'), ('getInterval(int)', 'd.getInterval(10)'),
                           ('setInterval(int,float)', 'd.setInterval(1, 1)'), ('value(float)', 'd.value(0.5f)')):
        yield method, empty + 'try { ' + action + '; return false; } catch (Exception e) { return true; }'


def helpers(language):
    for i, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object distributionCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            body = body.replace('Distribution<Object>', 'Distribution').replace('catch (Exception e)', 'catch (e)')
            yield f'function distributionCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (method, _) in enumerate(fixtures()):
        yield 'CumulativeDistribution', method, f'distributionCase{i}()'
