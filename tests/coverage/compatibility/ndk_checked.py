"""Explicitly call Bionic's checked entry points with valid, tight bounds."""


def signatures():
    for op in ['memcpy', 'mempcpy', 'memmove']:
        yield op, 'void *', 'void *, const void *, size_t, size_t'
    yield 'memset', 'void *', 'void *, int, size_t, size_t'
    for op in ['memchr', 'memrchr']:
        yield op, 'void *', 'const void *, int, size_t, size_t'
    for op in ['strcpy', 'stpcpy', 'strcat']:
        yield op, 'char *', 'char *, const char *, size_t'
    for op in ['strncpy', 'stpncpy', 'strncat']:
        yield op, 'char *', 'char *, const char *, size_t, size_t'
    for op in ['strlcpy', 'strlcat']:
        yield op, 'size_t', 'char *, const char *, size_t, size_t'
    yield 'strlen', 'size_t', 'const char *, size_t'
    for op in ['strchr', 'strrchr']:
        yield op, 'char *', 'const char *, int, size_t'
    yield 'fgets', 'char *', 'char *, int, FILE *, size_t'
    yield 'fread', 'size_t', 'void *, size_t, size_t, FILE *, size_t'
    yield 'fwrite', 'size_t', 'const void *, size_t, size_t, FILE *, size_t'


def declarations():
    yield '#ifdef __ANDROID__'
    for op, result, args in signatures():
        for suffix in (['', '2'] if op in ('strncpy', 'stpncpy') else ['']):
            name = '__' + op + '_chk' + suffix
            params = args + (', size_t' if suffix else '')
            yield f'extern {result} call{name}({params}) __asm__("{name}");'
            yield f'static {result} (*volatile checked{name})({params}) = call{name};'
            yield f'#define {name} checked{name}'
    yield '#endif'


def checks():
    for name in ('__memcpy_chk', '__mempcpy_chk'):
        end = ' + 3' if name == '__mempcpy_chk' else ''
        yield name, 'embedded NUL and exact capacity', (
            f'char s[5] = "xxxx"; ok = {name}(s, "a\\0b", 3, 3) == s{end} && !memcmp(s,"a\\0bx",5);')
        yield name, 'zero capacity', f'char s[2] = "x"; ok = {name}(s,"a",0,0) == s && s[0] == 120;'
    yield '__memmove_chk', 'overlap toward higher addresses', '''
        char s[6] = "abcde"; ok = __memmove_chk(s+1,s,4,4) == s+1 && !strcmp(s,"aabcd");'''
    yield '__memset_chk', 'truncate byte and preserve ends', '''
        unsigned char s[5] = {1,2,3,4,5}; ok = __memset_chk(s+1,511,3,3) == s+1 &&
           s[0] == 1 && s[1] == 255 && s[2] == 255 && s[3] == 255 && s[4] == 5;'''
    for op, offset in [('memchr', 0), ('memrchr', 2), ('strchr', 0), ('strrchr', 2)]:
        name = '__' + op + '_chk'
        end = ',4,4' if op.startswith('mem') else ',4'
        yield name, 'find duplicate and miss', (
            f'char s[4] = "aba"; ok = {name}(s,97{end}) == s+{offset} && !{name}(s,99{end});')
        yield name, 'find terminator', f'char s[4] = "aba"; ok = {name}(s,0{end}) == s+3;'
    yield '__strlen_chk', 'including final NUL', 'ok = __strlen_chk("abc",4) == 3 && !__strlen_chk("",1);'
    for op in ('strcpy', 'stpcpy'):
        name = '__' + op + '_chk'
        offset = 0 if op == 'strcpy' else 3
        yield name, 'copy through NUL, return pointer', (
            f'char s[5] = "xxxx"; s[4] = 33; ok = {name}(s,"abc",4) == s+{offset} && !strcmp(s,"abc") && s[4] == 33;')
    for op in ('strncpy', 'stpncpy'):
        for suffix in ('', '2'):
            name = '__' + op + '_chk' + suffix
            for text, n, expected in [('ab', 4, 'ab\\0\\0x'), ('abcde', 3, 'abcxx')]:
                # Bionic's two-bound variant returns the destination for both names.
                offset = 0 if op == 'strncpy' or suffix else min(n, len(text))
                bound = f',{min(n, len(text) + 1)}' if suffix else ''
                yield name, f'{text}, count {n}', (
                    f'char s[6] = "xxxxx"; ok = {name}(s,"{text}",{n},{n}{bound}) == s+{offset} && '
                    f'!memcmp(s,"{expected}",6);')
    for name, args in [('__strcat_chk', '"bc",4'), ('__strncat_chk', '"bcd",2,4')]:
        yield name, 'append through last available byte', (
            f'char s[5] = "a"; s[4] = 33; ok = {name}(s,{args}) == s && !strcmp(s,"abc") && s[4] == 33;')
    for name, initial, source in [('__strlcat_chk', 'a', 'bcde'), ('__strlcpy_chk', '', 'abcde')]:
        yield name, 'truncation and required length', (
            f'char s[5] = "{initial}"; s[4] = 33; ok = {name}(s,"{source}",4,4) == 5 && '
            '!strcmp(s,"abc") && s[4] == 33;')
    for name in ('__fread_chk', '__fwrite_chk', '__fgets_chk'):
        yield name, 'exact bounds, position and untouched tail', r'''
            FILE *f = fopen("first","w+"); if (!f) return 8;
            char buf[6] = "xxxxx"; ok = __fwrite_chk("abc\nxz",2,3,f,6) == 3 && !fseek(f,0,SEEK_SET) &&
                __fgets_chk(buf,5,f,5) == buf && !strcmp(buf,"abc\n") && ftell(f) == 4 &&
                __fread_chk(buf,2,1,f,2) == 1 && !memcmp(buf,"xzc\n",5) && ftell(f) == 6;
            if (fclose(f) || remove("first")) return 9;'''
