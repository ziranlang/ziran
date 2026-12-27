"""Out-of-line Bionic classification calls, independent of compiler builtins."""

from ndk_math_ext import PREDICATES


def signatures():
    for suffix, kind in [('', 'double'), ('f', 'float'), ('l', 'long double'), ('d', 'double')]:
        yield '__fpclassify' + suffix, kind
        if suffix != 'd':
            for op in PREDICATES:
                yield '__' + op + suffix, kind
    yield '_tolower', 'int'
    yield '_toupper', 'int'


def declarations():
    # Clang knows several of these names even when builtins are disabled.
    yield '#ifdef __ANDROID__'
    for name, kind in signatures():
        yield f'extern int call{name}({kind}) __asm__("{name}");'
        yield f'#define {name} call{name}'
    yield '#endif'


def checks():
    for name, kind in signatures():
        if name.startswith('__fpclassify'):
            for value, expected in [('-0.0', 'FP_ZERO'), ('-2.5', 'FP_NORMAL'), ('INFINITY', 'FP_INFINITE'),
                                    ('-INFINITY', 'FP_INFINITE'), ('NAN', 'FP_NAN')]:
                yield name, value, f'ok = {name}({value}) == {expected};'
            if kind == 'float':
                yield name, 'least positive binary32', f'ok = {name}(0x1p-149f) == FP_SUBNORMAL;'
        elif name.startswith('__is'):
            op = name[2:-1] if kind != 'double' else name[2:]
            for value, truth in zip(('-0.0', '2.5', '-3.5', 'INFINITY', '-INFINITY', 'NAN'), PREDICATES[op], strict=True):
                yield name, value, f'ok = {name}({value}) == {truth};'
        else:
            src, dst = ('A', 'a') if name == '_tolower' else ('a', 'A')
            yield name, 'all 26 ASCII letters of the required case', (
                f"ok = 1; for (int i = 0; i < 26; i++) if ({name}('{src}' + i) != '{dst}' + i) ok = 0;")
    yield '__errno', 'read and write the same error object', '''
        int *(*volatile get_error)(void) = __errno; int *p = get_error(); int saved = errno; *p = EDOM;
        ok = errno == EDOM && &errno == p; errno = ERANGE;
        ok = ok && get_error() == p && *p == ERANGE; errno = saved;'''
