"""Exercise Android's exported DEFLATE block routines with real stream state."""


def declarations():
    yield '''#include <zlib.h>
    extern void _tr_init(struct internal_state *);
    extern void _tr_align(struct internal_state *);
    extern void _tr_flush_bits(struct internal_state *);
    extern void _tr_stored_block(struct internal_state *, char *, unsigned long, int);
    extern void _tr_flush_block(struct internal_state *, char *, unsigned long, int);
    extern int _tr_tally(struct internal_state *, unsigned, unsigned);

    static Bytef source[65536], encoded[65536], decoded[65536];
    static int pending(z_stream *s, unsigned bytes, int bits) {
        unsigned n=0; int b=0;
        return deflatePending(s,&n,&b)==Z_OK && n==bytes && b==bits;
    }
    static int drain(z_stream *s) {
        unsigned n=0; int b=0;
        if(deflatePending(s,&n,&b)!=Z_OK || b || !n || n>=sizeof encoded) return 0;
        encoded[n]=0xa5;
        s->next_out=encoded; s->avail_out=n;
        return deflate(s,Z_NO_FLUSH)==Z_OK && s->total_out==n && !s->avail_out &&
               encoded[n]==0xa5 && pending(s,0,0);
    }
    static int round_trip(z_stream *s, unsigned size) {
        z_stream in={0};
        if(!drain(s) || inflateInit2(&in,-15)!=Z_OK) return 0;
        in.next_in=encoded; in.avail_in=s->total_out;
        in.next_out=decoded; in.avail_out=sizeof decoded;
        decoded[size]=0x5a;
        int match=inflate(&in,Z_FINISH)==Z_STREAM_END && !in.avail_in &&
                  in.total_out==size && decoded[size]==0x5a && !memcmp(decoded,source,size);
        return inflateEnd(&in)==Z_OK && match;
    }
    static int reset_tree(z_stream *s,int bits) {
        if(deflatePrime(s,bits,255)!=Z_OK || _tr_tally(s->state,0,99)) return 0;
        _tr_init(s->state);
        if(!pending(s,0,0)) return 0;
        _tr_flush_block(s->state,NULL,0,1);
        return round_trip(s,0) && s->total_out==2 && encoded[0]==3 && encoded[1]==0;
    }
    static int align_tree(z_stream *s,int count) {
        for(int i=1;i<=count;i++) {
            _tr_align(s->state);
            if(!pending(s,10*i/8,10*i%8)) return 0;
        }
        source[0]=0xab;
        _tr_stored_block(s->state,(char *)source,1,1);
        return round_trip(s,1);
    }
    static int flush_bits(z_stream *s,int prefix) {
        if(deflatePrime(s,prefix,0)!=Z_OK) return 0;
        _tr_flush_block(s->state,NULL,0,0);
        if(!pending(s,0,10+prefix)) return 0;
        _tr_flush_bits(s->state);
        if(!pending(s,(10+prefix)/8,(10+prefix)%8)) return 0;
        _tr_flush_bits(s->state);
        _tr_stored_block(s->state,NULL,0,1);
        unsigned word=(2u<<prefix)|(1u<<(10+prefix));
        unsigned n=(13+prefix+7)/8;
        if(!drain(s) || s->total_out!=n+4) return 0;
        for(unsigned i=0;i<n;i++) if(encoded[i]!=((word>>(8*i))&255)) return 0;
        return !encoded[n] && !encoded[n+1] && encoded[n+2]==255 && encoded[n+3]==255;
    }
    static int stored(z_stream *s,unsigned n,int last) {
        for(unsigned i=0;i<n;i++) source[i]=(i*37+11)&255;
        _tr_stored_block(s->state,(char *)source,n,last);
        if(!pending(s,n+5,0)) return 0;
        if(!last) _tr_stored_block(s->state,NULL,0,1);
        return round_trip(s,n) && encoded[0]==last && encoded[1]==(n&255) &&
               encoded[2]==(n>>8) && encoded[3]==(~n&255) && encoded[4]==((~n>>8)&255);
    }
    static int tally_limit(z_stream *s,int memory) {
        int limit=(1<<(memory+6))-1;
        for(int i=1;i<=limit;i++) {
            if(_tr_tally(s->state,0,i&255)!=(i==limit)) return 0;
        }
        return pending(s,0,0);
    }
    static int copy_tree(z_stream *s,unsigned memory) {
        z_stream other={0};
        unsigned n=(1u<<(memory+6))-2;
        for(unsigned i=0;i<n;i++) {
            source[i]=65+i%3;
            if(_tr_tally(s->state,0,source[i])) return 0;
        }
        if(deflateCopy(&other,s)!=Z_OK) return 0;
        int ok=_tr_tally(s->state,0,1) && _tr_tally(other.state,0,2);
        source[n]=1;
        _tr_flush_block(s->state,NULL,n+1,1);
        ok=ok && round_trip(s,n+1);
        source[n]=2;
        _tr_flush_block(other.state,NULL,n+1,1);
        ok=ok && round_trip(&other,n+1);
        return deflateReset(&other)==Z_OK && deflateEnd(&other)==Z_OK && ok;
    }
    static int reset_symbols(z_stream *s,int keep) {
        if(_tr_tally(s->state,0,8)) return 0;
        int rc=keep ? deflateResetKeep(s) : deflateReset(s);
        if(rc!=Z_OK) return 0;
        _tr_flush_block(s->state,NULL,0,1);
        return round_trip(s,0);
    }
    static int match_run(z_stream *s,unsigned distance,unsigned length) {
        for(unsigned i=0;i<distance;i++) {
            source[i]=(i*31+7)&255;
            if(_tr_tally(s->state,0,source[i])) return 0;
        }
        for(unsigned i=distance;i<distance+length;i++) source[i]=source[i-distance];
        if(_tr_tally(s->state,distance,length-3)) return 0;
        _tr_flush_block(s->state,NULL,distance+length,1);
        return round_trip(s,distance+length) && (encoded[0]&7)==3;
    }
    static int choose_block(z_stream *s,unsigned n,int level) {
        for(unsigned i=0;i<n;i++) {
            source[i]=level ? (i&1)+65 : (i*17)&255;
            if(level && _tr_tally(s->state,0,source[i])) return 0;
        }
        _tr_flush_block(s->state,(char *)source,n,1);
        return round_trip(s,n) && (encoded[0]&7)==(level ? 5 : 1) &&
               (level ? s->total_out<n/2 : s->total_out==n+5);
    }
    static int flush_tree(z_stream *s,unsigned n,unsigned literal,int last) {
        for(unsigned i=0;i<n;i++) {
            source[i]=literal;
            if(_tr_tally(s->state,0,literal)) return 0;
        }
        _tr_flush_block(s->state,NULL,n,last);
        if(s->data_type!=(n && literal==65 ? Z_TEXT : Z_BINARY)) return 0;
        if(!last) {
            source[n++]=90;
            if(_tr_tally(s->state,0,90)) return 0;
            _tr_flush_block(s->state,NULL,1,1);
        }
        return round_trip(s,n) && (encoded[0]&7)==2+last;
    }'''


