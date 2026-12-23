# Covers: package.numpy
import numpy as np
a = np.array([3.0, 1.0, 2.0])
s = np.sort_complex(a)
print(s.dtype, np.real(s), np.imag(s), s.real, s.imag, [float(x) for x in np.real(s)], np.real(s).dtype)
print(np.real(np.array([1+2j, 3])), np.array([1+2j]).imag, np.real(1+2j), np.imag([1, 2]), np.real(a))
for x in (1, 1.5, True): print(hasattr(x, '__abs__'), hasattr(x, 'item'))
print(np.real_if_close(s), np.abs(np.emath.sqrt(-9)+4), np.conj(np.array([1+2j])), np.angle(np.array([1j])))
c = np.array([1+2j, 3-1j])
print(np.conj(c), np.conjugate(c), +c, np.positive(c), np.real_if_close(c), np.real(c), np.imag(c))
print(np.real_if_close(np.array([1+1e-20j])), np.real_if_close([1, 2]), np.conj([1, 2]), np.array([1+2j], dtype='complex64').real.dtype, np.real(np.array([1+2j], dtype='complex64')).dtype)
