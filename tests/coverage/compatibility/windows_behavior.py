"""Compare portable Win32 calls with recorded Windows observations and PE imports."""

from hashlib import sha256
import json
from pathlib import Path
import platform
import re
from statistics import median
import subprocess
import tempfile
from time import perf_counter_ns

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DIRECT2D = HERE.parent / 'direct2d'
SOURCE = HERE / 'windows-cases.c'
COMPILER = ROOT / 'build/ziran-compile'
RUNNER = ROOT / 'build/ziran-run'
PORTABLE = HERE.parent / 'portable.ts'
PREFIX = 'x86_64-w64-mingw32-'
BACKENDS = ('zx', 'portable', 'native')

# Each symbol has a Windows observation and independent checks. The checks
# constrain the original API observation and earn no extra inventory credit.
GRAPHICS = {
    'libd2d1.a:D2D1CreateFactory': {'graphics_object': '1'},
    'libdwrite.a:DWriteCreateFactory': {'text_object': '1'},
    'libd2d1.a:D2D1MakeRotateMatrix': {'quarter_turn': '0 -1000 1000 0 -10000 4000'},
    'libd2d1.a:D2D1MakeSkewMatrix': {'opposite_shears': '1000 -1000 1000 1000 -7000 -3000'},
    'libd2d1.a:D2D1IsMatrixInvertible': {'negative_determinant': '1'},
    'libd2d1.a:D2D1InvertMatrix': {
        'reflection_success': '1', 'reflection_inverse': '0 250 500 0 4000 -1500',
    },
}


WINE = HERE / 'windows-msvcrt-wine.txt'
WINE_SHA256 = '78328167231f09f4111a9de55e4c0e486be9a592542c9bc4d74190df7606e29b'
CRT = ('strlen', 'strchr', 'strrchr', 'strstr', 'strpbrk', 'strspn', 'strcspn',
       'memchr', 'strcmp', 'strncmp', 'memcmp', 'memcpy', 'memmove', 'memset',
       'strcpy', 'strncpy', 'strcat', 'strncat')
EXTENDED = HERE / 'windows-extended-wine.txt'
EXTENDED_SHA256 = '518478e4cbf658d242c5ee42d56a37e87838951ac324d0f22083201acf148223'
IMPORT_HEADER = HERE / 'windows-imports.h'
PROBE_FILES = (SOURCE, HERE / 'windows-crt.h', IMPORT_HEADER, WINE, EXTENDED)
ADDITIONAL_CRT = """
    isalnum isalpha iscntrl isdigit isgraph islower isprint ispunct isspace isupper isxdigit
    iswalnum iswalpha iswcntrl iswdigit iswgraph iswlower iswprint iswpunct iswspace iswupper iswxdigit
    tolower toupper towlower towupper
    wcslen wcschr wcsrchr wcsstr wcspbrk wcsspn wcscspn wcscmp wcsncmp wcscpy wcsncpy wcscat wcsncat
    strtol strtoul strtod wcstol wcstoul wcstod atoi atol atof mbtowc mblen wctomb mbstowcs wcstombs
    sin cos tan asin acos atan sinh cosh tanh exp log log10 sqrt fabs floor ceil atan2 fmod pow
    sinf cosf tanf asinf acosf atanf sinhf coshf expf logf log10f sqrtf floorf ceilf atan2f fmodf powf
    ldexp frexp modf modff abs labs div ldiv qsort bsearch strcoll wcscoll strxfrm wcsxfrm strtok
""".split()
CASES = {
    **GRAPHICS,
    **{f'libmsvcrt.a:{name}': {} for name in (*CRT, *ADDITIONAL_CRT)},
    'libole32.a:CoCreateInstance': {},
}


def command(*args):
    return subprocess.check_output(args, cwd=ROOT, text=True, timeout=180)


def observations(output):
    values = {}
    for line in output.splitlines():
        key, _, value = line.partition(' ')
        if not key or not value or key in values:
            raise ValueError(f'Invalid Windows observation: {line}')
        values[key] = value
    return values


def wine_reference():
    values = {}
    for path, digest, names in [(WINE, WINE_SHA256, CRT),
                                (EXTENDED, EXTENDED_SHA256, [*ADDITIONAL_CRT, 'CoCreateInstance'])]:
        raw = path.read_bytes()
        if sha256(raw).hexdigest() != digest:
            raise ValueError(f'Changed Windows under Wine recording: {path.name}')
        rows = observations(raw.decode())
        if rows.keys() != set(names) or values.keys() & rows.keys():
            raise ValueError(f'Unexpected Windows under Wine symbols: {path.name}')
        values.update(rows)
    return values


def reference():
    # The Direct2D reader verifies the original Windows recording's SHA-256.
    recorded = observations(command('python3', DIRECT2D / 'reference.py'))
    wine = wine_reference()
    expected = {}
    for entry, checks in CASES.items():
        name = entry.split(':')[1]
        source = recorded if entry in GRAPHICS else wine
        expected[entry] = {name: source[name], **checks}
    return expected


def check_imports(dump):
    imports = set()
    archive = None
    for line in dump.splitlines():
        dll = re.fullmatch(r'\s*DLL Name: (\S+)\.dll\s*', line, re.I)
        if dll:
            archive = f'lib{dll[1].lower()}.a'
        elif archive and re.match(r'^\s*[0-9a-fA-F]+\s+', line):
            imports.add(f'{archive}:{line.split()[-1]}')
    missing = CASES.keys() - imports
    if missing:
        raise ValueError(f'Missing Win32 imports: {sorted(missing)}')


