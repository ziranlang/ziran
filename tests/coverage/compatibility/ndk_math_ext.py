"""Exact classifications, paired math outputs and format-relative neighbors."""

PREDICATES = {'isfinite': (1, 1, 1, 0, 0, 0), 'isinf': (0, 0, 0, 1, 1, 0),
              'isnan': (0, 0, 0, 0, 0, 1), 'isnormal': (0, 1, 1, 0, 0, 0)}
LIBC = {op + suffix for op in PREDICATES for suffix in ('f', 'l')}


def declarations():
    for suffix, kind in [('', 'double'), ('f', 'float'), ('l', 'long double')]:
        for op in ['__signbit', *(PREDICATES if suffix else [])]:
            yield f'#undef {op}{suffix}'
            yield f'extern int {op}{suffix}({kind});'


def checks():
    for suffix, kind in [('', 'double'), ('f', 'float'), ('l', 'long double')]:
        predicates = dict(PREDICATES) if suffix else {}
        if suffix != 'l':
            predicates['finite'] = PREDICATES['isfinite']
        for op, expected in predicates.items():
            name = op + suffix
            for value, truth in zip(('-0.0', '2.5', '-3.5', 'INFINITY', '-INFINITY', 'NAN'), expected, strict=True):
                yield name, value, f'ok = !!{name}({value}) == {truth};'
        name = '__signbit' + suffix
        for value in ('-0.0', '0.0', '-4.5', '4.5', '-INFINITY', 'INFINITY'):
            yield name, value, f'ok = !!{name}({value}) == {int(value[0] == "-")};'
        name = 'significand' + suffix
        for value, expected in [('1.0', '1.0'), ('-12.0', '-1.5'), ('0.21875', '1.75')]:
            yield name, value, f'ok = {name}({value}) == {expected};'
        tolerance = '2e-6' if suffix == 'f' else '2e-13'
        name = 'sincos' + suffix
        for arg, sine, cosine in [('0', 0, 1), ('0.5', 0.479425538604203, 0.8775825618903728),
                                  ('-1.5', -0.9974949866040544, 0.0707372016677029)]:
            yield name, arg, (f'{kind} s = 4, c = 4; {name}({arg}, &s, &c); '
                              f'ok = fabs(s - ({sine})) < {tolerance} && fabs(c - ({cosine})) < {tolerance};')
        for op in (['lgamma'] if suffix == 'l' else ['lgamma', 'gamma']):
            name = op + suffix + '_r'
            for arg, sign, value in [('1.0', 1, 0), ('-0.5', -1, 1.2655121234846454),
                                     ('-1.5', 1, 0.860047015376481)]:
                yield name, arg, (f'int sign = 0; {kind} x = {name}({arg}, &sign); '
                                  f'ok = sign == {sign} && fabs(x - {value}) < {tolerance};')
        if suffix != 'l':
            for op, cases in [('drem', [('7, 2', -1), ('5, 2', 1), ('-7, 2', 1)]),
                              ('scalb', [('1.25, 4', 20), ('-4, -3', -0.5)])]:
                name = op + suffix
                for args, expected in cases:
                    yield name, args, f'ok = {name}({args}) == {expected};'
            name = 'gamma' + suffix
            yield name, 'log magnitude at -0.5 and 1', (
                f'ok = fabs({name}(-0.5) - 1.2655121234846454) < {tolerance} && {name}(1.0) == 0;')
    yield 'isnormalf', 'least binary32 subnormal', 'ok = !isnormalf(0x1p-149f);'
    yield 'scalb', 'fractional exponent', 'ok = isnan(scalb(2.0, 0.5));'
    yield 'scalbf', 'fractional exponent', 'ok = isnan(scalbf(2.0f, 0.5f));'
    yield 'signgam', 'sign after lgamma at -0.5 and -1.5', '''
        double first = lgamma(-0.5); int left = signgam; double second = lgamma(-1.5);
        ok = first > 1 && second < 1 && left == -1 && signgam == 1;'''
    for name in ('nextafterl', 'nexttowardl'):
        for direction, step in [('2.0L', '+ LDBL_EPSILON'), ('0.0L', '- LDBL_EPSILON / 2')]:
            yield name, f'from 1 toward {direction}', f'ok = {name}(1.0L, {direction}) == 1.0L {step};'
    yield '__fe_dfl_env', 'restore default rounding and cleared flags', '''
        fenv_t saved; if (feholdexcept(&saved)) return 30;
        ok = !fesetround(FE_DOWNWARD) && !feraiseexcept(FE_INVALID) &&
             !fesetenv(FE_DFL_ENV) && fegetround() == FE_TONEAREST && !fetestexcept(FE_ALL_EXCEPT);
        if (fesetenv(&saved)) return 31;'''