def stream(call, memory=8, level=6, strategy='Z_FIXED'):
    return f'''z_stream s={{0}};
        if(deflateInit2(&s,{level},Z_DEFLATED,-15,{memory},{strategy})==Z_OK) {{
            ok={call};
            if(deflateReset(&s)!=Z_OK || deflateEnd(&s)!=Z_OK) ok=0;
        }}'''


def checks():
    for bits in range(1, 8):
        yield '_tr_init', f'discard a literal and {bits} primed bits', stream(f'reset_tree(&s,{bits})')
    for count in range(1, 9):
        yield '_tr_align', f'{count} empty fixed blocks before stored data', stream(f'align_tree(&s,{count})')
    for bits in range(7):
        yield '_tr_flush_bits', f'flush {10+bits} bits twice', stream(f'flush_bits(&s,{bits})')
    for last in (0, 1):
        for size in (0, 1, 2, 255, 256, 257, 4096, 32768, 65525):
            yield '_tr_stored_block', f'{size} bytes, final={last}', stream(f'stored(&s,{size},{last})')
        for size, literal in ((0, 0), (1, 0), (1, 65), (4, 65), (15, 0), (33, 65), (256, 65)):
            yield '_tr_flush_block', f'{size} copies of {literal}, final={last}', stream(
                f'flush_tree(&s,{size},{literal},{last})')
    for level in (0, 1, 6, 9):
        for size in (256, 1024, 4096):
            yield '_tr_flush_block', f'level {level}, {size} bytes, default strategy', stream(
                f'choose_block(&s,{size},{level})', level=level, strategy='Z_DEFAULT_STRATEGY')
    for memory in (1, 2, 4, 8, 9):
        yield '_tr_tally', f'full symbol buffer at memory level {memory}', stream(
            f'tally_limit(&s,{memory})', memory)
    for memory in range(1, 10):
        yield '_tr_tally', f'independent last symbol in copied stream, memory {memory}', stream(
            f'copy_tree(&s,{memory})', memory, strategy='Z_DEFAULT_STRATEGY')
    for keep in (0, 1):
        yield '_tr_flush_block', f'discard symbols after reset, keep={keep}', stream(
            f'reset_symbols(&s,{keep})')
    for distance in (1, 3, 5, 17, 257):
        for length in (3, 11, 130, 258):
            yield '_tr_tally', f'distance {distance}, length {length}', stream(
                f'match_run(&s,{distance},{length})')
