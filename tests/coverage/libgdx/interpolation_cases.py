"""Evaluate curves in ordinary clients, including aliases and mutable bounce data."""

DIRECTIONS = ('', 'In', 'Out')
FAMILIES = {
    'Pow': ('int', '6'),
    'Exp': ('float,float', '3,4.5f'),
    'Swing': ('float', '0.75f'),
    'Elastic': ('float,float,int,float', '3,5,4,1.25f'),
    'Bounce': ('int', '3'),
}
NESTED = [family + suffix for family in FAMILIES for suffix in DIRECTIONS]
BASE = 'com.badlogic.gdx.math.Interpolation'


def java_imports():
    return f'import {BASE}; ' + ''.join(f'import {BASE}.{name}; ' for name in NESTED)


def exports():
    return ', '.join(['Interpolation', *NESTED])


def helpers(language):
    result = []
    for suffix in DIRECTIONS:
        name = 'Bounce' + suffix
        if language == 'java':
            result.append(f'''static float test{name}Arrays() {{
                float[] heights = new float[] {{1,0.2f}};
                {name} curve = new {name}(new float[] {{1,0.5f}}, heights);
                heights[1] = 0.7f;
                return curve.apply(0.25f) + 2 * curve.apply(0.75f) + curve.apply(0.875f);
            }}''')
        else:
            result.append(f'''function test{name}Arrays() {{
                const heights = [1,0.2];
                const curve = new {name}([1,0.5], heights);
                heights[1] = 0.7;
                return curve.apply(0.25) + 2 * curve.apply(0.75) + curve.apply(0.875);
            }}''')
    if language == 'java':
        result.append('''static int bounceErrors() {
            int rejected = 0;
            try { new Bounce(1); } catch (Exception e) { rejected += 1; }
            try { new Bounce(6); } catch (Exception e) { rejected += 2; }
            try { new Bounce(new float[] {1}, new float[] {1,2}); }
            catch (Exception e) { rejected += 4; }
            return rejected;
        }''')
    else:
        result.append('''function bounceErrors() {
            let rejected = 0;
            try { new Bounce(1); } catch (e) { rejected += 1; }
            try { new Bounce(6); } catch (e) { rejected += 2; }
            try { new Bounce([1], [1,2]); } catch (e) { rejected += 4; }
            return rejected;
        }''')
    return '\n'.join(result) + '\n'


def cases():
    fields = ['linear', 'smooth', 'smooth2', 'smoother', 'fade', 'slowFast', 'fastSlow',
              'pow2InInverse', 'pow2OutInverse', 'pow3InInverse', 'pow3OutInverse']
    for family in ['pow2', 'pow3', 'pow4', 'pow5', 'sine', 'exp5', 'exp10', 'circle',
                   'elastic', 'swing', 'bounce']:
        fields.extend(family + suffix for suffix in DIRECTIONS)
    for field in fields:
        for a in ['0', '0.17f', '0.5f', '0.83f', '1']:
            yield BASE, field, f'Interpolation.{field}.apply({a})'
    for alias, original in [('fade', 'smoother'), ('slowFast', 'pow2In'), ('fastSlow', 'pow2Out')]:
        yield BASE, alias, f'Interpolation.{alias} == Interpolation.{original}'
    for field, a in [('pow2InInverse', '0.0000005f'), ('pow2OutInverse', '1.2f'),
                     ('pow3InInverse', '-0.125f'), ('elasticIn', '0.995f'), ('linear', '-0.3f')]:
        yield BASE, field, f'Interpolation.{field}.apply({a})'
    for field in ['smooth', 'sineOut', 'bounce', 'elasticIn', 'swingOut']:
        yield BASE, 'apply(float)', f'Interpolation.{field}.apply(0.375f)'
        yield BASE, 'apply(float,float,float)', f'Interpolation.{field}.apply(7,-2,0.625f)'
    for family, (signature, parameters) in FAMILIES.items():
        for suffix in DIRECTIONS:
            name = family + suffix
            owner = BASE + '$' + name
            create = f'new {name}({parameters})'
            yield owner, f'<init>({signature})', f'{create}.apply(3,9,0.37f)'
            for a in ['0.23f', '0.71f']:
                yield owner, 'apply(float)', f'{create}.apply({a})'
            if family == 'Bounce':
                yield owner, '<init>(float[],float[])', f'test{name}Arrays()'
                for n in [2, 4, 5]:
                    yield owner, '<init>(int)', f'new {name}({n}).apply(0.69f)'
    yield BASE + '$Bounce', '<init>(int)', 'bounceErrors()'
    for dim, start, end in [(2, '3,4', '9,-1'), (3, '3,4,-7', '9,-1,8')]:
        name = f'Vector{dim}'
        for component in 'xyz'[:dim]:
            for field in ['pow3In', 'swingOut']:
                yield (name, f'interpolate({name},float,{BASE})',
                       f'new {name}({start}).interpolate(new {name}({end}),0.6f,Interpolation.{field}).{component}')
