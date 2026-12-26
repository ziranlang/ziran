"""Scalar, string and memory checks that need a full static Bionic runtime."""


def numbers():
    for name in ('atoi', 'atol', 'atoll'):
        yield name, [f'{name}("{value}")' for value in ('  -57xyz', '+021', '0', '42')]
    yield 'atof', [f'atof("{value}")' for value in ('-3.25tail', '  +0.5', '125e-1')]
    for prefix, literal in [('str', ''), ('wcs', 'L')]:
        # Check both the parsed value and the exact first unconverted position.
        for op in ('tol', 'toll', 'toimax', 'toul', 'toull', 'toumax'):
            name = prefix + op
            values = [('  +47q', 10), ('0x3f!', 0), ('037z', 0), ('101x', 2), ('Z!', 36), ('no', 10)]
            if not op.startswith('tou'):
                values.append(('-305.', 10))
            yield name, [f'{name}({literal}"{value}", &end, {base})' for value, base in values]
        for suffix in ('f', 'd', 'ld'):
            name = prefix + 'to' + suffix
            yield name, [f'{name}({literal}"{value}", &end)' for value in (' -3.25!', '+0.5a', '125e-1x', 'no')]


NUMBERS = dict(numbers())


def number_statement(name, expression):
    if name.startswith('ato'):
        return f'  emit({expression});'
    kind = 'wchar_t' if name.startswith('wcs') else 'char'
    literal, tail = expression[len(name) + 1:].split(',', 1)
    return (f'  {{ const {kind} *start = {literal}; {kind} *end = NULL; '
            f'emit({name}(start,{tail}); emit(end - start); }}')


def memory():
    for prefix, buf, literal in [('mem', 'text', ''), ('wmem', 'wide', 'L')]:
        yield prefix + 'cpy', [f'{prefix}cpy({buf}, {literal}"xyz", {n})' for n in (0, 2, 4)]
        # Include both directions of overlap as well as a zero-length operation.
        yield prefix + 'move', [f'{prefix}move({buf}{dest}, {buf}{src}, {n})'
                               for dest, src, n in [('', ' + 1', 4), (' + 1', '', 4), ('', '', 0)]]
    yield 'memset', [f'memset(text, 81, ({n}))' for n in (0, 1, 4)]
    yield 'strstr', ['strstr(text, "ra") == NULL', 'strstr(text, "br") == text + 1',
                     'strstr(text, "") == text']
    for prefix, buf, literal in [('str', 'text', ''), ('wcs', 'wide', 'L')]:
        yield prefix + 'xfrm', [f'{prefix}xfrm({buf}, {literal}"{value}", 12)' for value in ('', 'b', 'test')]


MEMORY = dict(memory())
NANS = {name: [f'!!isnan({name}("{tag}"))' for tag in ('', '17', '0x123')]
        for name in ('nan', 'nanf', 'nanl')}


def multibyte():
    # ASCII and complete UTF-8 encodings. Incomplete sequences compare
    # symbolic status codes, since size_t differs between 32 and 64 bit ABIs.
    yield 'btowc', ['btowc(65)', 'btowc(0)', 'btowc(EOF) == WEOF']
    yield 'wctob', ['wctob(65)', 'wctob(0)', 'wctob(937) == EOF']
    for name in ('mblen', 'mbrlen', 'mbtowc', 'mbrtowc'):
        state = ', &state' if name.startswith('mbr') else ''
        out = '&wc, ' if name.endswith('towc') else ''
        yield name, [f'{name}({out}"{value}", {size}{state})'
                     for value, size in [('', 1), ('A', 1), (r'\316\251', 2), (r'\342\202\254', 3)]]
    for name in ('wctomb', 'wcrtomb'):
        state = ', &state' if name == 'wcrtomb' else ''
        yield name, [f'{name}(buf, {code}{state})' for code in (0, 65, 937, 8364)]
    yield 'mbsinit', ['!!mbsinit(&state)', '!!mbsinit(NULL)',
                      r'mbrtowc(&wc, "\316", 1, &state) == (size_t)-2 && !mbsinit(&state)']
    for name in ('mbstowcs', 'mbsrtowcs', 'wcstombs', 'wcsrtombs'):
        restart = 'sr' in name
        state = ', &state' if restart else ''
        source = '&src' if restart else 'src'
        yield name, [f'{name}(buf, {source}, {n}{state})' for n in (0, 1, 6)]


MULTIBYTE = dict(multibyte())


def mb_width(name):
    if name in ('wctomb', 'wcrtomb', 'mbstowcs', 'mbsrtowcs', 'wcstombs', 'wcsrtombs'):
        return 7
    return 2 if name in ('mbtowc', 'mbrtowc') else 1


