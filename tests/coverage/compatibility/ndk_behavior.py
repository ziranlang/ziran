"""Compare C99 calls with the static NDK implementations on each measured ABI."""

from hashlib import sha256
from importlib import import_module
import json
import math
import os
from pathlib import Path
import platform
from statistics import median
import struct
import subprocess
import sys
import tempfile

import ndk_conversions as conversions
import ndk_mapped_ipc
import ndk_stdio as stdio
import ndk_process as process
import ndk_targets as targets

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
COMPILER = ROOT / 'build/ziran-compile'
RUNNER = ROOT / 'build/ziran-run'


COMPLEX = ('cacos casin catan ccos csin ctan cacosh casinh catanh ccosh csinh ctanh '
           'cexp clog csqrt conj cproj cpow').split()
MULTI = {name + suffix for name in COMPLEX + ['frexp', 'modf', 'remquo']
         for suffix in ('', 'f', 'l')}


CTYPE = ('isalnum isalpha isblank iscntrl isdigit isgraph islower isprint ispunct '
         'isspace isupper isxdigit tolower toupper').split()


def libc_cases():
    # Report C expressions as inputs. Normalize predicates and comparison
    # signs since C specifies neither the true value nor the magnitude.
    for name in CTYPE:
        test = '!!' if name.startswith('is') else ''
        yield name, [f'{test}{name}({code})' for code in (0, 9, 32, 33, 55, 65, 102, 122, 127, 255)]
    for name in ('abs', 'labs', 'llabs', 'imaxabs'):
        yield name, [f'{name}({x})' for x in (-319, 0, 477)]
    for name in ('div', 'ldiv', 'lldiv', 'imaxdiv'):
        yield name, [f'{name}({x}, {y}).{part}' for x, y in ((-17, 3), (19, -4), (6, 2))
                     for part in ('quot', 'rem')]
    for prefix, mem, literal, buf in [('str', 'mem', '', 'text'), ('wcs', 'wmem', 'L', 'wide')]:
        def strings(*values):
            return [literal + '"' + value + '"' for value in values]

        yield prefix + 'len', [f'{prefix}len({x})' for x in strings('', 'q', 'abracadabra')]
        for op in ('cmp', 'coll', 'ncmp'):
            limit = ', 3' if op == 'ncmp' else ''
            yield prefix + op, [f'sign({prefix}{op}({literal}"abc", {x}{limit}))'
                                for x in strings('abd', 'abc', 'ab')]
        for op in ('spn', 'cspn'):
            yield prefix + op, [f'{prefix}{op}({buf}, {x})' for x in strings('ab', 'r', 'xyz')]
        for op in ('chr', 'rchr'):
            yield prefix + op, [f'{prefix}{op}({buf}, {x}) == {where}'
                                for x, where in [('97', buf + (' + 4' if op == 'rchr' else '')),
                                                 ('0', buf + ' + 5'), ('120', 'NULL')]]
        yield prefix + 'pbrk', [f'{prefix}pbrk({buf}, {x}) == {where}'
                                for x, where in zip(strings('rb', 'r', 'xy'), [buf + ' + 1', buf + ' + 2', 'NULL'])]
        yield mem + 'cmp', [f'sign({mem}cmp({buf}, {x}, 3))' for x in strings('abc', 'abr', 'xyz')]
        yield mem + 'chr', [f'{mem}chr({buf}, 114, {n}) == {where}'
                            for n, where in [(0, 'NULL'), (2, 'NULL'), (3, buf + ' + 2')]]
        for op in ('cpy', 'ncpy', 'cat', 'ncat'):
            limit = ', 2' if op.startswith('n') else ''
            yield prefix + op, [f'{prefix}{op}({buf}, {x}{limit})'
                                for x in strings('', 'q', 'xyz')]
    yield 'wmemset', [f'wmemset(wide, 937, {n})' for n in (0, 1, 4)]
    yield 'wcsstr', ['wcsstr(wide, L"ra") == NULL', 'wcsstr(wide, L"br") == wide + 1',
                     'wcsstr(wide, L"") == wide']


process.register(stdio.check, stdio.WRAPPERS)
LIBC = {**dict(libc_cases()), **conversions.MEMORY, **conversions.NUMBERS,
        **conversions.MULTIBYTE, **conversions.WIDE, **conversions.STATEFUL,
        **{name: list(checks) for name, checks in stdio.CHECKS.items()}}


