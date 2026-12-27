"""Fixed and growing byte and wide streams, including ownership and finalization."""


def declarations():
    yield '#include <wchar.h>'
    yield '#include <unistd.h>'


def checks():
    yield 'fmemopen', 'read entire buffer including embedded zeros and untouched tail', r'''
        char data[6]={'a',0,'b','c','d',0}, out[8]; memset(out,'!',sizeof out);
        FILE *f=fmemopen(data,6,"r"); if(!f) return 10;
        ok=fread(out,1,7,f)==6 && feof(f) && !ferror(f) && !memcmp(out,data,6) && out[6]=='!' &&
           !fseek(f,-4,SEEK_END) && !feof(f) && fgetc(f)=='b' && ftell(f)==3 && !fclose(f);'''
    yield 'fmemopen', 'update keeps unwritten bytes and does not take ownership', r'''
        char data[9]="abcdefg!"; FILE *f=fmemopen(data,7,"r+"); if(!f) return 11;
        ok=!fseek(f,2,SEEK_SET) && fwrite("XYZ",1,3,f)==3 && !fflush(f) && !memcmp(data,"abXYZfg!",8) &&
           !fseek(f,0,SEEK_SET) && fgetc(f)=='a' && !fclose(f) && !strcmp(data,"abXYZfg!");'''
    for mode in ('w', 'w+', 'wb+'):
        yield 'fmemopen', mode + ' exact payload, terminator and retained tail', f'''
            char data[8]="xxxxxxx"; FILE *f=fmemopen(data,6,"{mode}"); if(!f) return 12;
            ok=fwrite("abc",1,3,f)==3 && !fflush(f) && !memcmp(data,"abc\\0xxx",7) &&
               !fclose(f) && !memcmp(data,"abc\\0xxx",7);'''
    for mode in ('a', 'a+'):
        yield 'fmemopen', mode + ' writes append despite backward seek', f'''
            char data[8]="ab\\0xxxx"; FILE *f=fmemopen(data,6,"{mode}"); if(!f) return 13;
            ok=!fseek(f,0,SEEK_SET) && fputc('z',f)=='z' && !fflush(f) && !fclose(f) &&
               !memcmp(data,"abz\\0xxx",7);'''
    yield 'fmemopen', 'private backing store and binary round trip', r'''
        char out[8]={0}; FILE *f=fmemopen(NULL,32,"w+"); if(!f) return 14;
        ok=fwrite("a\0bc",1,4,f)==4 && !fseek(f,0,SEEK_SET) && fread(out,1,4,f)==4 &&
           !memcmp(out,"a\0bc",4) && !fclose(f);'''
    yield 'fmemopen', 'reject negative and oversized seeks without changing position', r'''
        char data[6]="abcd"; FILE *f=fmemopen(data,5,"r+"); if(!f) return 15;
        ok=!fseek(f,2,SEEK_SET) && fseek(f,-3,SEEK_CUR)!=0 && ftell(f)==2 &&
           fseek(f,6,SEEK_SET)!=0 && ftell(f)==2 && !fclose(f);'''
    yield 'fmemopen', 'reject invalid mode', r'''
        char data[8]="ABC"; errno=0; ok=!fmemopen(data,8,"q") && errno==EINVAL && !strcmp(data,"ABC");'''
    for wide in (False, True):
        name = 'open_wmemstream' if wide else 'open_memstream'
        typ = 'wchar_t' if wide else 'char'
        start = f'{typ} *p=NULL; size_t n=89; FILE *f={name}(&p,&n); if(!f) return 16;'
        write = 'fputwc(65,f)==65' if wide else "fputc('z',f)=='z'"
        value = '65' if wide else "'z'"
        yield name, 'empty close returns an owned terminated string', start + '''
            ok=!fclose(f) && p && !n && !p[0]; free(p);'''
        yield name, 'flush then grow and close', start + f'''
            ok={write} && !fflush(f) && n==1 && p && p[0]=={value} && !p[1];
            for(int i=0;i<128;i++) if(!({write})) return 17;
            ok=ok && !fclose(f) && n==129 && p[0]=={value} && p[128]=={value} && !p[129]; free(p);'''
        yield name, 'forward seek fills gap with zeros', start + f'''
            ok={write} && !fseek(f,5,SEEK_SET) && {write} && !fclose(f) && n==6 &&
               p[0]=={value} && !p[1] && !p[2] && !p[3] && !p[4] && p[5]=={value} && !p[6]; free(p);'''
    yield 'open_memstream', 'binary data, formatted append and ownership after close', r'''
        char *p=NULL; size_t n=0; FILE *f=open_memstream(&p,&n); if(!f) return 18;
        ok=fwrite("a\0b",1,3,f)==3 && !fflush(f) && n==3 && !memcmp(p,"a\0b\0",4) &&
           fprintf(f,"%s:%d","ab",42)==5 && !fclose(f) && n==8 && !memcmp(p,"a\0bab:42\0",9);
        free(p);'''
    for value in ('955', '0x1f642'):
        for count, size in ((1, 1), (4, 7)):
            yield 'open_wmemstream', f'{count} copies of {value} retain converted prefix on flush failure', f'''
                wchar_t *p=NULL; size_t n=77; FILE *f=open_wmemstream(&p,&n); if(!f) return 19;
                for(int i=0;i<{count};i++) if(fputwc({value},f)!={value}) return 20;
                errno=0; ok=fwide(f,0)>0 && fflush(f)==EOF && errno==EILSEQ && ferror(f) &&
                    n=={size} && p && !p[n];
                for(size_t i=0;i<n;i++) if(p[i]!={value}) ok=0;
                if(fclose(f)) return 21;
                free(p);'''
    yield 'open_wmemstream', 'zero character prevents progress on flush', r'''
        wchar_t *p=NULL; size_t n=77; FILE *f=open_wmemstream(&p,&n); if(!f) return 22;
        ok=fputwc(0,f)==0 && fflush(f)==EOF && ferror(f) && n==0 && p && !p[0] && !fclose(f);
        free(p);'''
    yield 'open_wmemstream', 'failed flush stops seek, next character follows converted prefix', r'''
        wchar_t *p=NULL; size_t n=77; FILE *f=open_wmemstream(&p,&n); if(!f) return 23;
        ok=fputwc(955,f)==955 && fseek(f,5,SEEK_SET)!=0 && ferror(f) && fputwc(122,f)==122 &&
           !fclose(f) && n==2 && p && p[0]==955 && p[1]==122 && !p[2]; free(p);'''
    yield 'open_memstream', 'backward seek updates size but preserves the rest of the buffer', r'''
        char *p=NULL; size_t n=77; FILE *f=open_memstream(&p,&n); if(!f) return 24;
        ok=fputs("abcde",f)>=0 && !fflush(f) && n==5 && !fseek(f,2,SEEK_SET) && !fflush(f) &&
           n==2 && !strcmp(p,"abcde") && fputc('Z',f)=='Z' && !fclose(f) && n==3 && !strcmp(p,"abZde");
        free(p);'''
    for mode in ('w', 'w+', 'r+', 'a', 'a+'):
        expected = {'r+':'ABCDxx','a':'abAB\\0x','a+':'abAB\\0x'}.get(mode,'ABCD\\0x')
        yield 'fmemopen', mode + ' full buffer reports ENOSPC on flush', f'''
            char data[8]="ab\\0xxxx"; FILE *f=fmemopen(data,5,"{mode}"); if(!f) return 25;
            errno=0; ok=fwrite("ABCDE",1,5,f)==5 && fflush(f)==EOF && errno==ENOSPC && ferror(f) &&
               ftell(f)==4 && !memcmp(data,"{expected}",6) && !fclose(f);'''
    yield 'open_memstream', 'flush all streams publishes pending writes', r'''
        char *a=NULL,*b=NULL; size_t x=0,y=0;
        FILE *f=open_memstream(&a,&x), *g=open_memstream(&b,&y); if(!f || !g) return 26;
        ok=fputs("abc",f)>=0 && fputs("defg",g)>=0 && !fflush(NULL) && x==3 && y==4 &&
           !strcmp(a,"abc") && !strcmp(b,"defg") && !fclose(f) && !fclose(g);
        free(a);free(b);'''
    yield 'fmemopen', 'one-byte store has space only for the terminator', r'''
        char data[2]="xx"; FILE *f=fmemopen(data,1,"w"); if(!f) return 27;
        errno=0; ok=fputc('A',f)=='A' && fflush(f)==EOF && errno==ENOSPC && ferror(f) &&
           !data[0] && data[1]=='x' && !fclose(f);'''
