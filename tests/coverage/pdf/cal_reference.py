"""Regenerate the fixed CalRGB swatches via Little CMS, outside the reader suite."""
import ctypes as ct

XYZ = ct.c_double * 3
adapt = ct.CDLL('liblcms2.so.2').cmsAdaptToIlluminant
adapt.argtypes = [ct.POINTER(XYZ)] * 4
adapt.restype = ct.c_int
D65 = XYZ(.950455927052, 1, 1.089057750760)
D50 = XYZ(.96422, 1, .82521)
primaries = [(.412390799266, .212639005872, .019330818716),
             (.357584339384, .715168678768, .119194779795),
             (.180480788402, .072192315361, .950532152250)]
identity = [(1, 0, 0), (0, 1, 0), (0, 0, 1)]
# W3C CSS Color 4, XYZ D65 to linear sRGB.
inverse = [(12831/3959, -329/214, -1974/3959),
           (-851781/878810, 1648619/878810, 36519/878810),
           (705/12673, -2585/12673, 705/667)]


def encode(v):
    v = max(0, min(1, v))
    return round(255 * (12.92*v if v <= .0031308 else 1.055*v**(1/2.4) - .055))


def reference(rgb, white, matrix, gamma):
    abc = [(v/255)**power for v, power in zip(rgb, gamma)]
    src = XYZ(*(sum(c*v for c, v in zip(row, abc)) for row in zip(*matrix)))
    dest = XYZ()
    if not adapt(dest, white, D65, src):
        raise ValueError('invalid illuminant')
    return bytes(encode(sum(c*v for c, v in zip(row, dest))) for row in inverse).hex()


if __name__ == '__main__':
    for white, matrix, gamma in [(D65, primaries, (1, 1, 1)), (D50, primaries, (1, 1, 1)),
                                 (D65, identity, (1, 1, 1)), (D65, primaries, (2, 1, 3))]:
        print([reference(rgb, white, matrix, gamma) for rgb in
               [(64, 128, 192), (128, 128, 128), (192, 96, 64), (32, 64, 128)]])
    for gamma in (1, 2):
        print([encode((v/255)**gamma) for v in (0, 64, 128, 255)])