def libc_statement(name, expression):
    if name in stdio.CHECKS:
        return stdio.CHECKS[name][expression]
    if name in conversions.STATEFUL:
        return conversions.state_statement(name, expression)
    if name in conversions.NUMBERS:
        return conversions.number_statement(name, expression)
    if name in conversions.MULTIBYTE:
        return conversions.mb_statement(name, expression)
    wide = name.startswith('w')
    text = 'wide' if wide else 'text'
    kind, literal = ('wchar_t', 'L') if wide else ('char', '')
    if not name.startswith(('str', 'mem', 'wcs', 'wmem')):
        return f'  emit({expression});'
    declare = f'{kind} {text}[12] = {literal}"abrba";'
    if name.endswith('xfrm'):
        return (f'  {{ {declare} emit({expression}); '
                f'for (int i = 0; i < 12; i++) emit({text}[i]); }}')
    if width(name) == 13:
        # Include the returned pointer, terminator, padding and untouched tail.
        dest = expression.split('(', 1)[1].split(',', 1)[0]
        return (f'  {{ {declare} emit({expression} == {dest}); '
                f'for (int i = 0; i < 12; i++) emit({text}[i]); }}')
    return f'  {{ {declare} emit({expression}); }}'


def width(name):
    if name in stdio.CHECKS:
        return 1
    if name in conversions.NUMBERS and not name.startswith('ato'):
        return 2
    if name in conversions.MULTIBYTE:
        return conversions.mb_width(name)
    if name in LIBC and name.endswith(('cpy', 'cat', 'set', 'move', 'xfrm')):
        return 13
    return 2 if name in MULTI else 1


# Each fenv check starts from saved state, observes a change, and restores
# the environment before printing. FE_* bit assignments differ across targets.
MODES = ('FE_DOWNWARD', 'FE_UPWARD', 'FE_TOWARDZERO', 'FE_TONEAREST')
FLAGS = ('FE_INVALID', 'FE_DIVBYZERO', 'FE_OVERFLOW')
FENV = {
    'fesetround': 'fesetround(@) == 0 && fegetround() == @',
    'fegetround': 'fesetround(@) == 0 && fegetenv(&env) == 0 && fesetround(FE_TONEAREST) == 0 '
                  '&& fesetenv(&env) == 0 && fegetround() == @',
    'feclearexcept': 'feraiseexcept(@ | FE_INEXACT) == 0 && feclearexcept(@) == 0 '
                     '&& !fetestexcept(@) && fetestexcept(FE_INEXACT)',
    'feraiseexcept': 'feraiseexcept(@) == 0 && fetestexcept(@)',
    'fetestexcept': '!fetestexcept(@) && feraiseexcept(@) == 0 && fetestexcept(@)',
    'fegetexceptflag': 'feraiseexcept(@) == 0 && fegetexceptflag(&flags, @) == 0 '
                       '&& feclearexcept(@) == 0 && fesetexceptflag(&flags, @) == 0 && fetestexcept(@)',
    'fesetexceptflag': 'fegetexceptflag(&flags, @) == 0 && feraiseexcept(@ | FE_INEXACT) == 0 '
                       '&& fesetexceptflag(&flags, @) == 0 && !fetestexcept(@) && fetestexcept(FE_INEXACT)',
    'feholdexcept': 'feraiseexcept(@) == 0 && feholdexcept(&env) == 0 && !fetestexcept(@) '
                    '&& fesetenv(&env) == 0 && fetestexcept(@)',
    'fegetenv': 'feraiseexcept(@) == 0 && fegetenv(&env) == 0 && feclearexcept(@) == 0 '
                '&& fesetenv(&env) == 0 && fetestexcept(@)',
    'fesetenv': 'fegetenv(&env) == 0 && feraiseexcept(@) == 0 && fesetenv(&env) == 0 && !fetestexcept(@)',
    'feupdateenv': 'feraiseexcept(@) == 0 && feholdexcept(&env) == 0 && feraiseexcept(FE_INEXACT) == 0 '
                   '&& feupdateenv(&env) == 0 && fetestexcept(@) && fetestexcept(FE_INEXACT)',
}
NEIGHBORS = ('nextafter', 'nextafterf', 'nexttoward', 'nexttowardf')


