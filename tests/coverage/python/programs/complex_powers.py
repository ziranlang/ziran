# Covers: stdlib.cmath
import cmath
print(cmath.sqrt(-1), cmath.phase(1j), cmath.polar(1+1j), cmath.exp(0), (1+2j)**2, (1+2j)/(3-1j), complex("1+2j").imag, hash(1+0j)==hash(1), cmath.isclose(1,1), (2+0j)==2, cmath.rect(1,0), abs(3+4j), complex(1,2).real, (1.5+2j).conjugate().imag)
print((1+2j)**0.5, 2**(1j), (1+1j)**-2, 0j**2, (2+0j)**3)
try: 0j**-1
except Exception as e: print(type(e).__name__, e)