def mb_statement(name, expression):
    decl = 'mbstate_t state = {0}; wchar_t wc = 0;'
    tail = ''
    if mb_width(name) == 7:
        if name.startswith('mbs'):
            decl += r' const char *src = "A\316\251"; wchar_t buf[6] = {0};'
            tail = ' for (int i = 0; i < 6; i++) emit(buf[i]);'
        else:
            decl += ' const wchar_t *src = L"A\\u03a9"; char buf[6] = {0};'
            tail = ' for (int i = 0; i < 6; i++) emit((unsigned char)buf[i]);'
    elif mb_width(name) == 2:
        tail = ' emit(wc);'
    return f'  {{ {decl} emit({expression});{tail} }}'


def wide_characters():
    kinds = 'alnum alpha blank cntrl digit graph lower print punct space upper xdigit'.split()
    codes = (0, 9, 32, 33, 55, 65, 102, 122, 127)
    for kind in kinds:
        yield 'isw' + kind, [f'!!isw{kind}({code})' for code in codes]
    for name in ('towlower', 'towupper'):
        yield name, [f'{name}({code})' for code in codes]
    yield 'wctype', [f'!!wctype("{kind}")' for kind in [*kinds, 'unknown']]
    yield 'iswctype', [f'!!iswctype({code}, wctype("{kind}"))' for kind in ('alpha', 'space', 'digit')
                       for code in (9, 48, 65)]
    yield 'wctrans', [f'!!wctrans("{kind}")' for kind in ('toupper', 'tolower', 'unknown')]
    yield 'towctrans', [f'towctrans({code}, wctrans("{kind}"))' for kind in ('toupper', 'tolower')
                       for code in (33, 65, 97)]


WIDE = dict(wide_characters())

# These assertions describe the entire observable postcondition of each case.
STATEFUL = {
    'malloc': [f'malloc({n})' for n in (1, 7, 63)],
    'calloc': [f'calloc({n}, sizeof(int))' for n in (1, 7, 63)],
    'realloc': [f'realloc(p, {n})' for n in (3, 8, 32)],
    'qsort': [f'qsort(values, {n}, sizeof(int), compare_int)' for n in (0, 1, 5)],
    'bsearch': [f'bsearch over sorted array for {key}' for key in (-3, 7, 11, 5)],
    'strtok': [f'strtok sequence on "{text}"' for text in ('a:b', ':a::b:', '::a:b')],
    'wcstok': [f'wcstok sequence on L"{text}"' for text in ('a:b', ':a::b:', '::a:b')],
}


def state_statement(name, expression):
    if name == 'malloc':
        n = int(expression[7:-1])
        body = (f'unsigned char *p = {expression}; if (!p) return 1; '
                f'for (int i = 0; i < {n}; i++) p[i] = i + 1; '
                f'for (int i = 0; i < {n}; i++) if (p[i] != i + 1) ok = 0; free(p);')
    elif name == 'calloc':
        n = int(expression.split('(')[1].split(',')[0])
        body = (f'int *p = {expression}; if (!p) return 1; '
                f'for (int i = 0; i < {n}; i++) if (p[i]) ok = 0; free(p);')
    elif name == 'realloc':
        n = int(expression.split(', ')[1][:-1])
        body = ('unsigned char *p = malloc(8); if (!p) return 1; '
                'for (int i = 0; i < 8; i++) p[i] = i + 1; '
                f'unsigned char *q = {expression}; if (!q) return 1; '
                f'for (int i = 0; i < {min(8, n)}; i++) if (q[i] != i + 1) ok = 0; free(q);')
    elif name == 'qsort':
        expected = '-3,0,7,7,11' if 'values, 5,' in expression else '11,7,-3,7,0'
        body = (f'int values[] = {{11,7,-3,7,0}}; int expected[] = {{{expected}}}; {expression}; '
                'for (int i = 0; i < 5; i++) if (values[i] != expected[i]) ok = 0;')
    elif name == 'bsearch':
        key = int(expression.split()[-1])
        expected = 'found == NULL' if key == 5 else 'found && *found == key'
        body = (f'int values[] = {{-3,0,7,7,11}}; int key = {key}; '
                f'int *found = bsearch(&key, values, 5, sizeof(int), compare_int); ok = {expected};')
    else:
        wide = name == 'wcstok'
        unit, lit, state = ('wchar_t', 'L', ', &state') if wide else ('char', '', '')
        text = expression.split(' on ')[1]
        body = (f'{unit} buf[] = {text}; {unit} *state = NULL; '
                f'{unit} *a = {name}(buf, {lit}":"{state}); {unit} *b = {name}(NULL, {lit}":"{state}); '
                f'ok = a && b && a[0] == 97 && !a[1] && b[0] == 98 && !b[1] && !{name}(NULL, {lit}":"{state});')
    return f'  {{ int ok = 1; {body} emit(ok); }}'