def cases():
    for name, check in FENV.items():
        yield name, [check.replace('@', value) for value in (MODES if name.endswith('round') else FLAGS)], 0
    for name in NEIGHBORS:
        yield name, [f'{name}({args})' for args in ('1.0, 2.0', '1.0, 0.0', '-1.5, -2.0', '-1.5, 0.0')], 0
    for name, expressions in conversions.NANS.items():
        yield name, expressions, 0
    for name, expressions in LIBC.items():
        yield name, expressions, 0
    # Dyadic inputs are represented exactly at all three precisions. Compare
    # long double results after conversion to double (ZX uses binary64).
    for names, arguments in [
        ('acos asin atan cos sin tan asinh atanh cosh sinh tanh exp exp2 expm1 '
         'log1p cbrt fabs erf erfc', ('-0.75', '0.5', '0.125')),
        (' '.join(COMPLEX[:-1] + ['cabs', 'carg', 'creal', 'cimag']),
         ('0.5 + 0.25 * I', '-0.75 + 1.25 * I', '2.0 - 0.5 * I')),
        ('cpow', ('0.5 + 0.25 * I, 2.0', '-0.75 + 1.25 * I, 0.5 + I', '2.0 - 0.5 * I, -1.0')),
        ('frexp modf', ('-3.25', '0.125', '8.5')),
        ('remquo', ('5.5, 2.0', '-3.5, 1.0', '0.75, -0.5')),
        ('acosh', ('1.0', '1.25', '3.5')),
        ('sqrt log log10 log2 logb ilogb lgamma tgamma', ('0.5', '1.25', '8.0')),
        ('ceil floor nearbyint rint round trunc lrint llrint lround llround',
         ('-2.5', '2.5', '-3.75')),
        ('atan2 hypot fmod remainder copysign fdim fmax fmin',
         ('-3.25, 2.0', '1.5, -2.25', '5.5, 1.25')),
        ('pow', ('2.0, -3.0', '0.25, 0.5', '-3.0, 3.0')),
        ('ldexp scalbn scalbln', ('-1.25, 3', '0.75, -4', '2.0, 0')),
        ('fma', ('1.5, -2.0, 0.25', '3.25, 2.0, -6.0', '-0.5, -0.5, 1.0')),
    ]:
        for name in names.split():
            for suffix in ('', 'f', 'l'):
                yield name + suffix, arguments, 2e-6 if suffix == 'f' else 2e-13


def program():
    lines = ['#include <math.h>', '#include <complex.h>', '#include <stdio.h>',
             '#include <fenv.h>', '#include <inttypes.h>', '#include <stdlib.h>',
             '#include <string.h>', '#include <wchar.h>', '#include <wctype.h>',
             *stdio.HEADERS, *process.HEADERS, *stdio.WRAPPERS, *process.WRAPPERS,
             # Bionic's ctype.h defines static inlines. Request the real
             # external functions and require relocations for every call.
             '#ifdef __ANDROID__', *[f'extern int {name}(int);' for name in CTYPE],
             '#else', '#include <ctype.h>', '#endif',
             'static int compare_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }',
             'static int sign(int n) { return (n > 0) - (n < 0); }',
             'static void emit(double x) {',
             '  union { double value; unsigned words[2]; } u;',
             '  u.value = x;',
             '  printf(" %u %u", u.words[0], u.words[1]);',
             '}', 'static void emit_complex(double complex z) {',
             '  emit(creal(z));', '  emit(cimag(z));',
             '}', 'int main(void) {', *process.OUTPUT]
    for name, args, _ in cases():
        lines.append(f'  printf("{name}");')
        for arg in args:
            if name in FENV:
                lines.append('  { fenv_t saved, env; fexcept_t flags; '
                             'if (feholdexcept(&saved)) return 1; '
                             f'int ok = {arg}; '
                             'if (fesetenv(&saved)) return 1; emit(ok); }')
            elif name in NEIGHBORS or name in conversions.NANS:
                lines.append(f'  emit({arg});')
            elif name in LIBC:
                lines.append(libc_statement(name, arg))
            elif name.startswith(('frexp', 'modf', 'remquo')):
                kind = {'modf': 'double', 'modff': 'float', 'modfl': 'long double'}.get(name, 'int')
                lines.append(f'  {{ {kind} out = 0; emit({name}({arg}, &out)); emit(out); }}')
            elif name in MULTI:
                lines.append(f'  emit_complex({name}({arg}));')
            else:
                lines.append(f'  emit((double){name}({arg}));')
        lines.append('  printf("\\n");')
    return '\n'.join([*lines, '  return 0;', '}', ''])


