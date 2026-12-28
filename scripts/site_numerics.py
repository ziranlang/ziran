"""Publish the native numerical tests with explicit domains and tolerances."""
import hashlib
from html import escape
import json
from pathlib import Path
import site_evidence

ROOT = Path(__file__).resolve().parents[1]
ASSET = ROOT / 'site/assets/numerics.json'
IEEE = 'https://standards.ieee.org/ieee/754/6210/'
C99 = 'https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1256.pdf'
INFO = {
    'ieee754': ('Floating-point interchange', 'IEEE 754', IEEE, 'Binary16, binary32 and binary64',
                'Python struct supplies the reference bytes. Both byte orders cover every binary16 pattern and selected binary32 and binary64 patterns. NaNs are checked by class. Rounding cases straddle halfway values.'),
    'libm': ('Elementary functions', 'C99', C99, '22 real functions',
             'Each function uses 256 seeded finite inputs in its real domain. Results must be within two units in the last place of a 180-bit mpmath reference rounded to binary64.'),
    'summation': ('Accurate summation', 'IEEE 754', IEEE, 'Finite binary64 sums',
                  'Each sum is compared with an exact rational sum rounded once to binary64. The inputs include cancellation and subnormal values.'),
    'number-conversion': ('Number conversion', 'C99', C99, 'Decimal and power-of-two bases',
                          'The portable parser is compared with the native C reference for decimal and integer inputs. Shortest decimal digits and exponents for positive finite binary64 values are checked against Python repr, including every representable power of two.'),
    'blas': ('Complex matrix products', 'BLAS', 'https://www.netlib.org/blas/', 'Complex double precision',
             'Matrix and column products are compared with NumPy using relative and absolute tolerances of 1e-12.'),
    'lapack': ('Linear systems and factorizations', 'LAPACK', 'https://www.netlib.org/lapack/', 'LU, Cholesky, QR, SVD and eigenpairs',
               'Solutions, triangular factors, singular values, pseudoinverses and Hermitian eigenvalues are compared with NumPy using relative and absolute tolerances of 1e-12. QR and eigenvector checks verify reconstruction or residuals and orthogonality. Separate cases require rejection of singular or non-positive-definite inputs.'),
    'ecma-numbers': ('ECMAScript number operations', 'ECMA-262', 'https://tc39.es/ecma262/multipage/numbers-and-dates.html#sec-math', '32-bit conversions and Math operations',
                     'The C99 scalar operations are compared with V8 in Node.js. Each operation uses 256 edge pairs and 4,096 seeded binary64 pairs. Signed zeros must match bit for bit. NaNs are checked by class.'),
    'integer-math': ('Integer arithmetic', 'Python', 'https://docs.python.org/3.13/library/math.html#number-theoretic-functions', 'GCD, LCM and integer square root',
                     'Python integer arithmetic supplies exact answers. Signed operands for GCD and LCM fit in 27 bits, including zero. Square root cases include zero and the values immediately below, at and above perfect squares within the binary64 exact integer range.'),
}
TOTALS = {'ieee754': 164856, 'libm': 5632, 'summation': 2048, 'number-conversion': 38582,
          'blas': 36, 'lapack': 300, 'ecma-numbers': 39168, 'integer-math': 12288}


REQUIRED = {'tests/coverage/numerics/probe.c', 'tests/coverage/numerics/run.py', 'modules/bytes/ieee754.h',
            *('modules/math/' + name for name in ('bigint.h', 'decimal.h', 'digits.h', 'libm.h', 'numeric.c',
               'random.h', 'scalar.h', 'sum.h', 'ziran_linalg.h', 'ziran_math.h', 'tests/libm.c', 'tests/scalar.c', 'tests/sum.c'))}


def validate(data):
    results = data['results']
    if results.keys() != INFO.keys() or not REQUIRED.issubset(data['inputs']):
        raise ValueError('Missing numerical suite or source evidence')
    for key, rows in results.items():
        if any(type(n) != int or n <= 0 for n in rows.values()) or sum(rows.values()) != TOTALS[key]:
            raise ValueError(f'Incomplete numerical results for {key}')
    for path, digest in data['inputs'].items():
        source = (ROOT / path).resolve()
        if not source.is_relative_to(ROOT) or not source.is_file() or hashlib.sha256(source.read_bytes()).hexdigest() != digest:
            site_evidence.changed('site/assets/numerics.json', f'Rerun python3 tests/coverage/numerics/run.py after changes to {path}')
    return results


def publish(catalog, card, tag, page, ring):
    asset = ASSET.read_bytes()
    data = json.loads(asset)
    token = hashlib.sha256(asset).hexdigest()[:12]
    for key, rows in validate(data).items():
        title, reference, href, scope, note = INFO[key]
        total = sum(rows.values())
        counts = total, 0, 0
        catalog[key] = card(key, title, counts, tag_anchor=tag(key, href, title), category='Numbers & math',
                            scope=scope, url='/coverage/' + key, blob=' '.join([title, reference, scope, *rows]))
        table = ''.join(f'<tr><th scope="row">{escape(label)}</th><td data-label="Passed">{n:,} / {n:,}</td></tr>'
                        for label, n in rows.items())
        content = f'''<section><div class="suite-overview"><div><h1>{title}</h1>
        <p><strong>{total:,} / {total:,} checks passed</strong> · Native C99 · Linux</p>
        <p>{note}</p><p>Each check counts one input or matrix scenario. The percentage applies only to the listed checks. Full standard conformance and binary interface compatibility are outside this measurement.</p>
        <nav class="report-links"><a href="/coverage?category=Numbers%20%26%20math">Numbers &amp; math</a>
        <a href="{href}">{reference} reference</a><a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/numerics">Test source</a>
        <a href="/assets/numerics.json?v={token}">Results and source hashes</a></nav></div>{ring(key, title, counts)}</div>
        <div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">Behavior</th><th scope="col">Passed</th></tr></thead><tbody>{table}</tbody></table></div>
        <h2>Reproduce locally</h2><p>Run from the SDK root with a C99 compiler, Python, Node.js {escape(data['node'])}, NumPy {escape(data['numpy'])} and mpmath {escape(data['mpmath'])}.</p>
        <pre><code>python3 tests/coverage/numerics/run.py</code></pre><p>Measured {escape(data['utc'])}</p></section>'''
        page(key, title, scope, content)


def publication_problems(site):
    asset = (site / 'assets/numerics.json').read_bytes()
    token = hashlib.sha256(asset).hexdigest()[:12]
    data = json.loads(asset)
    catalog = ' '.join((site / 'coverage.html').read_text().split())
    problems = []
    for key, rows in validate(data).items():
        total = sum(rows.values())
        path = site / 'coverage' / (key + '.html')
        detail = ' '.join(path.read_text().split()) if path.is_file() else ''
        if (f'href="/coverage/{key}"' not in catalog or f'{INFO[key][0]} · {total:,} passed' not in catalog or
                f'/assets/numerics.json?v={token}' not in detail or f'{total:,} / {total:,} checks passed' not in detail):
            problems.append(f'Outdated numerical coverage for {key}')
    return problems
