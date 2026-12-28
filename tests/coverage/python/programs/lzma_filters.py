# Covers: stdlib.lzma stdlib._lzma
import lzma
import _lzma

for spec in ({'id': lzma.FILTER_LZMA1}, {'id': lzma.FILTER_LZMA2, 'dict_size': 123456},
             {'id': lzma.FILTER_LZMA1, 'dict_size': 65536, 'lp': 2, 'lc': 1, 'pb': 0},
             {'id': lzma.FILTER_DELTA, 'dist': 256}, {'id': lzma.FILTER_X86},
             {'id': lzma.FILTER_ARM, 'start_offset': 64}):
    props = _lzma._encode_filter_properties(spec)
    print(props.hex(), sorted(_lzma._decode_filter_properties(spec['id'], props).items()))
