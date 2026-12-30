"""Reproduce the independent native numerical measurements from the SDK root."""
from collections import Counter
import ctypes as c
from datetime import datetime, timezone
from fractions import Fraction
from decimal import Decimal
import hashlib
import json
import math
from pathlib import Path
import random
import struct
import subprocess
import tempfile

import mpmath as mp
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MATH = ROOT / 'modules/math'
CC = ['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-fno-fast-math', '-I', ROOT / 'modules']


def sources():
    units = [HERE / 'probe.c', MATH / 'numeric.c', *(MATH / 'tests' / f'{name}.c' for name in ('scalar', 'sum', 'libm'))]
    deps = subprocess.check_output(CC + ['-MM', '-MT', 'object', *units], text=True)
    files = {Path(word).resolve() for word in deps.split() if word not in ('object:', chr(92))}
    files.add(HERE / 'run.py')
    return {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(files)}


def check(ok, *details):
    if not ok:
        raise ValueError(details)


def floats(lib):
    lib.unpack.argtypes = [c.c_char_p, c.c_int, c.c_int]
    lib.unpack.restype = c.c_double
    lib.pack.argtypes = [c.c_void_p, c.c_double, c.c_int, c.c_int]
    lib.pack.restype = None
    rng = random.Random(754)
    counts = Counter()
    for width, code in [(2, 'e'), (4, 'f'), (8, 'd')]:
        if width == 2:
            bits = range(65536)
        else:
            fraction = 23 if width == 4 else 52
            sign = 1 << (8 * width - 1)
            inf = sign - (1 << fraction)
            edges = [0, 1, (1 << fraction) - 1, 1 << fraction, inf - 1, inf, inf + 1]
            bits = edges + [x | sign for x in edges] + [rng.getrandbits(8 * width) for _ in range(8192)]
        out = c.create_string_buffer(width)
        for big, order in enumerate(('little', 'big')):
            fmt = ('>' if big else '<') + code
            label = f'binary{width * 8} · {order} endian'
            for value in bits:
                raw = value.to_bytes(width, order)
                expected, = struct.unpack(fmt, raw)
                actual = lib.unpack(raw, width, big)
                if math.isnan(expected):
                    check(math.isnan(actual), label, value)
                else:
                    check(struct.pack('d', actual) == struct.pack('d', expected), label, value)
                    lib.pack(out, expected, width, big)
                    check(out.raw == raw, label, value)
                counts[label] += 1
            if width < 8:
                for base in (0., 2.**(-14 if width == 2 else -126), 1., 2., 100.):
                    integer = int.from_bytes(struct.pack(fmt, base), order)
                    for delta in range(8):
                        x, y = [struct.unpack(fmt, (integer + i).to_bytes(width, order))[0] for i in (delta, delta + 1)]
                        mid = (x + y) / 2
                        for v in (math.nextafter(mid, x), mid, math.nextafter(mid, y)):
                            for signed in (v, -v):
                                lib.pack(out, signed, width, big)
                                check(out.raw == struct.pack(fmt, signed), label, signed)
                                counts[label + ' · rounding'] += 1
    return counts


def elementary(lib):
    rng = random.Random(1999)
    counts = Counter()
    names = 'acos acosh asin asinh atan atanh cbrt cos cosh exp expm1 log log10 log1p log2 sin sinh tan tanh atan2 hypot pow'
    with mp.workprec(180):
        for name in names.split():
            fn = getattr(lib, 'probe_' + name)
            binary = name in ('atan2', 'hypot', 'pow')
            fn.argtypes = [c.c_double] * (2 if binary else 1)
            fn.restype = c.c_double
            oracle = {'log2': lambda x: mp.log(x, 2), 'pow': mp.power,
                      'cbrt': lambda x: mp.sign(x) * mp.root(abs(x), 3)}.get(name) or getattr(mp, name)
            domain = (-10, 10)
            if name in ('acos', 'asin', 'atanh'):
                domain = (-1, 1)
            elif name in ('log', 'log10', 'log2', 'pow'):
                domain = (0.01, 10)
            elif name == 'acosh':
                domain = (1, 100)
            elif name == 'log1p':
                domain = (-0.99, 10)
            for _ in range(256):
                args = [rng.uniform(*domain)] + ([rng.uniform(-8, 8)] if binary else [])
                expected = float(oracle(*map(mp.mpf, args)))
                actual = fn(*args)
                check(math.isfinite(actual) and abs(actual - expected) <= 2 * math.ulp(expected), name, args, actual, expected)
                counts[name] += 1
    return counts


def sums(lib):
    lib.total.argtypes = [c.c_void_p, c.c_int]
    lib.total.restype = c.c_double
    rng = random.Random(53)
    counts = Counter()
    for _ in range(512):
        high = math.ldexp(rng.random(), rng.randrange(1, 1024))
        low = math.ldexp(rng.random(), rng.randrange(-1074, 0))
        for label, values in [('Cancellation', [high, low, -high]), ('Subnormal inputs', [low, 2**-1074, -low]),
                              ('Halfway rounding', [1., 2**-53, low]),
                              ('Mixed exponents', [math.ldexp(rng.uniform(-1, 1), rng.randrange(-1074, 1000)) for _ in range(32)])]:
            rng.shuffle(values)
            exact = float(sum(map(Fraction, values)))
            actual = lib.total((c.c_double * len(values))(*values), len(values))
            check(struct.pack('d', exact) == struct.pack('d', actual), label, values, actual, exact)
            counts[label] += 1
    return counts


