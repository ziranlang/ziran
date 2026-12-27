"""Read, write, seek and close hooks, including short writes and failures."""


def declarations():
    yield '''struct cookie_data {char bytes[16]; int offset, size, closes, fail;};
        static int read_data(void *ptr,char *out,int n) {
            struct cookie_data *s=ptr;
            if(s->fail==1){errno=EIO;return -1;}
            if(n>s->size-s->offset) n=s->size-s->offset;
            if(n>3) n=3;
            memcpy(out,s->bytes+s->offset,n);s->offset+=n;return n;
        }
        static int write_data(void *ptr,const char *in,int n) {
            struct cookie_data *s=ptr;
            if(s->fail==2){errno=ENOSPC;return -1;}
            if(n>2) n=2;
            if(n>16-s->offset) return -1;
            memcpy(s->bytes+s->offset,in,n);s->offset+=n;
            if(s->offset>s->size) s->size=s->offset;
            return n;
        }
        static int close_data(void *ptr) {
            struct cookie_data *s=ptr; s->closes++;
            if(s->fail==3){errno=EIO;return -1;}
            return 0;
        }
        static fpos_t seek_data(void *ptr,fpos_t offset,int whence) {
            struct cookie_data *s=ptr;
            if(whence==SEEK_CUR) offset+=s->offset;
            if(whence==SEEK_END) offset+=s->size;
            if(offset<0 || offset>s->size){errno=EINVAL;return -1;}
            s->offset=offset;return offset;
        }
        static fpos64_t seek_data64(void *ptr,fpos64_t offset,int whence) {
            if(offset>16 || offset< -16){errno=EINVAL;return -1;}
            return seek_data(ptr,offset,whence);
        }'''


def checks():
    for suffix in ('', '64'):
        name = 'funopen' + suffix
        start = 'struct cookie_data s={0};' + f'''
            FILE *f={name}(&s,read_data,write_data,seek_data{suffix},close_data);
            if(!f) return 51;'''
        yield name, 'short writes retried, seek, short reads and close once', start + r'''
            char buf[8]={0};
            ok=fwrite("ab\0cd",1,5,f)==5 && !fflush(f) && s.size==5 && !memcmp(s.bytes,"ab\0cd",5) &&
               !fseek(f,-4,SEEK_END) && ftell(f)==1 && fread(buf,1,6,f)==4 && feof(f) &&
               !memcmp(buf,"b\0cd",4) && !s.closes && !fclose(f) && s.closes==1;'''
        yield name, 'bad seek keeps current cursor', start + '''
            ok=fputs("abc",f)>=0 && !fflush(f) && fseek(f,-4,SEEK_CUR)!=0 && s.offset==3 &&
               !fclose(f) && s.closes==1;'''
        yield name, 'reject missing read and write callbacks', f'''
            struct cookie_data s={{0}};errno=0;
            ok=!{name}(&s,NULL,NULL,NULL,close_data) && errno==EINVAL && !s.closes;'''
        yield name, 'reader failure sets error instead of EOF', start + '''
            s.fail=1;errno=0;ok=fgetc(f)==EOF && ferror(f) && !feof(f) && errno==EIO &&
               !fclose(f) && s.closes==1;'''
        yield name, 'flush failure closes once', start + '''
            s.fail=2;errno=0;ok=fputc('a',f)=='a' && fflush(f)==EOF && ferror(f) && errno==ENOSPC &&
               !s.size && !fclose(f) && s.closes==1;'''
        yield name, 'failure returned by close', start + '''
            s.fail=3;errno=0;ok=fclose(f)==EOF && errno==EIO && s.closes==1;'''
        yield name, 'write only, no seek hook', f'''
            struct cookie_data s={{0}}; FILE *f={name}(&s,NULL,write_data,NULL,close_data);
            if(!f) return 52;
            ok=fputs("abc",f)>=0 && !fflush(f) && s.size==3 && fseek(f,0,SEEK_SET)!=0 &&
               !fclose(f) && s.closes==1;'''
        yield name, 'failure during close flush still runs close hook', start + '''
            s.fail=2;errno=0;ok=fputs("xyz",f)>=0 && !s.size && fclose(f)==EOF &&
               errno==ENOSPC && !s.size && s.closes==1;'''
        yield name, 'clear error and retry after failed write', start + '''
            s.fail=2; if(fputs("xyz",f)<0 || fflush(f)!=EOF || !ferror(f)) return 53;
            clearerr(f); s.fail=0;
            ok=!ferror(f) && fputs("new",f)>=0 && !fflush(f) && !fclose(f) &&
               s.size==3 && !memcmp(s.bytes,"new",3) && s.closes==1;'''
