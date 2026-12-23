import numpy as np

# Arrays, their types and their text. Each case is compared with CPython and NumPy 2.
def show(name, value):
    try:
        result = value()
        for i, item in enumerate(result if isinstance(result, tuple) else (result,)):
            print(f'{name}.{i} => {str(item)!r}')
            if isinstance(item, np.ndarray):
                print(f'{name}.{i} repr => {repr(item)!r}')
    except Exception as error:
        print(f'{name} => {type(error).__name__} {error}')


a = np.arange(12).reshape(3, 4); f = np.array([[1.5, -2.25], [0.125, 8]]); c = np.array([1+2j, 3-1j]); s = np.array(['pear', 'fig', 'kiwi']); u = np.array([250, 7], dtype=np.uint8); g = np.array([1.1, 2.2], dtype=np.float32); n = np.array([1, np.nan, 3]); big = np.arange(2000); b3 = np.arange(24).reshape(2, 3, 4); b = np.array([True, False, True])
show('0', lambda: (a.sum(axis=(0, 1)), b3.sum(axis=(0, 2)), b3.max(axis=1), b3.mean(axis=2, keepdims=True)))
show('1', lambda: (a.std(axis=0), a.var(ddof=1), np.var(f), np.std(f, axis=1), np.median(f), np.percentile(a, 30), np.quantile(f, [0.25, 0.5]), np.percentile(a, [10, 90], axis=1)))
show('2', lambda: (a.cumsum(), a.cumsum(axis=1), a.cumprod(axis=0), f.cumsum(axis=0), b.sum(), b.mean(), a.prod(axis=0), u.sum(), g.sum(), g.mean()))
show('3', lambda: (np.nansum(n), np.nanmean(n), np.nanmax(n), n.max(), n.min(), np.argmax(n), np.nanargmax(n), np.nanstd(n), np.sum(n)))
show('4', lambda: (a.argmax(), a.argmax(axis=0), a.argmin(axis=1), a.ptp if False else np.ptp(a, axis=0), np.any(a > 10, axis=1), np.all(a >= 0), np.count_nonzero(a), np.count_nonzero(a > 3, axis=0)))
show('5', lambda: (a[1], a[-1, -1], a[:, 1], a[1:, ::2], a[::-1], a[..., 0], a[None].shape, a[:, None, :].shape, a[[0, 2], [1, 3]], a[[0, 2]], a[a > 5], a[:, [0, 0]], a[[True, False, True]], a[1, [0, 1]], b3[:, 0, [1, 2]], b3[[0, 1], :, [1, 2]]))
show('6', lambda: a[3]); show('6b', lambda: a[0, 5]); show('6c', lambda: a[0, 0, 0]); show('6d', lambda: a['x']); show('6e', lambda: a[1.5]); show('6f', lambda: a[np.array([True, False])])
def w1():
    x = a.copy(); v = x[1]; v[0] = 99; x[:, 1] = [7, 8, 9]; x[2] += 5; x[x > 50] = -1; x[0, 1:3] = 0; y = x.T; y[0, 0] = 42; r = x.reshape(4, 3); r[3, 2] = 77; x[..., 3] *= 2; q = x[::2, ::2]; q[:] = -q; return x, v, y, r, q
show('7', w1)
def w2():
    x = np.zeros(4, dtype=int); x[1] = 2.9; x[[0, 0, 3]] = [5, 6, 7]; return x
show('8', w2); 
def w3(): x = np.zeros(3); x[:] = [1, 2]
show('8b', w3)
def w4(): x = np.arange(3); x += 1.5
show('8c', w4)
def w5(): x = np.arange(3); x /= 2
show('8d', w5)
def w6():
    x = np.arange(5.0); y = x; y -= 1; y **= 2; y //= 2; y %= 3; return x, x is y