def compare(symbols, expected, outputs):
    if set(outputs) != set(BACKENDS) or set(expected) != set(CASES):
        raise ValueError('Incomplete Windows comparison')
    if not CASES.keys() <= set(symbols) or len(symbols) != len(set(symbols)):
        raise ValueError('Missing or duplicate Windows inventory symbol')
    keys = {name for cases in expected.values() for name in cases}
    for backend, observed in outputs.items():
        if observed.keys() != keys:
            raise ValueError(f'Unexpected {backend} observations: {sorted(observed.keys() ^ keys)}')
    results = []
    for entry, cases in expected.items():
        backends = {}
        for backend, actual in outputs.items():
            values = {name: actual[name] for name in cases}
            backends[backend] = dict(passed=values == cases, observations=values)
        status = 'pass' if all(row['passed'] for row in backends.values()) else 'fail'
        results.append(dict(id=entry, status=status, expected=cases, backends=backends))
    return results


def inputs():
    files = [*PROBE_FILES, Path(__file__), HERE / 'native.py', HERE / 'windows.json',
             DIRECT2D / 'inventory.json', DIRECT2D / 'reference.txt', DIRECT2D / 'reference.py',
             COMPILER, RUNNER, PORTABLE, ROOT / 'build/libzx.a',
             *sorted((ROOT / 'modules/direct2d').glob('*.h'))]
    return {str(p.relative_to(ROOT)): sha256(p.read_bytes()).hexdigest() for p in files}


def measure(inventory, samples=0):
    symbols = inventory['symbols']
    digest = sha256(('\n'.join(symbols) + '\n').encode()).hexdigest()
    pin = json.loads((HERE / 'windows.json').read_text())
    if (any(inventory[key] != value for key, value in pin.items()) or
            digest != pin['sha256'] or len(symbols) != pin['total']):
        raise ValueError('Windows inventory does not match the pin')
    before = inputs()
    expected = reference()
    with tempfile.TemporaryDirectory(prefix='windows-coverage-') as scratch:
        folder = Path(scratch)
        pe, image, binary = (folder / f'calls{ext}' for ext in ('.exe', '.zx', ''))
        command(PREFIX + 'gcc', '-std=c99', '-O2', '-fno-builtin', '-include', 'modules/direct2d/system.h',
                '-include', IMPORT_HEADER, SOURCE, '-o', pe, '-ld2d1', '-ldwrite', '-luuid', '-lole32')
        check_imports(command(PREFIX + 'objdump', '-p', pe))
        # Keep Wine and its services isolated from any existing desktop session.
        wine_version = command('wine', '--version').strip()
        wine = observations(command(
            'env', '-u', 'DISPLAY', '-u', 'WAYLAND_DISPLAY', '-u', 'XAUTHORITY',
            '-u', 'DBUS_SESSION_BUS_ADDRESS', 'HARMONY_DESKTOP_RECOVERY=0',
            f'WINEPREFIX={folder}/wine', 'WINEDEBUG=-all', 'xvfb-run', '-a',
            'sh', '-c', 'wine "$1"; rc=$?; wineserver -w; exit "$rc"', 'probe', pe))
        changed = [name for name, value in wine_reference().items() if wine.get(name) != value]
        if changed:
            raise ValueError(f'Windows under Wine disagrees with the pinned observations: {changed}')
        command(COMPILER, 'source', SOURCE, '-o', image)
        command(COMPILER, 'build', image, '--target', 'native', '-o', binary)
        commands = {'zx': [RUNNER, image], 'portable': ['node', PORTABLE, image], 'native': [binary]}
        outputs = {key: observations(command(*args)) for key, args in commands.items()}
        results = compare(symbols, expected, outputs)
        timings = {key: [] for key in commands}
        order = list(commands)
        for _ in range(samples):
            for key in order:
                start = perf_counter_ns()
                output = command(*commands[key])
                elapsed = perf_counter_ns() - start
                if observations(output) != outputs[key]:
                    raise ValueError(f'Non-repeatable Windows result on {key}')
                timings[key].append(elapsed)
            order = order[1:] + order[:1]
        artifacts = {p.name: sha256(p.read_bytes()).hexdigest() for p in (pe, image, binary)}
    after = inputs()
    if before != after:
        changed = sorted(k for k in before.keys() | after.keys() if before.get(k) != after.get(k))
        raise ValueError(f'Windows measurement inputs changed: {changed}')
    count = sum(row['status'] == 'pass' for row in results)
    report = {key: value for key, value in inventory.items() if key != 'symbols'}
    report.update(verified=count, failed=len(results) - count, untested=len(symbols) - len(results),
                  missing=len(symbols) - count, results=results, inputs=before, artifacts=artifacts,
                  wine_version=wine_version, imports=sorted(CASES),
                  scope='Direct2D and DirectWrite use the pinned Windows recording. MSVCRT and OLE32 use '
                        'Windows under Wine. Each PE import is checked against its DLL and each '
                        'case runs on ZX, portable and Linux native. Unlisted symbols are untested.')
    if samples:
        # A repeatable mismatch still costs time. Keep it out of passing benchmarks.
        key = 'diagnostic_timings' if report['failed'] else 'benchmark'
        report[key] = dict(host=platform.platform(), samples_ns=timings,
                           metric='Launch to exit including stdout, one warmup, rotating order',
                           median_ns={k: median(v) for k, v in timings.items()})
    return report