def shortest(lib):
    lib.shortest.argtypes = [c.c_double, c.c_char_p, c.POINTER(c.c_int)]
    lib.shortest.restype = c.c_int
    digits, exp = c.create_string_buffer(18), c.c_int()
    rng = random.Random(17)
    samples = [math.ldexp(1., i) for i in range(-1074, 1024)]
    samples.extend(struct.unpack('<d', rng.randrange(1, 0x7ff0000000000000).to_bytes(8, 'little'))[0]
                   for _ in range(8192))
    for x in samples:
        size = lib.shortest(x, digits, c.byref(exp))
        ref = Decimal(repr(x)).normalize()
        check(digits.raw[:size].decode() == ''.join(map(str, ref.as_tuple().digits)) and exp.value == ref.adjusted() + 1,
              x, digits.raw[:size], exp.value, ref)
    return len(samples)


def matrices(lib):
    d, i = c.c_void_p, c.c_int
    for name, args in {'product': [d, d, d, i, i, i], 'solve': [d, d, i, i], 'cholesky': [d, d, i, i],
                       'singular': [d, d, i, i], 'qr': [d, d, i, i], 'inverse_svd': [d, d, i, i],
                       'hermitian': [d, d, i, i]}.items():
        func = getattr(lib, name)
        func.argtypes = args
        func.restype = None if name in ('product', 'qr') else c.c_int
    rng = np.random.default_rng(314159)
    def matrix(m, n):
        return rng.normal(size=(m, n)) + 1j * rng.normal(size=(m, n))
    def ptr(a):
        check(a.flags.c_contiguous, a.shape)
        return c.c_void_p(a.ctypes.data)
    blas, lapack = Counter(), Counter()
    for n in (1, 2, 3, 5, 8, 13):
        for m in (1, n, n + 2):
            for p in (1, 3):
                a, b = matrix(m, n), matrix(n, p)
                out = np.empty((m, p), dtype=np.complex128)
                lib.product(ptr(a), ptr(b), ptr(out), m, n, p)
                np.testing.assert_allclose(out, a @ b, rtol=1e-12, atol=1e-12)
                blas['Complex matrix product' if p > 1 else 'Complex matrix × column'] += 1
                s = np.empty(min(m, n))
                check(lib.singular(ptr(a), ptr(s), m, n), 'SVD convergence', m, n)
                np.testing.assert_allclose(s, np.linalg.svd(a, compute_uv=False), rtol=1e-12, atol=1e-12)
                lapack['Singular values'] += 1
                k = min(m, n)
                r, q = a.copy(), np.empty((m, k), dtype=np.complex128)
                lib.qr(ptr(r), ptr(q), m, n)
                np.testing.assert_allclose(q.conj().T @ q, np.eye(k), atol=1e-12, rtol=1e-12)
                np.testing.assert_allclose(q @ np.triu(r[:k]), a, atol=1e-12, rtol=1e-12)
                lapack['Householder QR · reconstruction and orthogonality'] += 1
                pinv = np.empty((n, m), dtype=np.complex128)
                check(lib.inverse_svd(ptr(a), ptr(pinv), m, n), 'pseudoinverse convergence')
                np.testing.assert_allclose(pinv, np.linalg.pinv(a), atol=1e-12, rtol=1e-12)
                lapack['Moore-Penrose pseudoinverse'] += 1
                square = matrix(n, n)
                ref = np.linalg.solve(square, b)
                check(lib.solve(ptr(square), ptr(b), n, p), 'solve', n)
                np.testing.assert_allclose(b, ref, rtol=1e-12, atol=1e-12)
                lapack['Pivoted LU · multiple right-hand sides' if p > 1 else 'Pivoted LU · one right-hand side'] += 1
                gram = a.conj().T @ a + np.eye(n)
                for upper in (0, 1):
                    eig, vec = gram.copy(), np.empty_like(gram)
                    check(lib.hermitian(ptr(eig), ptr(vec), n, upper), 'eigenvalue convergence')
                    w = np.linalg.eigvalsh(gram)
                    np.testing.assert_allclose(eig.diagonal(), w, atol=1e-12, rtol=1e-12)
                    np.testing.assert_allclose(gram @ vec, vec * w, atol=1e-12, rtol=1e-12)
                    np.testing.assert_allclose(vec.conj().T @ vec, np.eye(n), atol=1e-12, rtol=1e-12)
                    lapack['Hermitian eigenpairs · upper' if upper else 'Hermitian eigenpairs · lower'] += 1
                    result = np.empty_like(gram)
                    check(lib.cholesky(ptr(gram), ptr(result), n, upper), 'cholesky', n)
                    np.testing.assert_allclose(result, np.linalg.cholesky(gram, upper=bool(upper)), rtol=1e-12, atol=1e-12)
                    lapack['Cholesky · upper' if upper else 'Cholesky · lower'] += 1
        zero = np.zeros((n, n), dtype=np.complex128)
        rhs = matrix(n, n)
        check(not lib.solve(ptr(zero), ptr(rhs), n, n), 'singular solve')
        check(not lib.cholesky(ptr(zero), ptr(rhs), n, 0), 'semidefinite matrix')
        lapack['Singular system rejected'] += 1
        lapack['Non-positive-definite input rejected'] += 1
    return blas, lapack