def command(*args):
    return subprocess.check_output(args, cwd=ROOT, text=True, timeout=120)


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def parse(output):
    if not output.startswith(process.PREFIX):
        raise ValueError('Unexpected NDK standard output prefix')
    rows = output[len(process.PREFIX):].splitlines()
    if len(rows) != len(list(cases())):
        raise ValueError('Incomplete NDK behavior output')
    result = {}
    for row, (name, args, _) in zip(rows, cases()):
        key, *values = row.split()
        count = len(args) * width(name)
        if key != name or len(values) != 2 * count or key in result:
            raise ValueError(f'Unexpected NDK behavior row: {row}')
        result[key] = list(struct.unpack(f'<{count}d', struct.pack(f'<{2*count}I', *map(int, values))))
    return result


def compare(inventory, outputs, abi):
    checks = {}
    for name, args, tolerance in cases():
        expected = outputs['reference'][name]
        count = len(args) * width(name)
        if len(expected) != count or not all(map(math.isfinite, expected)):
            raise ValueError(f'Invalid NDK reference for {name}')
        if name in FENV and any(value != 1 for value in expected):
            raise ValueError(f'Unexpected NDK environment result for {name}: {expected}')
        if (name in conversions.STATEFUL or name in stdio.CHECKS) and any(value != 1 for value in expected):
            raise ValueError(f'Invalid NDK postcondition for {name}')
        if name in conversions.NANS and any(value != 1 for value in expected):
            raise ValueError(f'Invalid NaN classification from {name}')
        if name in LIBC and ((width(name) == 13 and not name.endswith('xfrm')) or ' == ' in args[0]):
            if any(value != 1 for value in expected[::width(name)]):
                raise ValueError(f'Unexpected NDK pointer result for {name}')
        results = {}
        for target in ('zx', 'native'):
            actual = outputs[target][name]
            passed = all(math.isclose(a, b, rel_tol=tolerance) and
                         math.copysign(1, a) == math.copysign(1, b)
                         for a, b in zip(actual, expected, strict=True))
            results[target] = dict(passed=passed, values=[v if math.isfinite(v) else str(v) for v in actual])
        status = 'pass' if all(row['passed'] for row in results.values()) else 'fail'
        checks[name] = dict(arguments=args, reference=expected, relative_tolerance=tolerance,
                            executors=results, status=status)
    rows = []
    for entry in inventory['symbols']:
        group, symbol = entry.split(':', 1)
        name = symbol.split('@@', 1)[0]
        lib = 'libc.so' if name == 'ldexp' or name in LIBC else 'libm.so'
        check = checks.pop(name, None) if group == f'{abi}/{lib}' else None
        rows.append(dict(id=entry, **(check or {'status': 'untested'})))
    if checks or len(rows) != inventory['total']:
        raise ValueError(f'NDK cases disagree with pinned inventory: {sorted(checks)}')
    return rows


def compare_targets(inventory, outputs, abis):
    # The same ZX image and native program must match every measured reference.
    # Keep results separate, including any host-dependent last-bit differences.
    tests = {abi: compare(inventory, dict(reference=outputs[abi], zx=outputs['zx'],
                                         native=outputs['native']), abi) for abi in abis}
    rows = []
    for index, entry in enumerate(inventory['symbols']):
        abi = entry.split('/', 1)[0]
        rows.append(tests[abi][index] if abi in tests else dict(id=entry, status='untested'))
    return rows


def compare_checks(inventory, outputs, abis, checks, libraries):
    """Only credit an exact library, ABI and symbol with all postconditions."""
    if set(outputs) != {*abis, 'zx', 'native'} or any(set(row) != set(checks) for row in outputs.values()):
        raise ValueError('Incomplete NDK extension calls')
    pending = {(abi, libraries.get(name, 'libc.so'), export): name
               for abi in abis for export, name in targets.exported_names(abi, checks).items()}
    rows = []
    for entry in inventory['symbols']:
        abi, symbol = entry.split('/', 1)
        library, versioned = symbol.split(':', 1)
        name = versioned.split('@@', 1)[0]
        key = abi, library, name
        if key not in pending:
            rows.append(dict(id=entry, status='untested'))
            continue
        name = pending.pop(key)
        arguments = list(checks[name])
        expected = outputs[abi][name]
        if not arguments or expected != [1] * len(arguments):
            raise ValueError(f'Invalid NDK postcondition for {abi}/{name}: {expected}')
        executors = {}
        for backend in ('zx', 'native'):
            values = outputs[backend][name]
            if len(values) != len(arguments) or set(values) - {0, 1}:
                raise ValueError(f'Invalid {backend} results for {name}')
            executors[backend] = dict(passed=values == expected, values=values)
        status = 'pass' if all(r['passed'] for r in executors.values()) else 'fail'
        rows.append(dict(id=entry, arguments=arguments, reference=expected,
                         relative_tolerance=0, executors=executors, status=status))
    if pending or len(rows) != inventory['total']:
        raise ValueError(f'NDK extensions disagree with pinned inventory: {sorted(pending)}')
    return rows


