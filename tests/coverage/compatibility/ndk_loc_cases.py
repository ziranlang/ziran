"""Android DNS LOC resource records with explicit wire bytes and normalized text."""

# RDATA only, without the DNS owner name, type, class, TTL or length.
RECORDS = (
    ('0 N 0 E 0m', '00121613800000008000000000989680',
     '0 00 00.000 N 0 00 00.000 E 0.00m 1.00m 10000.00m 10.00m'),
    ('0 N 0 E', '00121613800000008000000000989680',
     '0 00 00.000 N 0 00 00.000 E 0.00m 1.00m 10000.00m 10.00m'),
    ('10 1 2.345 N 45 9 59.12 E -34.56m 2m 6m 0.1m', '002262118226448989b110d000988900',
     '10 01 02.345 N 45 09 59.120 E -34.56m 2.00m 6.00m 0.10m'),
    ('23 S 46 W 760m', '001216137b109280762125000099bf60',
     '23 00 00.000 S 46 00 00.000 W 760.00m 1.00m 10000.00m 10.00m'),
    ('90 N 180 W 10m', '00121613934fd90059604e0000989a68',
     '90 00 00.000 N 180 00 00.000 W 10.00m 1.00m 10000.00m 10.00m'),
    ('10 E 20 N 45m', '00121613844aa200822551000098a814',
     '20 00 00.000 N 10 00 00.000 E 45.00m 1.00m 10000.00m 10.00m'),
    ('91 N 181 W 0m', '001216139386c78059295f8000989680',
     '91 00 00.000 N 181 00 00.000 W 0.00m 1.00m 10000.00m 10.00m'),
    ('30 N 4 E 5m 0m 0m 0m', '00000000866ff30080dbba0000989874',
     '30 00 00.000 N 4 00 00.000 E 5.00m 0.00m 0.00m 0.00m'),
    ('12 n 4 w -0.01m', '0012161382932e007f2446000098967f',
     '12 00 00.000 N 4 00 00.000 W -0.01m 1.00m 10000.00m 10.00m'),
    ('0 s 0 w -100000m', '00121613800000008000000000000000',
     '0 00 00.000 N 0 00 00.000 E -100000.00m 1.00m 10000.00m 10.00m'),
    ('0 N 0 E 0.009m 123m 0.04m 8.1m', '00144082800000008000000000989680',
     '0 00 00.000 N 0 00 00.000 E 0.00m 100.00m 0.04m 8.00m'),
    (' 0 N 0 E', '00121613800000008000000000989680',
     '0 00 00.000 N 0 00 00.000 E 0.00m 1.00m 10000.00m 10.00m'),
    ('0N 0E', '00121613800000008000000000989680',
     '0 00 00.000 N 0 00 00.000 E 0.00m 1.00m 10000.00m 10.00m'),
    ('10 75 78.4567 N 1 W 1m', '00121613826b2d987fc91180009896e4',
     '11 16 18.456 N 1 00 00.000 W 1.00m 1.00m 10000.00m 10.00m'),
    ('5 N 2 E +25.52', '001216138112a880806ddd000098a078',
     '5 00 00.000 N 2 00 00.000 E 25.52m 1.00m 10000.00m 10.00m'),
    ('1 N 2 W -0.5m 0.3m', '003116138036ee807f9223000098964e',
     '1 00 00.000 N 2 00 00.000 W -0.50m 0.30m 10000.00m 10.00m'),
    ('1 N 2 W junk', '001216138036ee807f92230000989680',
     '1 00 00.000 N 2 00 00.000 W 0.00m 1.00m 10000.00m 10.00m'),
    ('1 N 2 W 3m 145.6m 0.01m 1.6m', '001410128036ee807f922300009897ac',
     '1 00 00.000 N 2 00 00.000 W 3.00m 100.00m 0.01m 1.00m'),
)


def declarations():
    yield '''#include <resolv.h>
    #ifdef __ANDROID__
    extern int __loc_aton(const char *, unsigned char *);
    extern const char *__loc_ntoa(const unsigned char *, char *, size_t);
    #endif'''


def checks():
    for source, packet, normalized in RECORDS:
        values = ','.join(map(str, bytes.fromhex(packet)))
        yield '__loc_aton', f'encode {source!r}', f'''
            unsigned char expected[]={{{values}}}, out[18]; memset(out,83,sizeof out);
            int n=__loc_aton("{source}",out+1);
            ok=n==16 && !memcmp(out+1,expected,16) && out[0]==83 && out[17]==83;'''
        yield '__loc_ntoa', f'decode {source!r}', f'''
            const unsigned char packet[]={{{values}}}; char out[128];
            const char *p=__loc_ntoa(packet,out,sizeof out);
            ok=p==out && !strcmp(out,"{normalized}");'''
    for source in ('', 'xx', '0 N 0 N', '1 S 5 N', '10 E 10 W', '1 N', '1 W 2'):
        yield '__loc_aton', f'reject {source!r}', f'''
            unsigned char out[16], guard[16]; memset(out,83,16); memset(guard,83,16);
            ok=!__loc_aton("{source}",out) && !memcmp(out,guard,16);'''
    for version in (0, 32):
        _, packet, text = RECORDS[-1]
        values = ','.join(map(str, bytes.fromhex(packet)))
        if version:
            text = '; error: unknown LOC RR version'
        for size in (0, 1, 2, 16, len(text), len(text) + 1, 128):
            prefix = text[:max(0, size - 1)]
            yield '__loc_ntoa', f'version {version} capacity {size}', f'''
                unsigned char packet[]={{{values}}}; packet[0]={version};
                char out[130]; memset(out,83,sizeof out);
                const char *p=__loc_ntoa(packet,out+1,{size});
                ok=p==out+1 && out[0]==83 && out[{size + 1}]==83 &&
                   (!{size} || !strcmp(p,"{prefix}"));'''
