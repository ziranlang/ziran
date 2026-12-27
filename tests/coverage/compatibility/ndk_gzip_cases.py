"""Check observable gzip file contents, cursor positions, and error transitions."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <stdarg.h>'
    yield '#include <zlib.h>'
    yield '''#undef gzgetc
#if defined(__ANDROID__) && !defined(Z_LARGE64)
extern gzFile gzopen64(const char *,const char *);
extern z_off64_t gzseek64(gzFile,z_off64_t,int);
extern z_off64_t gztell64(gzFile);
extern z_off64_t gzoffset64(gzFile);
#endif
static int print_list(gzFile f,const char *fmt,...) {
    va_list ap; va_start(ap,fmt); int n=gzvprintf(f,fmt,ap); va_end(ap); return n;
}
static int saved(const char *text,unsigned n) {
    gzFile r=gzopen("input","rb"); if (!r) return 0;
    char out[64]; int count=gzread(r,out,sizeof out);
    return gzclose(r)==Z_OK && count==(int)n && !memcmp(out,text,n);
}
static int create_data(const char *mode) {
    gzFile w=gzopen("input",mode); if (!w) return 0;
    int n=gzwrite(w,"line1\\nline2",11);
    return gzclose(w)==Z_OK && n==11;
}'''


READ = '''if (!create_data("wb")) return 31;
    gzFile f=gzopen("input","rb"); if (!f) return 32; char out[20]={0};'''
WRITE = '''gzFile f=gzopen("input","wb"); if (!f) return 33;'''
CLOSE = 'if (gzclose(f)!=Z_OK || unlink("input")) return 34;'


def writer(body, text, size):
    return WRITE + body + f'''
        if (gzclose(f)!=Z_OK) return 35;
        ok=ok && saved("{text}",{size}); if (unlink("input")) return 36;'''


def checks():
    for suffix in ('', '64'):
        op = 'gzopen' + suffix
        yield op, 'missing input', f'ok=!{op}("missing","rb");'
        yield op, 'reject update mode', f'ok=!{op}("input","wb+");'
        yield op, 'append member and decode both', f'''
            if (!create_data("wb")) return 37;
            gzFile f={op}("input","ab9"); if (!f) return 38;
            ok=gzputs(f,"!")==1 && gzclose(f)==Z_OK && saved("line1\\nline2!",12);
            if (unlink("input")) return 39;'''
        seek = 'gzseek' + suffix
        tell = 'gztell' + suffix
        offset = 'gzoffset' + suffix
        yield seek, 'absolute, relative and backward', READ + f'''
            ok={seek}(f,6,SEEK_SET)==6 && gzgetc(f)=='l' && {seek}(f,2,SEEK_CUR)==9 &&
               gzgetc(f)=='e' && {seek}(f,0,SEEK_SET)==0 && gzgetc(f)=='l';''' + CLOSE
        yield seek, 'reject end and negative position', READ + f'''
            ok={seek}(f,0,SEEK_END)==-1 && {seek}(f,-1,SEEK_SET)==-1 && gztell(f)==0;''' + CLOSE
        yield seek, 'zero fill forward write', writer(f'''
            ok=gzputc(f,'x')=='x' && {seek}(f,3,SEEK_SET)==3 && {seek}(f,-1,SEEK_CUR)==2 &&
               gzputc(f,'y')=='y' && {seek}(f,-1,SEEK_CUR)==-1;''', 'x\\0y', 3)
        yield tell, 'read and push back', READ + f'''
            ok={tell}(f)==0 && gzread(f,out,4)==4 && {tell}(f)==4 && gzungetc('!',f)=='!' &&
               {tell}(f)==3 && gzgetc(f)=='!' && {tell}(f)==4;''' + CLOSE
        yield tell, 'before write flush', writer(f'ok=gzputs(f,"abc")==3 && {tell}(f)==3;', 'abc', 3)
        yield offset, 'compressed physical position', READ + f'''
            long start={offset}(f); int n=gzread(f,out,sizeof out);
            int fd=open("input",O_RDONLY); if (fd<0) return 40;
            ok=!start && n==11 && {offset}(f)==lseek(fd,0,SEEK_END) && {offset}(f)>n;
            if (close(fd)) return 41;''' + CLOSE
        yield offset, 'plain physical position', READ.replace('"wb"', '"wbT"') + f'''
            ok=gzread(f,out,3)==3 && {offset}(f)==11 && gzread(f,out,10)==8 && {offset}(f)==11;''' + CLOSE
    yield 'gzdopen', 'reject invalid descriptor', 'ok=!gzdopen(-1,"rb");'
    yield 'gzdopen', 'take ownership of existing descriptor', '''
        if (!create_data("wb")) return 42;
        int fd=open("input",O_RDONLY); if (fd<0) return 43;
        gzFile f=gzdopen(fd,"rb"); if (!f) return 44;
        ok=gzgetc(f)=='l' && gzclose(f)==Z_OK && fcntl(fd,F_GETFD)==-1 && errno==EBADF;
        if (unlink("input")) return 45;'''
    for op in ('gzclose', 'gzclose_r', 'gzclose_w'):
        yield op, 'null handle', f'ok={op}(Z_NULL)==Z_STREAM_ERROR;'
        if op != 'gzclose_w':
            yield op, 'release reader', READ + f'''
                ok=gzgetc(f)=='l' && {op}(f)==Z_OK; if (unlink("input")) return 46;'''
        if op != 'gzclose_r':
            yield op, 'finish writer', WRITE + f'''
                ok=gzwrite(f,"end",3)==3 && {op}(f)==Z_OK && saved("end",3);
                if (unlink("input")) return 47;'''
    for op in ('gzgetc', 'gzgetc_'):
        yield op, 'read characters and end marker', READ + f'''
            ok={op}(f)=='l' && {op}(f)=='i' && gzseek(f,10,SEEK_SET)==10 && {op}(f)=='2' &&
               {op}(f)==-1 && gzeof(f);''' + CLOSE
        yield op, 'reject write handle', WRITE + f'ok={op}(f)==-1;' + CLOSE
    yield 'gzungetc', 'replace last byte', READ + '''
        ok=gzgetc(f)=='l' && gzungetc('X',f)=='X' && gzgetc(f)=='X' && gzgetc(f)=='i';''' + CLOSE
    yield 'gzungetc', 'reject EOF without consuming', READ + 'ok=gzungetc(-1,f)==-1 && gzgetc(f)==108;' + CLOSE
    yield 'gzgets', 'short line and rest', READ + '''
        ok=gzgets(f,out,4)==out && !strcmp(out,"lin") && gzgets(f,out,20)==out && !strcmp(out,"e1\\n") &&
           gzgets(f,out,20)==out && !strcmp(out,"line2") && !gzgets(f,out,20);''' + CLOSE
    yield 'gzgets', 'one byte buffer', READ + '''
        out[0]='z'; ok=!gzgets(f,out,1) && out[0]=='z' && gztell(f)==0;''' + CLOSE
    yield 'gzread', 'exact and beyond end', READ + '''
        ok=gzread(f,out,11)==11 && !memcmp(out,"line1\\nline2",11) && !gzeof(f) &&
           !gzread(f,out,1) && gzeof(f);''' + CLOSE
    yield 'gzread', 'reject writer', WRITE + 'char c; ok=gzread(f,&c,1)==-1;' + CLOSE
    yield 'gzfread', 'partial final item', READ + '''
        ok=gzfread(out,4,3,f)==2 && !memcmp(out,"line1\\nline2",11) && gztell(f)==11;''' + CLOSE
    yield 'gzfread', 'zero size', READ + 'ok=!gzfread(out,0,3,f) && !gztell(f);' + CLOSE
    for op, body, text, length in [
        ('gzwrite', 'gzwrite(f,"a\\0b",3)==3', 'a\\0b', 3),
        ('gzfwrite', 'gzfwrite("abcd",2,2,f)==2', 'abcd', 4),
        ('gzputc', 'gzputc(f,65)==65 && gzputc(f,0)==0', 'A\\0', 2),
        ('gzputs', 'gzputs(f,"a\\0b")==1 && gzputs(f,"b")==1', 'ab', 2),
        ('gzprintf', 'gzprintf(f,"%s %d","count",-7)==8', 'count -7', 8),
        ('gzvprintf', 'print_list(f,"%04d:%s",23,"ok")==7', '0023:ok', 7),
    ]:
        yield op, 'write then reopen', writer('ok=' + body + ';', text, length)
    yield 'gzwrite', 'reject reader', READ + 'ok=!gzwrite(f,"x",1);' + CLOSE
    yield 'gzfwrite', 'empty write', writer('ok=!gzfwrite("",0,2,f);', '', 0)
    yield 'gzrewind', 'reset end and cursor', READ + '''
        ok=gzread(f,out,20)==11 && gzeof(f) && !gzrewind(f) && !gzeof(f) && !gztell(f) && gzgetc(f)=='l';''' + CLOSE
    yield 'gzrewind', 'reject writer', WRITE + 'ok=gzrewind(f)==-1;' + CLOSE
    yield 'gzeof', 'only after attempting to read past end', READ + '''
        ok=!gzeof(f) && gzread(f,out,11)==11 && !gzeof(f) && gzgetc(f)==-1 && gzeof(f);''' + CLOSE
    yield 'gzclearerr', 'clear eof without seeking', READ + '''
        ok=gzread(f,out,20)==11 && gzeof(f); gzclearerr(f);
        ok=ok && !gzeof(f) && gztell(f)==11 && gzgetc(f)==-1 && gzeof(f);''' + CLOSE
    yield 'gzerror', 'no error on ordinary end', READ + '''
        int code=9; ok=gzread(f,out,20)==11 && !strcmp(gzerror(f,&code),"") && code==Z_OK;''' + CLOSE
    yield 'gzerror', 'damaged compressed member', '''
        if (!create_data("wb")) return 48;
        int fd=open("input",O_WRONLY); if (fd<0 || lseek(fd,-8,SEEK_END)<0 || write(fd,"bad!",4)!=4 || close(fd)) return 49;
        gzFile f=gzopen("input","rb"); if (!f) return 50;
        char out[40]; int code=0; ok=gzread(f,out,40)<0 && *gzerror(f,&code) && code==Z_DATA_ERROR;
        gzclearerr(f); ok=ok && !*gzerror(f,&code) && code==Z_OK;''' + CLOSE
    for mode, direct in [('wb', 0), ('wbT', 1)]:
        yield 'gzdirect', f'{mode} read', READ.replace('"wb"', f'"{mode}"') + f'''
            ok=gzdirect(f)=={direct} && gzgetc(f)=='l' && gzdirect(f)=={direct};''' + CLOSE
        yield 'gzdirect', f'{mode} write', WRITE.replace('"wb"', f'"{mode}"') + f'ok=gzdirect(f)=={direct};' + CLOSE
    yield 'gzbuffer', 'before and after first read', READ + '''
        ok=!gzbuffer(f,32) && gzgetc(f)=='l' && gzbuffer(f,64)==-1;''' + CLOSE
    yield 'gzbuffer', 'before and after first write', writer('''
        ok=!gzbuffer(f,16) && gzwrite(f,"abc",3)==3 && gzbuffer(f,32)==-1;''', 'abc', 3)
    for flush in ('Z_SYNC_FLUSH', 'Z_FULL_FLUSH', 'Z_FINISH'):
        yield 'gzflush', flush, writer(f'''
            ok=gzputs(f,"one")==3 && gzflush(f,{flush})==Z_OK && gzoffset(f)>0 && gzputs(f,"two")==3;''', 'onetwo', 6)
    yield 'gzflush', 'reject reader', READ + 'ok=gzflush(f,Z_FINISH)==Z_STREAM_ERROR;' + CLOSE
    yield 'gzsetparams', 'change level midstream', writer('''
        ok=gzputs(f,"abc")==3 && gzsetparams(f,9,Z_DEFAULT_STRATEGY)==Z_OK && gzputs(f,"def")==3;''', 'abcdef', 6)
    yield 'gzsetparams', 'reject reader', READ + 'ok=gzsetparams(f,1,Z_DEFAULT_STRATEGY)==Z_STREAM_ERROR;' + CLOSE
    yield 'gzread', 'external RFC 1952 member', '''
        const unsigned char member[]={31,139,8,0,0,0,0,0,0,3,203,72,205,201,201,7,0,134,166,16,54,5,0,0,0};
        int fd=open("input",O_CREAT|O_WRONLY|O_EXCL,0600);
        if (fd<0 || write(fd,member,sizeof member)!=sizeof member || close(fd)) return 51;
        gzFile f=gzopen("input","rb"); if (!f) return 52;
        char out[10]; ok=gzread(f,out,10)==5 && !memcmp(out,"hello",5);''' + CLOSE
    yield 'gzputc', 'reject reader', READ + 'ok=gzputc(f,123)==-1;' + CLOSE
    yield 'gzputs', 'reject reader', READ + 'ok=gzputs(f,"text")==-1;' + CLOSE
    for op, call in [('gzprintf', 'gzprintf'), ('gzvprintf', 'print_list')]:
        yield op, 'formatted text exceeds buffer', writer(f'''
            ok=!gzbuffer(f,8) && !{call}(f,"%s","12345678") && !gztell(f);''', '', 0)
    # The pinned i686 reference crashed on pushback immediately after open.
    # This case only exercises pushback after the input format is known.
    yield 'gzungetc', 'push after format detection', READ + '''
        ok=!gzdirect(f) && gzungetc('X',f)=='X' && gzungetc('Y',f)=='Y' && gztell(f)==-2 &&
           gzread(f,out,4)==4 && !memcmp(out,"YXli",4) && gztell(f)==2;''' + CLOSE
    yield 'gzungetc', 'rewind discards replacement', READ + '''
        ok=gzgetc(f)=='l' && gzungetc('X',f)=='X' && !gzrewind(f) && gzgetc(f)=='l';''' + CLOSE
    yield 'gzseek', 'read beyond end', READ + '''
        ok=gzseek(f,20,SEEK_SET)==20 && gztell(f)==20 && !gzeof(f) && !gzread(f,out,1) &&
           gzeof(f) && gztell(f)==11;''' + CLOSE
    yield 'gzopen', 'exclusive mode preserves previous data', '''
        if (!create_data("wb")) return 53;
        ok=!gzopen("input","wbx") && errno==EEXIST && saved("line1\\nline2",11);
        if (unlink("input")) return 54;'''
