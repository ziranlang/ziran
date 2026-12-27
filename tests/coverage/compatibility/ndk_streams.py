"""Unlocked stream, delimiter and large-file interface checks on small fixtures."""


def stream(body):
    return 'FILE *f = tmpfile(); if (!f) return 10; ' + body + ' if (fclose(f)) return 11;'


def checks():
    yield 'putchar_unlocked', 'ASCII ! and exact stdout', 'ok = printed == 33;'
    yield 'getchar_unlocked', 'redirect stdin, 255 and EOF', """
        FILE *f = fopen("input", "wb");
        if (!f || fputc(255, f) != 255 || fclose(f)) return 28;
        if (!freopen("input", "rb", stdin) || remove("input")) return 29;
        ok = getchar_unlocked() == 255 && getchar_unlocked() == EOF && feof(stdin);"""
    for name in ('getc_unlocked', 'fgetc_unlocked', 'putc_unlocked', 'fputc_unlocked'):
        read = name if 'get' in name else 'fgetc'
        write = name if 'put' in name else 'fputc'
        yield name, 'zero, 255, then end of file', stream(
            f'if ({write}(0, f) != 0 || {write}(255, f) != 255) return 12; rewind(f); '
            f'ok = {read}(f) == 0 && {read}(f) == 255 && {read}(f) == EOF && feof(f);')
    for name in ('fread_unlocked', 'fwrite_unlocked'):
        read = name if 'read' in name else 'fread'
        write = name if 'write' in name else 'fwrite'
        yield name, 'binary data, short final element', stream(
            f'char buf[8] = "1234567"; if ({write}("A\\0Bcde", 2, 3, f) != 3) return 13; '
            f'rewind(f); ok = {read}(buf, 4, 2, f) == 1 && !memcmp(buf, "A\\0Bcde7", 8) && feof(f);')
    for name in ('fgets_unlocked', 'fputs_unlocked'):
        read = name if 'gets' in name else 'fgets'
        write = name if 'puts' in name else 'fputs'
        yield name, 'read to newline and unterminated final line', stream(
            f'char buf[8]; if ({write}("abc\\nd", f) < 0) return 14; rewind(f); '
            f'ok = {read}(buf, 8, f) == buf && !strcmp(buf, "abc\\n") && '
            f'{read}(buf, 8, f) == buf && !strcmp(buf, "d") && !{read}(buf, 8, f);')
    yield 'fflush_unlocked', 'flush buffered text then reread', stream(
        'if (setvbuf(f, NULL, _IOFBF, 32) || fputs("ab", f) < 0 || fflush_unlocked(f)) return 15; '
        'rewind(f); ok = fgetc(f) == 97 && fgetc(f) == 98 && fgetc(f) == EOF;')
    for name in ('feof_unlocked', 'clearerr_unlocked'):
        yield name, 'inspect and clear EOF', stream(
            'int before = feof_unlocked(f); int c = fgetc(f); int after = feof_unlocked(f); '
            'clearerr_unlocked(f); ok = !before && c == EOF && after && !feof_unlocked(f);')
    yield 'ferror_unlocked', 'read a write-only stream and clear the error', '''
        FILE *f = fopen("first", "w"); if (!f || remove("first")) return 16;
        int before = ferror_unlocked(f); int c = fgetc(f); int error = ferror_unlocked(f);
        clearerr(f); ok = !before && c == EOF && error && !ferror_unlocked(f);
        if (fclose(f)) return 17;'''
    for name, delim, arg in [('getline', '\\n', ''), ('getdelim', '|', '124, ')]:
        call = f'{name}(&line, &cap, {arg}f)'
        yield name, 'grow a small buffer, embedded NUL, final line, EOF', stream(
            f'char *line = malloc(2); size_t cap = 2; if (!line || fwrite("A\\0B{delim}cd", 1, 6, f) != 6) return 18; '
            f'rewind(f); ok = {call} == 4 && cap >= 5 && !memcmp(line, "A\\0B{delim}", 5) && '
            f'{call} == 2 && !strcmp(line, "cd") && {call} == -1 && feof(f); free(line);')
        yield name, 'allocate from null and return delimiter alone', stream(
            f'char *line = NULL; size_t cap = 0; if (fputs("{delim}", f) < 0) return 19; rewind(f); '
            f'ok = {call} == 1 && cap >= 2 && !strcmp(line, "{delim}"); free(line);')
    for name in ('fopen64', 'freopen64'):
        yield name, 'append, reopen and unlink', '''
            FILE *f = fopen64("first", "wb"); if (!f || fputc(97, f) != 97) return 20;
            f = freopen64("first", "ab", f); if (!f || fputc(98, f) != 98 || fclose(f)) return 21;
            f = fopen64("first", "rb"); if (!f || remove("first")) return 22;
            ok = fgetc(f) == 97 && fgetc(f) == 98 && fgetc(f) == EOF;
            if (fclose(f)) return 23;'''
    yield 'tmpfile64', 'anonymous binary round trip', '''
        FILE *f = tmpfile64(); if (!f || fputc(255, f) != 255) return 24;
        rewind(f); ok = fgetc(f) == 255 && fgetc(f) == EOF; if (fclose(f)) return 25;'''
    for suffix in ('', '64'):
        seek, tell = 'fseeko' + suffix, 'ftello' + suffix
        for name in (seek, tell):
            yield name, 'relative, absolute and end offsets', stream(
                f'if (fputs("abcdef", f) < 0) return 26; ok = {tell}(f) == 6 && '
                f'!{seek}(f, -2, SEEK_END) && {tell}(f) == 4 && fgetc(f) == 101 && '
                f'!{seek}(f, -3, SEEK_CUR) && {tell}(f) == 2 && fgetc(f) == 99 && '
                f'!{seek}(f, 1, SEEK_SET) && {tell}(f) == 1 && fgetc(f) == 98;')
    for name in ('fgetpos64', 'fsetpos64'):
        yield name, 'save position then restore after EOF', stream(
            'fpos64_t pos; if (fputs("ab", f) < 0) return 27; rewind(f); '
            'ok = fgetc(f) == 97 && !fgetpos64(f, &pos) && fgetc(f) == 98 && fgetc(f) == EOF && '
            '!fsetpos64(f, &pos) && !feof(f) && fgetc(f) == 98;')