PROBES = {
    'extensions': 'Compare the Bionic extension probe',
    'posix': 'Check POSIX attributes, checked calls and resolver data',
    'threadexit': 'Check main-thread destructors before process finalizers',
    'finalizers': 'Check scoped and reentrant finalization and immediate exit',
    'usable': 'Check the exact size of live allocations after alignment, reuse and resize',
    'environ': 'Check inherited assignments, borrowed pointers and live environment vector order',
    'environment': 'Check process names, borrowed assignments and environment mutation',
    'quick': 'Check quick exit ordering, status and pending output',
    'console': 'Check wide stdout, redirected standard streams and exit handlers',
    'io': 'Compare streams, option parsing and descriptor settings',
    'records': 'Check DNS records and seeded generators',
    'special': 'Check Bessel functions, locale, signals and DNS presentation',
    'traps': 'Check explicit floating-point exceptions on x86 only',
    'objects': 'Check spawn file actions, catalogs, iconv and saved random state',
    'files': 'Check file, directory and timestamp operations',
    'ioctl': 'Check descriptor control requests and failure paths',
    'ifrelease': 'Check interface list ownership and release',
    'logmask': 'Check syslog mask changes and queries',
    'assertions': 'Check abort and assertion diagnostics with direct child signal observation',
    'socketops': 'Check local socket operations independently of listen',
    'listeners': 'Check listening queues and datagram rejection',
    'filelocks': 'Check open description locks and byte ranges',
    'splices': 'Check splice, tee and vmsplice transfers and flag rejection',
    'watchqueues': 'Check inotify queues and watch removal',
    'watchadd': 'Check inotify watch creation and updates',
    'sigdelivery': 'Check thread signals and queued delivery',
    'processkill': 'Check kill delivery and errors',
    'pipes': 'Check pipe transfers, open description locks and byte ranges',
    'timers': 'Check one-shot and periodic timer descriptors and readiness',
    'accounts': 'Check Android built-in user and application group lookups',
    'memfd': 'Check anonymous file creation, lifetime and sealing',
    'services': 'Check service names, ports, aliases and enumeration state',
    'diagnostics': 'Check formatted warnings, error state and resolver and signal messages',
    'err': 'Check fatal diagnostics with errno and exit handlers',
    'errx': 'Check fatal diagnostics without errno and exit handlers',
    'verr': 'Check fatal variadic diagnostics with errno and exit handlers',
    'verrx': 'Check fatal variadic diagnostics without errno and exit handlers',
    'zones': 'Check timezone handles, calendar conversions and process offsets',
    'calendar': 'Check dates, times, offsets and locale-specific parsing',
    'filenames': 'Check name-only temporary paths and IPC keys from file metadata',
    'priorities': 'Check scheduler priority limits for each policy',
    'entropy': 'Check random buffer bounds, uniform draws and resolver IDs',
    'randomdraws': 'Check bounded draws, entropy buffers and resolver IDs',
    'randomflags': 'Check getrandom lengths and flags on each kernel',
    'questions': 'Check offline DNS packet construction and question matching',
    'loc': 'Check offline DNS location encoding and bounded text output',
    'pathlimits': 'Check path and descriptor configuration and terminal name errors',
    'hostnames': 'Check numeric host entries and caller-owned address buffers',
    'cxxabi': 'Check Android system C++ allocation, deallocation and initialization guards',
    'nodes': 'Check node creation, named pipe I/O, descriptor aliases, readiness and hangups',
    'notify': 'Check inotify event masks, queues, watch identities, move cookies and descriptor lifetimes',
    'segments': 'Check System V shared memory creation, live aliases and detach',
    'shmctl': 'Check shared memory control and preserve IA32 IPC diagnostics',
    'semctl': 'Check semaphore controls on x86-64 and record the i686 IPC_64 diagnostic',
    'semops': 'Check private System V semaphore sets, atomic operations, undo limits and timeout expiry',
    'system': 'Check Bionic shell command evaluation and raw wait statuses',
    'mappings': 'Check private anonymous and file mappings, remapping, page removal, sync and advice',
    'self_vectors': 'Check scatter and gather transfers within the calling process across page boundaries',
    'pages': 'Check private page residency, protections, access faults and memory locks',
    'signal_stack': 'Check alternate signal stacks, nested delivery, nonlocal exits and alarm interruption',
    'intervals': 'Check process interval timers, alarms and blocked expiration signals',
    'logins': 'Check Android login name lookup, caller buffer limits and unsupported utmp operations',
    'hostfile': 'Check private hosts file enumeration, reverse lookups, alias lists and caller storage',
    'namedsem': 'Check named semaphore failures and preservation of unnamed semaphore state',
    'limits': 'Check self resource queries and changes to descriptor allocation limits',
    'properties': 'Check private Android property retrieval, enumeration, serial numbers and waits',
    'resstate': 'Check offline Bionic resolver initialization, query flags, server matching and host aliases',
    'volumes': 'Check filesystem statistics by path and descriptor, including symlinks and unlinked files',
    'libstate': 'Check Bionic character flags, stream objects and thread state across yields',
    'msgctl': 'Check queue controls on x86-64 and record the i686 IPC_64 diagnostic',
    'messages': 'Check private System V message queues, type selection, nonblocking capacity and copying',
    'senders': 'Check process and thread signals, queued payloads and pending masks in the caller',
    'metadata': 'Check file ownership, extended timestamps, mode changes and descriptor-relative metadata',
    'interfaces': 'Check local interface lists, address structures and Android network database results',
    'ttypairs': 'Check private terminal names, flags, input queues, process groups and window sizes',
    'ttycontrols': 'Check private terminal unlocking, raw I/O, sessions, flow control, break and drain',
    'alignment': 'Check aligned storage, resizing and release with ordinary heap operations',
    'schedset': 'Change and read back scheduling policy, priority and CPU affinity in fresh processes',
    'prctl': 'Check calling-thread name control, byte truncation and pthread interoperability',
    'machine': 'Check system information, process limits, scheduler queries and thread metadata',
    'printq': 'Compare local DNS message diagnostics on streams and standard output',
    'rrtext': 'Compare parsed and field-based offline DNS resource record text',
    'regex': 'Compare basic and extended regular expressions, byte spans and errors',
    'numeric': 'Check numeric address lists and host and service formatting',
    'sockets': 'Check local sockets, message boundaries and connection queues',
    'memstreams': 'Check memory, descriptor and cookie streams, including short writes and close errors',
    'sync': 'Check single-thread locks, local keys, semaphores and absolute waits',
    'waitops': 'Check descriptor waits, clocks and identity separately from epoll_pwait2',
    'pwait2': 'Check both epoll_pwait2 variants',
    'storeops': 'Check storage independent of kernel-specific range and attribute behavior',
    'storekernel': 'Check kernel-specific range, vector, ownership and attribute behavior',
    'readiness': 'Check pipe, counter and signal readiness, clocks, waits and process identity',
    'storage': 'Check file allocation, temporary files, transfers and descriptor ownership',
    'fileops': 'Check file operations independent of hard links',
    'linkmeta': 'Check hard links and metadata for symbolic links',
    'zlib': 'Check libz checksums and one-shot compression',
    'inflate': 'Check incremental decompression, history, headers and stream recovery',
    'deflate': 'Check streaming compression, dictionaries, flushes and gzip headers',
    'trees': 'Check Android libz block encoding, symbol buffers and bit alignment',
    'codetables': 'Check Android libz length and distance code tables',
    'back': 'Check raw DEFLATE window and callback semantics',
    'gzip': 'Check libz gzip files and stream positions',
    'signals': 'Check Bionic signal delivery, pending masks and jump restoration',
}


