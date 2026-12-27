"""Byte offsets, captures, C locale classes, bounded input and BSD error strings."""

import json


def declarations():
    yield '#include <regex.h>'
    yield '''
static int spans(const char *pattern, int flags, const char *input, int execution,
                 int start, int end, int count, const int *expected) {
    regex_t re = {0};
    if (regcomp(&re, pattern, flags)) return 0;
    regmatch_t m[5];
    for (int i=0; i<5; i++) m[i].rm_so=m[i].rm_eo=47;
    m[0].rm_so=start;
    m[0].rm_eo=end;
    int status=regexec(&re,input,4,m,execution);
    int good=status==(count ? 0 : REG_NOMATCH) && m[4].rm_so==47 && m[4].rm_eo==47;
    if (count && !(flags & REG_NOSUB)) {
        for (int i=0; i<4; i++) {
            int a=i<count ? expected[2*i] : -1;
            int b=i<count ? expected[2*i+1] : -1;
            good=good && m[i].rm_so==a && m[i].rm_eo==b;
        }
    } else {
        good=good && m[0].rm_so==start && m[0].rm_eo==end && m[1].rm_so==47 && m[1].rm_eo==47;
    }
    regfree(&re);
    return good;
}'''


def match(pattern, text, offsets, flags='REG_EXTENDED', execution='0', start=13, end=17):
    expected = ','.join(map(str, offsets)) or '0'
    arguments = f'{json.dumps(pattern)}, {flags}, {json.dumps(text)}, {execution}, {start}, {end}'
    return ('regexec', arguments, f'int expected[]={{{expected}}}; '
            f'ok=spans({arguments}, {len(offsets) // 2}, expected);')


