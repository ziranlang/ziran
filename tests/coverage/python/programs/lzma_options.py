# Covers: stdlib.lzma stdlib._lzma
import _lzma
import lzma

raw = (b'flock ' * 11 + b'rock ' * 13 + b'flock of birds\0') * 9
for mode in (lzma.MODE_FAST, lzma.MODE_NORMAL):
    for mf in (lzma.MF_BT2, lzma.MF_BT3, lzma.MF_BT4, lzma.MF_HC3, lzma.MF_HC4):
        spec = dict(id=lzma.FILTER_LZMA2, mode=mode, mf=mf, nice_len=31, depth=5, dict_size=8192)
        packer = _lzma.LZMACompressor(filters=[spec])
        packed = packer.compress(raw) + packer.flush()
        print(mode, mf, len(packed) < len(raw), lzma.decompress(packed) == raw)
for name, number in (('mode', 0), ('mode', 3), ('nice_len', 1), ('nice_len', 274),
                     ('mf', 0), ('mf', 21), ('depth', -1), ('depth', 4294967296)):
    option = {'id': lzma.FILTER_LZMA2, name: number}
    try:
        lzma.LZMACompressor(filters=[option])
    except (ValueError, lzma.LZMAError) as exc:
        print(type(exc).__name__, str(exc))
for preset in (0, 4, 6):
    packed = lzma.compress(raw, preset=preset | lzma.PRESET_EXTREME)
    print(lzma.decompress(packed) == raw)