def add_probes(parser):
    choices = parser.add_mutually_exclusive_group()
    for name, description in PROBES.items():
        choices.add_argument('--' + name, action='store_true', help=description)


def probe_options(args):
    return {name: getattr(args, name) for name in PROBES}


def extra_program(**options):
    unknown = options.keys() - PROBES.keys()
    if unknown:
        raise ValueError(f'Unknown NDK probes: {sorted(unknown)}')
    selected = [key for key, value in options.items() if value]
    if len(selected) > 1:
        raise ValueError('Choose one NDK probe per capture')
    return import_module('ndk_' + selected[0]) if selected else None


def archive_pins(probe, abi):
    pins = dict(targets.ARCHIVES[abi])
    if hasattr(probe, 'ARCHIVES'):
        pins.update(probe.ARCHIVES[abi])
    return pins


def reference_inputs(tools, probe, abi):
    paths = list(targets.archives(tools, abi))
    if hasattr(probe, 'ARCHIVES'):
        paths.extend(tools / 'sysroot/usr/lib' / abi / name for name in probe.ARCHIVES[abi])
    hashes = {path.name: digest(path) for path in paths}
    if hashes != archive_pins(probe, abi):
        raise ValueError(f'{abi} NDK archives differ from the pinned implementation')
    return hashes