def ecma(lib):
    # Preserve signed zeros, infinities and NaNs across the V8 boundary.
    rng = random.Random(262)
    edges = [0., -0., .5, -.5, 1.5, -1.5, math.inf, -math.inf, math.nan,
             math.nextafter(.5, 0), math.nextafter(-.5, -1), 2**31, 2**32 - 1, 2**53, -2**53, 5e-324]
    pairs = [(x, y) for x in edges for y in edges]
    pairs.extend(struct.unpack('<dd', rng.randbytes(16)) for _ in range(4096))
    script = """
    const input = require('fs').readFileSync(0);
    const result = Buffer.alloc(input.length / 2 * 9);
    let offset = 0;
    for (let i = 0; i < input.length; i += 16) {
      const x = input.readDoubleLE(i), y = input.readDoubleLE(i + 8);
      for (const v of [x >>> 0, x | 0, Math.round(x), Math.sign(x), Math.clz32(x), Math.imul(x, y),
                       Math.fround(x), Math.min(x, y), Math.max(x, y)]) offset = result.writeDoubleLE(v, offset);
    }
    process.stdout.write(result);
    """
    raw = subprocess.check_output(['node', '-e', script], input=b''.join(struct.pack('<dd', *xy) for xy in pairs))
    names = 'ToUint32 ToInt32 Math.round Math.sign Math.clz32 Math.imul Math.fround Math.min Math.max'.split()
    lib.ecma_numbers.argtypes = [c.c_double, c.c_double, c.POINTER(c.c_double)]
    lib.ecma_numbers.restype = None
    counts = Counter()
    out = (c.c_double * len(names))()
    for (x, y), refs in zip(pairs, struct.iter_unpack('<9d', raw), strict=True):
        lib.ecma_numbers(x, y, out)
        for name, actual, ref in zip(names, out, refs, strict=True):
            check(math.isnan(actual) if math.isnan(ref) else struct.pack('d', actual) == struct.pack('d', ref),
                  name, x, y, actual, ref)
            counts[name] += 1
    return counts


def integers(lib):
    rng = random.Random(313)
    counts = Counter()
    for name in ('gcd', 'lcm', 'isqrt'):
        operation = getattr(lib, 'zx_math_' + name)
        operation.argtypes = [c.c_double] * (1 if name == 'isqrt' else 2)
        operation.restype = c.c_double
        oracle = getattr(math, name)
        for i in range(4096):
            if name == 'isqrt':
                n = rng.randrange(1, 94906265)
                args = [n * n + (i % 3) - 1 if i else 0]
            else:
                args = [rng.randrange(-2**26, 2**26) if i % k else 0 for k in (17, 19)]
            check(operation(*args) == oracle(*args), name, args)
            counts[name] += 1
    return counts


def collect(tmp):
    before = sources()
    check(np.__version__ == '2.2.4' and mp.__version__ == '1.3.0', 'reference version')
    for test in ('scalar', 'libm', 'sum'):
        exe = tmp / test
        subprocess.run([ROOT / 'tests/standalone-cc', *CC[1:], MATH / 'tests' / (test + '.c'), MATH / 'numeric.c', '-lm', '-o', exe], check=True)
        output = subprocess.check_output([exe], text=True)
        if test == 'scalar':
            check('25752 strtod differential' in output and '2540 integer differential' in output, output)
        print(output.strip())
    so = tmp / 'numerics.so'
    subprocess.run(CC + ['-fPIC', '-shared', HERE / 'probe.c', MATH / 'numeric.c', '-lm', '-o', so], check=True)
    lib = c.CDLL(str(so))
    results = {'ieee754': floats(lib), 'libm': elementary(lib), 'summation': sums(lib),
               'number-conversion': {'Decimal to binary64': 25752, 'Radix 2, 4, 8, 16 and 32': 2540}}
    results['number-conversion']['Shortest binary64 decimal digits'] = shortest(lib)
    results['blas'], results['lapack'] = matrices(lib)
    results['ecma-numbers'], results['integer-math'] = ecma(lib), integers(lib)
    check(sources() == before, 'Numerical sources changed during execution')
    for key, counts in results.items():
        print(key, sum(counts.values()))
    return dict(utc=datetime.now(timezone.utc).isoformat(timespec='seconds'), inputs=before,
                node=subprocess.check_output(['node', '-v'], text=True).strip(),
                numpy=np.__version__, mpmath=mp.__version__, results=results)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        report = collect(Path(directory))
    (ROOT / 'website/site/assets/numerics.json').write_text(json.dumps(report, indent=2) + '\n')