def checks():
    for pattern, flags, groups in [('a(b(c))|d(e)', 'REG_EXTENDED', 3),
                                   (r'a\(bc\)\1', 'REG_BASIC', 1),
                                   ('(x)(y)', 'REG_EXTENDED|REG_NOSUB', 2),
                                   ('(x)(y)', 'REG_NOSPEC', 0), ('()', 'REG_EXTENDED', 1)]:
        yield 'regcomp', f'{flags} {pattern}', f'''
            regex_t re={{0}}; if(!regcomp(&re,{json.dumps(pattern)},{flags})) {{
                ok=re.re_nsub=={groups}; regfree(&re);
            }}'''
    for pattern, error in [('', 'EMPTY'), ('a||b', 'EMPTY'), ('(a|)', 'EMPTY'), ('a{0}', 'EMPTY'),
                           ('(', 'EPAREN'), ('[x', 'EBRACK'), ('[]', 'EBRACK'), ('[z-a]', 'ERANGE'),
                           ('[a-b-c]', 'ERANGE'), ('[[:bad:]]', 'ECTYPE'), ('[[.ab.]]', 'ECOLLATE'),
                           ('a{2', 'EBRACE'), ('a{256}', 'BADBR'), ('a{4,2}', 'BADBR'),
                           ('a{1,2,3}', 'BADBR'), ('a**', 'BADRPT'), ('*x', 'BADRPT'),
                           ('a+?', 'BADRPT'), ('\\', 'EESCAPE'), (r'\d+', 'EESCAPE')]:
        yield 'regcomp', f'extended error {pattern!r}', f'''
            regex_t re={{0}}; int e=regcomp(&re,{json.dumps(pattern)},REG_EXTENDED);
            ok=e==REG_{error}; if(!e) regfree(&re);'''
    yield 'regcomp', 'missing basic backreference', r'''
        regex_t re={0}; ok=regcomp(&re,"\\1",REG_BASIC)==REG_ESUBREG;'''
    yield 'regcomp', 'incompatible literal and extended flags', '''
        regex_t re={0}; ok=regcomp(&re,"a",REG_EXTENDED|REG_NOSPEC)==REG_INVARG;'''
    yield 'regcomp', 'explicit pattern end including NUL', r'''
        const char p[]={'a',0,'b','x'}; const char text[]={'z','a',0,'b','c'};
        regex_t re={0}; re.re_endp=p+3;
        if(!regcomp(&re,p,REG_EXTENDED|REG_PEND)) {
            regmatch_t m[1]={{0,5}};
            ok=regexec(&re,text,1,m,REG_STARTEND)==0 && m[0].rm_so==1 && m[0].rm_eo==4;
            regfree(&re);
        }'''
    for pattern, text, offsets in [
            ('a|aa', 'baa', [1, 3]), ('b|ab', 'ab', [0, 2]), ('(a|aa)(a?)', 'aa', [0, 2, 0, 2, 2, 2]),
            ('(a|aa)(a|aa)', 'aaa', [0, 3, 0, 2, 2, 3]), ('(a?)*', 'aa', [0, 2, 2, 2]),
            ('(a|b)*', 'aab!', [0, 3, 2, 3]), ('(a)?(b)', 'b', [0, 1, -1, -1, 0, 1]),
            ('(a(b))', 'zab', [1, 3, 1, 3, 2, 3]), ('(ab){2,3}', '!ababab', [1, 7, 5, 7]),
            ('a{2,}', 'baaaa', [1, 5]), ('a{0}b', 'aab', [2, 3]), ('^$', '', [0, 0]),
            ('a*', 'baaa', [0, 0]), ('a.b', 'a\nb', [0, 3]), ('a$', 'a\n', []),
            ('[^0-9]+', '2\na3', [1, 3]), ('[[:<:]]a[[:>:]]', 'ba a.', [3, 4]),
            ('[[.a.][=b=]]+', '!bab', [1, 4]), ('[]-]+', 'z-]a', [1, 3]),
            (r'(a)\1', 'aa a1', [3, 5, 3, 4]), (r'\(a\)', '(a)', [0, 3])]:
        yield match(pattern, text, offsets)
    for name, value in [('alnum', '9Z'), ('alpha', 'zX'), ('blank', ' \t'), ('cntrl', '\n\t'),
                        ('digit', '09'), ('graph', '!A'), ('lower', 'ab'), ('print', ' A'),
                        ('punct', '!?'), ('space', '\t\n'), ('upper', 'AZ'), ('xdigit', 'af09F')]:
        yield match(f'^[[:{name}:]]+$', value, [0, len(value)])
        yield match(f'^[[:{name}:]]+$', value + ('\n' if name in ('graph', 'print') else
                                                '0' if name == 'punct' else '_'), [])
    # Bionic resolves the complete match before selecting the last greedy
    # iteration. Finite copies and an unbounded loop differ for nested groups.
    yield match('([ab]|aa)*', 'aa', [0, 2, 0, 2])
    yield match('((a|b)|ba)+', 'aba', [0, 3, 1, 3, -1, -1])
    yield match('((ab)|a{0,2})*', 'aab', [0, 3, 2, 2, -1, -1])
    yield match('(a.|(a))+', 'aab', [0, 3, 0, 2, -1, -1])
    yield match('((ab)|a*){1,2}', 'ab', [0, 2, 2, 2, 0, 2])
    yield match('((a)|aa){1,2}', 'aaa', [0, 3, 2, 3, 2, 3])
    yield match('(a+|(a|b)){1,2}', 'aa', [0, 2, 1, 2, -1, -1])
    yield match('([ab]|a{0,2}){1,2}', 'aa', [0, 2, 2, 2])
    yield match('(a|(a|b))', 'a', [0, 1, 0, 1, -1, -1])
    yield match(r"\`a\'", 'a', [0, 1], 'REG_EXTENDED|REG_GNU')
    yield match(r"\`a\'", 'ab', [], 'REG_EXTENDED|REG_GNU')
    yield match(r'\+', '+', [0, 1], 'REG_BASIC|REG_GNU')
    yield match('((ab)|(a))*', 'aab', [0, 3, 1, 3, 1, 3, -1, -1])
    yield match(r'\<a\>', 'ab a', [3, 4])
    yield match('^*a', '*abc', [0, 2], 'REG_BASIC')
    yield match(r'\(ab\)\1', 'xabab', [1, 5, 1, 3], 'REG_BASIC')
    yield match(r'a\{2,3\}', 'baaaa', [1, 4], 'REG_BASIC')
    yield match('a+b', 'xa+b', [1, 4], 'REG_BASIC')
    yield match('a+b[', 'xa+b[', [1, 5], 'REG_NOSPEC')
    # Bionic includes '_' at word boundaries but excludes it from the GNU word class.
    yield match(r'\b\w+\b', '  a_2!', [], 'REG_EXTENDED|REG_GNU')
    yield match(r'\b\w+\b', '  a2!', [2, 4], 'REG_EXTENDED|REG_GNU')
    yield match(r'\w+', '  a_2!', [2, 3], 'REG_EXTENDED|REG_GNU')
    yield match(r'\b[a_z0-9]+\b', '  a_2!', [2, 5], 'REG_EXTENDED|REG_GNU')
    yield match(r'a\+\|b', 'zaaa', [1, 4], 'REG_BASIC|REG_GNU')
    yield match('(a)bc', 'zAbC', [1, 4, 1, 2], 'REG_EXTENDED|REG_ICASE')
    yield match('^[A-C]+$', 'abc', [0, 3], 'REG_EXTENDED|REG_ICASE')
    yield match('^ab$', 'x\nab\nz', [2, 4], 'REG_EXTENDED|REG_NEWLINE', 'REG_NOTBOL|REG_NOTEOL')
    yield match('[^x]+', 'x\nay', [2, 4], 'REG_EXTENDED|REG_NEWLINE')
    yield match('a.b', 'a\nb', [], 'REG_EXTENDED|REG_NEWLINE')
    yield match('^ab$', 'xabz', [1, 3], 'REG_EXTENDED', 'REG_STARTEND', 1, 3)
    for flag in ('REG_NOTBOL', 'REG_NOTEOL'):
        yield match('^ab$', 'xabz', [], 'REG_EXTENDED', 'REG_STARTEND|' + flag, 1, 3)
    yield match('ab', 'zabz', [1, 3], 'REG_EXTENDED|REG_NOSUB')
    yield match('ab', 'zacz', [], 'REG_EXTENDED|REG_NOSUB')
    yield 'regexec', 'reuse without match storage', '''
        regex_t re={0}; if(!regcomp(&re,"[a-z]+",REG_EXTENDED)) {
            ok=regexec(&re,"1",0,NULL,0)==REG_NOMATCH && !regexec(&re,"a",0,NULL,0)
               && !regexec(&re,"aaa",0,NULL,0); regfree(&re);
        }'''
    for code, message in [('NOMATCH', 'regexec() failed to match'), ('ECTYPE', 'invalid character class'),
                          ('EESCAPE', 'trailing backslash (\\)'), ('ESUBREG', 'invalid backreference number'),
                          ('EPAREN', 'parentheses not balanced'), ('ERANGE', 'invalid character range'),
                          ('BADBR', 'invalid repetition count(s)'), ('EMPTY', 'empty (sub)expression')]:
        yield 'regerror', code, f'''
            const char *want={json.dumps(message)}; char full[64], shortbuf[6]="zzzzz";
            size_t n=strlen(want)+1;
            ok=regerror(REG_{code},NULL,NULL,0)==n && regerror(REG_{code},NULL,full,64)==n
               && !strcmp(full,want) && regerror(REG_{code},NULL,shortbuf,4)==n
               && !memcmp(shortbuf,want,3) && !shortbuf[3] && shortbuf[4]=='z';'''
    yield 'regerror', 'symbol and number', '''
        regex_t re={0}; char buf[30]; re.re_endp="REG_BADBR";
        ok=regerror(REG_ITOA|REG_BADBR,NULL,buf,sizeof buf)==10 && !strcmp(buf,"REG_BADBR")
           && regerror(REG_ATOI,&re,buf,sizeof buf)==3 && !strcmp(buf,"10");'''
    yield 'regfree', 'invalidate and reuse the expression object', '''
        regex_t re={0}; ok=1;
        for(int i=0; i<24; i++) {
            const char *s=i%2 ? "a" : "b";
            if(regcomp(&re,i%2 ? "(a)" : "(b)",REG_EXTENDED)) {ok=0; break;}
            if(!re.re_magic || regexec(&re,s,0,NULL,0)) ok=0;
            regfree(&re); if(re.re_magic) ok=0;
        }'''