def check_moto_results(probe, names, measured):
    if set(measured) != names:
        raise ValueError(f'Wrong ARM reference symbols: {sorted(names ^ set(measured))}')
    if not probe:
        return
    groups = probe.groups()
    failures = []
    for name, values in measured.items():
        if len(values) != len(groups[name]):
            raise ValueError(f'Incomplete ARM reference for {name}')
        failures.extend(f'{name}: {label}' for label, value in zip(groups[name], values, strict=True)
                        if type(value) is not int or value != 1)
    if failures:
        raise ValueError(f'Failed ARM reference checks: {failures}')


def ipc_control(options):
    return options.get('semctl') or options.get('msgctl') or options.get('shmctl')


def record_moto(inventory, destination, samples, **options):
    """Collect the physical reference when device and host timing slots differ."""
    probe = extra_program(**options)
    if ipc_control(options) or options.get('segments'):
        raise ValueError('IPC control probes require private Linux namespaces')
    if options.get('traps'):
        raise ValueError('Floating-point trap delivery requires an x86 reference')
    if destination.exists():
        raise FileExistsError(destination)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / inventory['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    abi = targets.ARM
    with tempfile.TemporaryDirectory(prefix='ndk-arm-') as scratch:
        src = Path(scratch) / 'calls.c'
        src.write_text(probe.program() if probe else program())
        names = set(probe.groups()) if probe else {name for name, _, _ in cases()}
        reference_inputs(tools, probe, abi)
        binary = getattr(probe, 'build', targets.build)(tools, abi, src, names)
        identity = moto_identity(inventory, src, binary, probe)
        outputs, times, device = targets.moto_runs(binary, samples)
        if identity != moto_identity(inventory, src, binary, probe):
            raise ValueError('ARM reference changed during device run')
        measured = (probe.parse if probe else parse)(outputs[abi])
        check_moto_results(probe, names, measured)
        payload = dict(identity=identity, output=outputs[abi], samples_ns=times[abi], device=device)
        with destination.open('x') as stream:
            json.dump(payload, stream)
        print(f'{len(names)} symbols on {device["model"]}, {samples} samples, median {median(times[abi])} ns')


def probe_inputs(probe):
    if not probe:
        return []
    dependencies = getattr(probe, 'INPUTS', probe.SUITES)
    return [Path(module.__file__) for module in (probe, *dependencies)]


def moto_identity(inventory, source, binary, probe):
    return dict(pin=inventory['sha256'], source=digest(source), binary=digest(binary),
                probe={p.name: digest(p) for p in probe_inputs(probe)},
                inventory=digest(HERE / 'native.py'),
                runner=digest(HERE / 'ndk_targets.py'), harness=digest(Path(__file__)),
                benchmark=digest(ROOT / 'tests/benchmarks/coverage/android_ndk.py'))


def read_moto(path, expected, samples):
    saved = json.loads(path.read_text())
    times, device = saved['samples_ns'], saved['device']
    if (saved['identity'] != expected or device.get('model') != 'Moto e6 play' or
            device.get('abi') != 'armeabi-v7a' or type(device.get('api')) is not int or
            len(times) != samples or
            any(type(n) is not int or n <= 0 for n in times)):
        raise ValueError('ARM capture does not match this NDK build or sample count')
    return {targets.ARM: saved['output']}, {targets.ARM: times}, device


def measure(inventory, samples=0, moto=False, *, moto_capture=None, **options):
    probe = extra_program(**options)
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        raise RuntimeError('NDK behavior requires a Linux x86-64 host with IA32 execution')
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    release = inventory['version'].split()[0]
    tools = sdk / 'ndk' / release / 'toolchains/llvm/prebuilt/linux-x86_64'
    abis = [*targets.HOST]
    if (ipc_control(options) or options.get('segments')) and (moto or moto_capture):
        raise ValueError('IPC control probes require private Linux namespaces')
    if options.get('traps') and (moto or moto_capture):
        raise ValueError('Floating-point trap delivery requires an x86 reference')
    if moto and moto_capture:
        raise ValueError('Choose one ARM reference')
    if moto or moto_capture:
        abis.append(targets.ARM)
    providers = ('build/zx-modules.so',) if 'build/zx-modules.so' in getattr(probe, 'MODULE_INPUTS', ()) else ()
    command('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run', *providers)
    headers = ROOT / 'src/compiler/frontends/c99/include'
    inputs = [COMPILER, RUNNER, ROOT / 'src/zx/compiled_main.c', Path(__file__), HERE / 'native.py', HERE / 'ndk_targets.py',
              HERE / 'ndk_conversions.py', HERE / 'ndk_stdio.py', HERE / 'ndk_process.py',
              ROOT / 'tests/benchmarks/coverage/android_ndk.py', HERE / 'android-ndk.json']

    if probe:
        inputs.extend(probe_inputs(probe))
        checks = probe.groups()

    def fingerprint():
        hashes = {p.name: digest(p) for p in inputs}
        for path in ('modules/math/ziran_bessel.h', 'modules/bytes/ziran_bytes.h',
                     'modules/text/ziran_text.h', *getattr(probe, 'MODULE_INPUTS', ())):
            hashes[path] = digest(ROOT / path)
        hashes.update({str(p.relative_to(headers)): digest(p) for p in sorted(headers.rglob('*.h'))})
        for abi in abis:
            hashes[abi] = reference_inputs(tools, probe, abi)
        return hashes

    before = fingerprint()
    with tempfile.TemporaryDirectory(prefix='ndk-api-') as scratch:
        directory = Path(scratch)
        source, image, binary = (directory / f'calls{ext}' for ext in ('.c', '.zx', ''))
        source.write_text(probe.program() if probe else program())
        names = set(checks) if probe else {name for name, _, _ in cases()}
        build = getattr(probe, 'build', targets.build)
        references = {abi: build(tools, abi, source, names) for abi in abis}
        command(COMPILER, 'source', source, '-o', image)
        command(COMPILER, 'build', image, '--target', 'native', '-o', binary)
        observer = next((name for name in ('cxxabi', 'assertions') if options.get(name)), None)
        raw, timings = targets.host_runs(references, RUNNER, image, binary, samples, observer=observer)
        device = None
        if moto or moto_capture:
            arm = references[targets.ARM]
            if moto_capture:
                phone, elapsed, device = read_moto(moto_capture, moto_identity(inventory, source, arm, probe), samples)
            else:
                phone, elapsed, device = targets.moto_runs(arm, samples)
            raw.update(phone)
            timings.update(elapsed)
        # Both controls use IPC_64 on IA32. Keep the full, repeatable Bionic
        # diagnostic separately when this kernel rejects that interface. Never
        # use a failed reference as an oracle or filter ZX/native outcomes.
        compared = abis
        diagnostic = None
        if ipc_control(options):
            values = probe.parse(raw[targets.X86])
            if not all(all(row) for row in values.values()):
                diagnostic = raw.pop(targets.X86)
                ndk_mapped_ipc.check_ia32_diagnostic(probe, diagnostic)
                compared = [targets.X64]
                del timings[targets.X86]
        if probe:
            outputs = {key: probe.parse(text) for key, text in raw.items()}
            rows = compare_checks(inventory, outputs, compared, checks, probe.LIBRARIES)
        else:
            outputs = {key: parse(text) for key, text in raw.items()}
            rows = compare_targets(inventory, outputs, abis)
        after = fingerprint()
        changed = sorted(key for key in before.keys() | after.keys() if before.get(key) != after.get(key))
        if changed:
            raise ValueError('NDK inputs changed during measurement: ' + ', '.join(changed))
        artifacts = {p.name: digest(p) for p in (source, image, binary, *references.values())}
    passed = sum(row['status'] == 'pass' for row in rows)
    failed = sum(row['status'] == 'fail' for row in rows)
    report = {key: value for key, value in inventory.items() if key != 'symbols'}
    report.update(verified=passed, failed=failed, untested=len(rows) - passed - failed,
                  missing=len(rows) - passed, results=rows, inputs=before, artifacts=artifacts,
                  abis=compared, device=device,
                  scope='Static API 35 NDK references on matching physical CPUs compared with ZX and '
                        'native execution on Linux x86-64. No dynamic linking or OS API compatibility claim.')
    if diagnostic is not None:
        report['i686_ipc_diagnostic'] = diagnostic
        print('Unverified i686 IPC control reference:', diagnostic.strip(), file=sys.stderr)
    if samples and not failed:
        report['benchmark'] = dict(samples_ns=timings, median_ns={k: median(v) for k, v in timings.items()})
    return report
