"""Compare Android libz encoder lookups with the DEFLATE symbol boundaries."""


def declarations():
    yield '''#include <zlib.h>
extern const unsigned char _length_code[256];
extern const unsigned char _dist_code[512];'''


def checks():
    # RFC 1951, section 3.2.5. Use the inclusive base of each symbol and
    # an exclusive sentinel to exercise every valid input, including 258.
    lengths = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35,
               43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258, 259]
    distances = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                 8193, 12289, 16385, 24577, 32769]
    for code, (start, stop) in enumerate(zip(lengths, lengths[1:])):
        yield '_length_code', f'lengths {start} through {stop-1}, symbol {257+code}', f'''
            ok=1;for(int n={start};n<{stop};n++)if(_length_code[n-3]!={code})ok=0;'''
    for code, (start, stop) in enumerate(zip(distances, distances[1:])):
        yield '_dist_code', f'distances {start} through {stop-1}, symbol {code}', f'''
            ok=1;for(int d={start-1};d<{stop-1};d++){{
                int slot=d<256?d:256+(d>>7);if(_dist_code[slot]!={code})ok=0;
            }}'''
    yield '_dist_code', 'unused long-distance slots', 'ok=!_dist_code[256] && !_dist_code[257];'
