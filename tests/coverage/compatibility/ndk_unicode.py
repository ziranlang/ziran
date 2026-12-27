"""Bounded conversions and restartable Unicode scalar handling on Bionic."""


def checks():
    text = r'const char *text = "a\360\237\230\200z", *p = text; '
    wide = 'const wchar_t text[] = {97,0x1f600,122,0}, *p = text; '
    state = 'mbstate_t st = {0}; '
    decode = text + state + 'wchar_t w[5] = {33,33,33,33,33}; '
    encode = wide + state + 'char b[8]; memset(b, 33, 8); '
    yield 'mbsnrtowcs', 'size query without consuming input', decode + '''
        ok = mbsnrtowcs(NULL,&p,5,0,&st) == 2 && p == text && mbsinit(&st);'''
    yield 'mbsnrtowcs', 'limit input, resume to NUL', decode + '''
        ok = mbsnrtowcs(w,&p,5,4,&st) == 2 && p == text+5 && w[0] == 97 && w[1] == 0x1f600 && w[2] == 33;
        ok = ok && mbsnrtowcs(w+2,&p,2,2,&st) == 1 && !p && w[2] == 122 && !w[3] && w[4] == 33;'''
    yield 'mbsnrtowcs', 'output limit before supplementary scalar', decode + '''
        ok = mbsnrtowcs(w,&p,7,1,&st) == 1 && p == text+1 && w[0] == 97 && w[1] == 33;'''
    for limit in (2, 3, 4):
        yield 'mbsnrtowcs', f'incomplete scalar at byte {limit}', decode + f'''
            errno = 0; ok = mbsnrtowcs(w,&p,{limit},5,&st) == (size_t)-1 && errno == EILSEQ &&
                p == text+{limit} && w[0] == 97 && w[1] == 33 && mbsinit(&st);'''
    yield 'wcsnrtombs', 'size query without consuming input', encode + '''
        ok = wcsnrtombs(NULL,&p,2,0,&st) == 5 && p == text && mbsinit(&st);'''
    yield 'wcsnrtombs', 'limit input, resume to NUL', encode + r'''
        ok = wcsnrtombs(b,&p,2,7,&st) == 5 && p == text+2 && !memcmp(b,"a\360\237\230\200!",6);
        ok = ok && wcsnrtombs(b+5,&p,2,2,&st) == 1 && !p && b[5] == 122 && !b[6] && b[7] == 33;'''
    yield 'wcsnrtombs', 'no partial character on output limit', encode + '''
        ok = wcsnrtombs(b,&p,4,4,&st) == 1 && p == text+1 && b[0] == 97 && b[1] == 33;'''
    for bits in (16, 32):
        call = f'mbrtoc{bits}'
        prefix = text + state + f'char{bits}_t out = 0; '
        low = (f'ok = ok && {call}(&out,p+5,1,&st) == (size_t)-3 && out == 0xde00; ' if bits == 16 else '')
        for split in (1, 2, 3):
            yield call, f'U+1F600 split after {split} bytes, then z', prefix + f'''
                ok = {call}(&out,p+1,{split},&st) == (size_t)-2 && !mbsinit(&st);
                ok = ok && {call}(&out,p+{split+1},{4-split},&st) == {4-split} && out == {0xd83d if bits == 16 else 0x1f600};
                {low}ok = ok && mbsinit(&st) && {call}(&out,p+5,1,&st) == 1 && out == 122;'''
        yield call, 'NUL and malformed UTF-8', prefix + f'''
            out = 33; ok = {call}(&out,"",1,&st) == 0 && out == {33 if bits == 16 else 0}; errno = 0;
            ok = ok && {call}(&out,"\\300\\200",2,&st) == (size_t)-1 && errno == EILSEQ;'''
    yield 'c16rtomb', 'surrogate pair into four bytes', encode + r'''
        ok = c16rtomb(b,0xd83d,&st) == 0 && b[0] == 33 && !mbsinit(&st) &&
            c16rtomb(b,0xde00,&st) == 4 && mbsinit(&st) && !memcmp(b,"\360\237\230\200!",5);'''
    yield 'c16rtomb', 'unpaired low surrogate', encode + '''
        errno = 0; ok = c16rtomb(b,0xdc00,&st) == (size_t)-1 && errno == EINVAL && b[0] == 33;'''
    for value, count, expected in [(0, 1, r'\000'), (0x3a9, 2, r'\316\251'), (0xd800, 3, r'\355\240\200'),
                                   (0x1f600, 4, r'\360\237\230\200'), (0x10ffff, 4, r'\364\217\277\277')]:
        yield 'c32rtomb', hex(value), encode + f'''
            ok = c32rtomb(b,{value},&st) == {count} && !memcmp(b,"{expected}!",{count+1}) && mbsinit(&st);'''
    yield 'c32rtomb', 'outside four-byte range', encode + '''
        errno = 0; ok = c32rtomb(b,0x200000,&st) == (size_t)-1 && errno == EILSEQ && b[0] == 33;'''