show('8e', w6)
show('9', lambda: (a + f)); show('9b', lambda: a + np.array([1, 2, 3])); show('9c', lambda: a @ a)
show('10', lambda: (a + np.array([10, 20, 30, 40]), a * np.array([[1], [2], [3]]), a / 0 if False else a % 5, 5 - a, a // 3, -a // 5, -a % 5, f // 1, f % 1, -f % 3, divmod(f, 2), f ** 2, 2.0 ** a, a ** 0.5))
show('11', lambda: (c, c * c, c.real, c.imag, c.conj(), abs(c), c.dtype, c.sum(), c + 1, np.sqrt(np.array([-1+0j])), c / (1+1j), c == 1+2j))
show('12', lambda: (s, s.dtype, s == 'fig', s[0], np.sort(s), s.tolist(), repr(s), np.unique(s), s.argsort(), 'fig' in s, np.char if False else 0))
show('13', lambda: (u, u + 10, u.dtype, u * 2, ~u, u << 1, g, g * 2, repr(g), g + 1, g + 1.5, (g + f).dtype if False else g.dtype, u + a[0, :2], (u + np.int8(1)).dtype if False else 0, np.float32(1.5) + 1))
show('14', lambda: (n, repr(n), np.isnan(n), n == n, np.array([np.inf, -np.inf, 1.0]), np.nan_to_num(n), n[~np.isnan(n)]))
show('15', lambda: (big, repr(big), big.reshape(40, 50), np.zeros((1001,)), repr(np.zeros((30, 40)))))
show('16', lambda: (np.array([1e10, 1.0]), np.array([1e-10, 1.0]), np.array([123456789.123, 0.5]), np.array([1e300, 1e-300]), np.array([0.1 + 0.2, 100.0]), np.array([1234567.0, 0.001]), np.array([1e5, 1e-4]), np.array([99999999.0]), np.array([1e8]), np.array([1/3]), np.array([1e16, 1])))
show('17', lambda: (b3, repr(b3), repr(f), repr(np.array([[1.0, 2.0]])), repr(np.zeros((0, 3))), repr(np.array([], dtype=int)), np.zeros((2, 0)), repr(np.array(3)), repr(np.array('x')), repr(b), repr(a > 3)))
show('18', lambda: (np.linspace(0, 1, 7), np.linspace(1, 10, 4, endpoint=False), np.linspace(0, 1, 5, retstep=True), np.arange(3.0), np.arange(0, 1, 0.1), np.arange(10, 0, -3), np.arange(0.5, 3), np.logspace(0, 3, 4), np.geomspace(1, 1000, 4)))
show('19', lambda: (np.full((2, 2), 7), np.full(3, 2.5), np.full(2, 'x'), np.ones((2, 2), dtype=bool), np.zeros_like(a), np.ones_like(f), np.full_like(a, 2.7), np.eye(3, dtype=int), np.identity(2), np.empty((0,)), np.eye(2, 3, 1)))
show('20', lambda: (np.concatenate([a, a]), np.concatenate([a, a], axis=1), np.vstack([[1, 2], [3, 4]]), np.hstack([[1, 2], [3.5]]), np.stack([[1, 2], [3, 4]], axis=1), np.column_stack([[1, 2], [3, 4]]), np.append(a, 5), np.append([1.5], [2]), np.split(np.arange(6), 3), np.array_split(np.arange(7), 3), np.tile([1, 2], 2), np.repeat([1.5, 2], 2)))
show('21', lambda: (np.sort([3, 1, 2]), np.argsort([3, 1, 2]), np.sort(f), np.sort(f, axis=0), np.sort(f, axis=None), np.unique([1.5, 2, 1.5], return_counts=True), np.unique([3, 1, 3], return_index=True, return_inverse=True), np.searchsorted([1, 3, 5], 3), np.searchsorted([1, 3, 5], [0, 4]), np.union1d([1, 2], [2, 3]), np.intersect1d([1, 2], [2, 3]), np.setdiff1d([1, 2], [2]), np.isin([1, 2, 3], [2])))
show('22', lambda: (np.where(a > 5, a, -1), np.where(a > 5, a, 0.5), np.where(a > 9), np.nonzero(b), np.argwhere(a > 9), np.select([a < 3, a > 8], [a, a * 10], 0), np.clip(a, 2, 8), a.clip(3, 7), a.clip(max=4), np.clip([1.5, 9], 2, 5), np.minimum(a, 3), np.maximum([1.5, 2], 1.7)))
show('23', lambda: (np.dot(a, a.T), np.dot([1, 2], [3, 4]), np.dot([1.5, 2], [2, 2]), np.outer([1, 2], [3, 4]), np.inner([1, 2], [3, 4]), np.cross([1, 0, 0], [0, 1, 0]), np.trace(a[:, :3]), np.diag([1, 2]), np.diag(a), np.tril(a), np.triu(a), np.kron([1, 2], [1, 1]), np.einsum('ij->j', a), a.T @ a, [1, 2, 3] @ a, np.matmul(a, [1, 1, 1, 1])))
show('24', lambda: (np.linalg.det([[1, 2], [3, 4]]), np.linalg.inv([[2, 0], [0, 4]]), np.linalg.norm([3, 4]), np.linalg.solve([[2, 0], [0, 4]], [2, 4]), np.linalg.matrix_rank([[1, 2], [2, 4]])))
show('25', lambda: (np.round(2.5), np.round([1.25, 2.675], 1), np.round(a), np.around(1234, -2), round(f[0, 1], 1), np.floor([1.5, -1.5]), np.ceil(a), np.rint([0.5, 1.5]), np.sign(a - 5), np.sign(-2.5), np.abs(-3), np.square(3), np.exp(0), np.log(np.array([1, 2])), np.sqrt(np.array([4, 9])), np.power(2, 3), np.mod(-7, 3), np.floor_divide(7, 2.0), np.hypot(3, 4), np.deg2rad(180), np.rad2deg(np.pi)))
show('26', lambda: (float(np.array([2])), int(np.array(3)), len(a), a.size, a.ndim, a.shape, a.T.shape, a.nbytes, a.itemsize, a.flatten(), a.tolist(), f.tolist(), a.item(3), f[0].tolist()))
show('27', lambda: (a.dtype == np.int64, a.dtype == int, a.dtype == 'int64', f.dtype == float, a.dtype != f.dtype, a.dtype.name, a.dtype.kind, np.issubdtype(a.dtype, np.integer), str(a.dtype), repr(s.dtype), b.dtype, isinstance(a, np.ndarray), type(a).__name__))
show('28', lambda: (a.astype(float)[0], f.astype(int), f.astype(str), np.array(['1', '2']).astype(int), np.array(['1.5']).astype(float), a.astype(bool)[0], b.astype(int), a.astype(np.float32).dtype, a.astype('float64').dtype, np.array([1, 2], dtype=float), np.array([1.7, 2], dtype=int), np.array([1, 2.5]), np.array([1, 'a']), np.array([True, 2]), np.array([[1, 2], [3, 4.5]]), np.asarray((1, 2)), np.array([None, 1])))
show('29', lambda: ([x for x in f], [int(x) for x in a[0]], sum(f[0]), max(f[0]), list(zip(a[0].tolist(), a[1].tolist())), f"{f[0, 0]:.3f}", f"{a[0, 1]}", '%d' % a[0, 1], '%.2f' % f[1, 1], str(f[1, 1]), f[1, 1], f[1, 1] == 8, a[0, 1] + 0.5, f[1, 1] * 2, {a[0, 1]: 1}, bool(a[0, 0]), f.max(), a.max(), f[1, 1] // 3))
show('30', lambda: (np.cov([1, 2, 3], [1, 2, 4]), np.corrcoef([1, 2, 3], [1, 2, 4]), np.histogram([1, 2, 1], bins=[0, 1, 2, 3]), np.bincount([1, 1, 2]), np.diff([1, 4, 9]), np.diff([1.5, 2]), np.gradient([1, 4, 9]), np.interp(2.5, [1, 2, 3], [3, 2, 0]), np.average([1, 2, 3], weights=[3, 2, 1]), np.average([1, 2]), np.convolve([1, 2], [1, 3]), np.polyfit([0, 1], [1, 3], 1).round(6), np.polyval([1, 2, 3], 2), np.meshgrid([1, 2], [3, 4]), np.cumsum([0.1] * 10), np.sum([0.1] * 10), np.mean([0.1] * 10)))
show('31', lambda: (np.flip([1, 2, 3]), np.fliplr(a), np.rot90(a), np.roll(a, 1), np.roll(a, 1, axis=0), np.expand_dims([1, 2], 0), np.squeeze([[1, 2]]), np.moveaxis(b3, 0, 2).shape, np.swapaxes(a, 0, 1), np.transpose(b3, (1, 0, 2)).shape, np.broadcast_to([1, 2], (2, 2)), np.insert([1, 2], 1, 9), np.delete([1, 2, 3], 1), np.pad([1, 2], 1), np.atleast_2d([1, 2]), np.ravel(a), np.triu_indices(2), np.indices((2, 2)), np.apply_along_axis(sum, 0, a), np.vectorize(lambda x: x * 2)([1, 2]), np.fromfunction(lambda i, j: i + j, (2, 2))))
show('32', lambda: (np.allclose([1.0], [1.0 + 1e-9]), np.isclose([1, 2], [1, 3]), np.array_equal([1, 2], [1, 2]), np.logical_and(b, True), np.logical_not(b), b & ~b, b | False, b ^ True, np.bitwise_and(6, 3), (a & 1), 1 << a[0], a >> 1, b + b, b * 3, np.isinf([np.inf, 1])))
show('33', lambda: b - b); show('33b', lambda: -b); show('33c', lambda: f & 1); show('33d', lambda: np.array([1, 2]) ** -1); show('33e', lambda: np.array([]).max()); show('33f', lambda: a.sum(axis=5)); show('33g', lambda: a.reshape(5, 5)); show('33h', lambda: np.concatenate([a, f]))
show('34', lambda: (a == None, a == 'x' if False else 0, (a == [0, 1, 2, 3]).all(), np.array([1, 2]) == np.array([1, 3]), a in [1] if False else 0, np.max([1, 5]), np.min([[1.5, 2]]), np.sum([1, 2]), np.sum([[1, 2], [3, 4]], axis=0), np.prod([1.5, 2]), np.mean([1, 2]), np.max([1.5, 2.0])))
