# Covers: stdlib.sys stdlib.sys.argv stdlib.sys.byteorder stdlib.sys.float_repr_style stdlib.sys.hash_info stdlib.sys.hexversion stdlib.sys.int_info stdlib.sys.maxsize stdlib.sys.modules stdlib.sys.path stdlib.sys.stderr stdlib.sys.version stdlib.sys.version_info
# Calls: stdlib.sys.get_int_max_str_digits stdlib.sys.getdefaultencoding stdlib.sys.getfilesystemencoding stdlib.sys.is_finalizing
import sys, math
print(sys.argv[1:], len(sys.argv), type(sys.argv), sys.version_info >= (3, 8), sys.version.split()[0], hex(sys.hexversion), sys.maxsize, sys.byteorder)
print(sys.getdefaultencoding(), sys.getfilesystemencoding(), sys.hash_info.modulus, sys.hash_info.inf, sys.int_info.bits_per_digit, sys.float_repr_style, sys.is_finalizing(), sys.get_int_max_str_digits())
print('__main__' in sys.modules, __name__ in sys.modules, sys.modules[__name__].math is math, type(sys.modules), sys.modules['__main__'].__name__, type(sys.path))
sys.modules['mine'] = 3; print(sys.modules['mine'], sys.modules.get('nothere'), sys.argv[0].split('/')[-1] == __file__.split('/')[-1])
sys.__stdout__.write('out\n')
class Tee:
    def write(self, s): got.append(s)
got = []; sys.stderr, old = Tee(), sys.stderr
sys.stderr.write('x'); sys.stderr = old; print(got)
