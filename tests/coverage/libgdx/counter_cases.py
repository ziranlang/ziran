"""Exercise libGDX rolling statistics with partially filled and wrapped windows."""


def fixtures():
    window = 'WindowedMean w = new WindowedMean(3); '
    partial = window + 'w.addValue(4); w.addValue(8); '
    full = partial + 'w.addValue(-3); '
    wrapped = full + 'w.addValue(7); w.addValue(-5); '
    yield 'WindowedMean', '<init>(int)', window + 'return w.getWindowSize();'
    yield 'WindowedMean', '<init>(int)', (
        'try { new WindowedMean(-1); return -1; } catch (Exception e) { return 1; }')
    yield 'WindowedMean', 'addValue(float)', wrapped + 'return w.getOldest() * 10 + w.getLatest();'
    yield 'WindowedMean', 'addValue(float)', (
        'WindowedMean w = new WindowedMean(0); '
        'try { w.addValue(8); return -1; } catch (Exception e) { return w.getValueCount(); }')
    yield 'WindowedMean', 'getMean()', full + 'float old = w.getMean(); w.addValue(9); return old + w.getMean();'
    yield 'WindowedMean', 'getHighest()', (
        window + 'w.addValue(-2); w.addValue(-3); w.addValue(-4); return w.getHighest() > 0 ? 1 : 0;')
    yield 'WindowedMean', 'clear()', wrapped + (
        'w.clear(); w.addValue(9); return w.getMean() + w.getOldest() + w.getLowest() + w.getValueCount();')
    for state in [window, partial, full, wrapped]:
        for method in ['getValueCount', 'getWindowSize', 'getMean', 'getLatest', 'getOldest',
                       'standardDeviation', 'getLowest', 'getHighest']:
            yield 'WindowedMean', method + '()', state + f'return w.{method}();'
        yield 'WindowedMean', 'hasEnoughData()', state + 'return w.hasEnoughData() ? 1 : 0;'
        yield 'WindowedMean', 'getWindowValues()', state + 'return w.getWindowValues().length;'
    yield 'WindowedMean', 'getWindowValues()', wrapped + (
        'float[] copy = w.getWindowValues(); copy[0] = 99; '
        'return w.getOldest() * 100 + copy[1] * 10 + copy[2];')
    for size in [0, 1, 3]:
        create = f'FloatCounter c = new FloatCounter({size}); '
        yield 'FloatCounter', '<init>(int)', create + 'return c.mean == null ? 0 : c.mean.getWindowSize();'
        data = create + 'c.put(7); c.put(-3); '
        yield 'FloatCounter', 'put(float)', data + 'return c.value;'
        data += 'c.put(2); c.put(19); c.put(-11); '
        for state in (create, create + 'c.put(-7); ', data, data + 'c.reset(); ',
                      data + 'c.count = 99; c.total = -2; c.latest = 41; '):
            yield 'FloatCounter', 'toString()', state + 'return c.toString();'
        for field in ['count', 'total', 'min', 'max', 'average', 'latest', 'value']:
            yield 'FloatCounter', field, data + f'return c.{field};'
        yield 'FloatCounter', 'mean', data + 'return c.mean == null ? 0 : c.mean.getOldest();'
        yield 'FloatCounter', 'reset()', data + (
            'c.reset(); c.put(8); return c.count + c.total + c.average + c.latest + c.value;')
    yield 'FloatCounter', 'mean', data + (
        'if (c.mean == null) return -1; c.mean.clear(); c.put(4); return c.value;')
    yield 'FloatCounter', 'count', data + 'c.count = 9; c.total = 30; c.put(10); return c.average;'


def helpers(language):
    for index, (_, signature, body) in enumerate(fixtures()):
        if language == 'java':
            result = 'String' if signature == 'toString()' else 'double'
            yield f'static {result} counterCase{index}() {{ {body} }}\n'
        else:
            for kind in ['WindowedMean', 'FloatCounter', 'float[]', 'float']:
                body = body.replace(kind + ' ', 'let ')
            body = body.replace('catch (Exception e)', 'catch (e)')
            result = 'string' if signature == 'toString()' else 'number'
            yield f'function counterCase{index}(): {result} {{ {body} }}\n'


def cases():
    for index, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'counterCase{index}()'
