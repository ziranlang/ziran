"""Compare stream state, buffering and allocated formatted output with Bionic."""


def declarations():
    yield '#include <stdarg.h>'
    yield '#include <stdio_ext.h>'
    yield '''#ifdef __ANDROID__
/* The NDK header redirects __fpurge to fpurge. Probe both exports directly. */
extern void purge_alias(FILE *) __asm__("__fpurge");
#define __fpurge purge_alias
#endif
static int format_string(char **result, const char *fmt, ...) {
    va_list args;
    va_start(args,fmt);
    int n = vasprintf(result,fmt,args);
    va_end(args);
    return n;
}'''


def checks():
    for name, fn in [('vasprintf', 'format_string'), ('asprintf', 'asprintf')]:
        for fmt, text in [('"%s", ""', ''), ('"%s=%d!", "ab", -72', 'ab=-72!'),
                          ('"%090d", 25', '0' * 88 + '25')]:
            yield name, fmt, (f'char *s = NULL; int n = {fn}(&s, {fmt}); '
                              f'ok = s && n == {len(text)} && !strcmp(s,"{text}"); free(s);')
    start = 'FILE *f = tmpfile(); if (!f) return 11; '
    buffered = start + 'char buf[24]; setbuffer(f,buf,24); '
    end = ' if (fclose(f)) return 12;'
    for name in ('__freadable', '__fwritable'):
        for mode in ('r', 'w', 'a', 'r+', 'w+'):
            allow = '+' in mode or ((mode == 'r') == (name == '__freadable'))
            yield name, mode, (
                'FILE *f = fopen("first","w"); if (!f || fclose(f)) return 11; '
                f'f = fopen("first","{mode}"); if (!f) return 12; ok = !!{name}(f) == {int(allow)};'
                + end + ' if (remove("first")) return 13;')
    for name in ('__freading', '__fwriting'):
        read = int(name == '__freading')
        yield name, 'update stream before I/O, after write and after read', start + (
            f'ok = !{name}(f) && fputc(42,f)==42 && !!{name}(f)=={1-read}; rewind(f); '
            f'ok = ok && fgetc(f)==42 && !!{name}(f)=={read};') + end
    yield '__fseterr', 'set and clear without EOF', start + (
        'ok = !ferror(f); __fseterr(f); ok = ok && ferror(f) && !feof(f); '
        'clearerr(f); ok = ok && !ferror(f);') + end
    yield '__fsetlocking', 'query, transfer to caller and restore', start + '''
        ok = __fsetlocking(f,FSETLOCKING_QUERY) == FSETLOCKING_INTERNAL &&
            __fsetlocking(f,FSETLOCKING_BYCALLER) == FSETLOCKING_INTERNAL &&
            __fsetlocking(f,FSETLOCKING_QUERY) == FSETLOCKING_BYCALLER &&
            __fsetlocking(f,FSETLOCKING_INTERNAL) == FSETLOCKING_BYCALLER &&
            __fsetlocking(f,FSETLOCKING_QUERY) == FSETLOCKING_INTERNAL;''' + end
    for name in ('__fbufsize', 'setbuffer'):
        yield name, '24 byte user buffer', buffered + (
            'ok = __fbufsize(f)==24 && !__flbf(f) && fputc(65,f)==65 && __fpending(f)==1;') + end
        yield name, 'unbuffered output', start + (
            'setbuffer(f,NULL,0); ok = fputc(65,f)==65 && __fbufsize(f)==1 && !__fpending(f);') + end
    for name in ('__flbf', 'setlinebuf'):
        yield name, 'line boundary flushes', start + (
            'ok = !__flbf(f) && !setlinebuf(f) && __flbf(f) && fputc(65,f)==65 && '
            '__fpending(f)==1 && fputc(10,f)==10 && !__fpending(f);') + end
    yield '__fpending', 'three bytes and explicit flush', buffered + (
        'ok = !__fpending(f) && fputs("abc",f)>=0 && __fpending(f)==3 && !fflush(f) && !__fpending(f);') + end
    yield '_flushlbf', 'flush line and fully buffered streams', buffered + '''
        FILE *g=tmpfile(); if(!g) return 14;
        ok = !setlinebuf(g) && fputc(42,f)==42 && fputc(21,g)==21 && __fpending(f)==1 && __fpending(g)==1;
        _flushlbf(); ok = ok && !__fpending(f) && !__fpending(g) && !fclose(g);''' + end
    for name, call in [('fpurge', 'if (fpurge(f)) return 15;'), ('__fpurge', '__fpurge(f);')]:
        yield name, 'drop pending output', buffered + (
            'ok = fputs("abc",f)>=0 && __fpending(f)==3; ' + call +
            ' ok = ok && !__fpending(f) && fputc(90,f)==90; rewind(f); '
            'ok = ok && fgetc(f)==90 && fgetc(f)==EOF;') + end
        yield name, 'drop unread input and pushback', buffered + (
            'if (fputs("abcdef",f)<0) return 16; rewind(f); '
            'ok = fgetc(f)==97 && ungetc(77,f)==77; ' + call +
            ' ok = ok && !__freadahead(f) && fgetc(f)==EOF && feof(f);') + end
    yield '__freadahead', 'buffer refill and pushback', buffered + '''
        if (fputs("abcdef",f)<0) return 16; rewind(f);
        ok = fgetc(f)==97 && __freadahead(f)==5 && ungetc(77,f)==77 && __freadahead(f)==6 &&
             fgetc(f)==77 && __freadahead(f)==5 && fgetc(f)==98 && __freadahead(f)==4;''' + end
    yield '__freadahead', 'refill at capacity and seek within the file', buffered + """
        if (fputs("abcdefghijklmnopqrstuvwxyz0123456789",f)<0) return 16; rewind(f);
        ok = fgetc(f)==97 && __freadahead(f)==23;
        for (int i=1;i<24;i++) if (fgetc(f)!=97+i) ok=0;
        ok = ok && !__freadahead(f) && fgetc(f)==121 && __freadahead(f)==11 &&
             !fseek(f,-2,SEEK_CUR) && fgetc(f)==120 && ftell(f)==24;""" + end
    yield 'fpurge', 'discard one input buffer and read next byte', buffered + """
        if (fputs("abcdefghijklmnopqrstuvwxyz",f)<0) return 16; rewind(f);
        ok = fgetc(f)==97 && !fpurge(f) && fgetc(f)==121 && fgetc(f)==122;""" + end
    yield 'fgetln', 'line spanning multiple refills', buffered + """
        for (int i=0;i<135;i++) if (fputc(65+i%26,f)==EOF) return 17;
        if (fputc(10,f)==EOF) return 18; rewind(f);
        size_t n=0; char *p=fgetln(f,&n); ok = p && n==136 && p[135]==10;
        for (int i=0;ok && i<135;i++) if (p[i]!=65+i%26) ok=0;""" + end
    yield 'fgetln', 'embedded zero, trailing fragment and end', buffered + r'''
        if (fwrite("a\0b\nz",1,5,f)!=5) return 16; rewind(f);
        size_t n=0; char *p=fgetln(f,&n); ok = p && n==4 && !memcmp(p,"a\0b\n",4);
        p=fgetln(f,&n); ok = ok && p && n==1 && *p==122 && !fgetln(f,&n) && feof(f);''' + end
