"""Prepare a focused Android java.* type batch for the reference JVM and ZX."""

from hashlib import sha256
import json
from pathlib import Path
import sys
import zipfile

from bootstrap import patchable

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import run

# Packages that do not need individual bootstrap exclusions.
PACKAGES = {
    'java.base': ('java/security/cert', 'java/security/interfaces', 'java/security/spec',
                  'java/time/chrono', 'java/time/temporal', 'java/time/zone', 'java/time/format',
                  'java/math', 'java/text', 'java/util/random', 'java/time',
                  'java/nio/channels', 'java/nio/channels/spi'),
    'java.desktop': ('java/awt/font', 'java/beans'),
    'java.sql': ('java/sql',),
    'java.logging': ('java/util/logging',),
    'java.prefs': ('java/util/prefs',),
}
MODULES = {package: module for module, packages in PACKAGES.items() for package in packages}


def module_for(owner):
    # ModulePatcher uses these to read the patch files themselves.
    if owner in ('java/nio/channels/Channels', 'java/nio/channels/FileChannel',
                 'java/nio/channels/spi/AbstractInterruptibleChannel'):
        return None
    return 'java.base' if patchable(owner) else MODULES.get(owner.rpartition('/')[0])


# The regular patches and ZipFile verifier depend on these JDK classes.
# Load their SDK definitions together in a separate java.base patch. Compute
# the expected hashes from the pinned archive before starting that JVM.
ISOLATED_TYPES = frozenset({
    'java/io/ByteArrayInputStream', 'java/io/RandomAccessFile',
    'java/lang/Iterable', 'java/lang/StringBuffer', 'java/lang/VirtualMachineError',
    'java/lang/invoke/MutableCallSite', 'java/lang/invoke/VolatileCallSite',
    'java/nio/LongBuffer', 'java/nio/MappedByteBuffer',
    'java/nio/channels/Channels', 'java/nio/channels/FileChannel',
    'java/nio/channels/spi/AbstractInterruptibleChannel',
    'java/nio/file/FileVisitOption', 'java/nio/file/LinkOption',
    'java/nio/file/StandardOpenOption', 'java/nio/file/attribute/FileTime',
    'java/util/concurrent/TimeUnit', 'java/util/concurrent/atomic/AtomicLong',
    'java/util/concurrent/locks/LockSupport', 'java/util/zip/Inflater',
    'java/util/zip/InflaterInputStream', 'java/util/zip/ZipEntry', 'java/util/zip/ZipFile',
})


def prepare(directory, owners=None, *, isolated=False):
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    if run.sha256_of(jar) != pin['sha256']:
        raise ValueError('Unpinned Android SDK')
    rows = []
    if isolated:
        owners = ISOLATED_TYPES if owners is None else owners
        if not ISOLATED_TYPES.issuperset(owners):
            raise ValueError('Unsupported isolated Android type')
    modules = directory / ('isolated-modules' if isolated else 'modules')
    modules.mkdir()
    with zipfile.ZipFile(jar) as sdk:
        for entry in sorted(sdk.namelist()):
            if not entry.endswith('.class'):
                continue
            module = 'java.base' if isolated else module_for(entry[:-6])
            if not module or (owners is not None and entry[:-6] not in owners):
                continue
            data = sdk.read(entry)
            info = {}
            access, owner, _, _ = run.parse_class(data, entry, type_info=info)
            if not run.visible(access):
                continue
            target = modules / module / entry
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            row = dict(id=owner, module=module, modifiers=info['modifiers'])
            if isolated:
                row['sdk_sha256'] = sha256(data).hexdigest()
            if info.get('binary_only'):
                row['binary_only'] = True
            rows.append(row)
    if not rows or (owners is not None and {row['id'] for row in rows} != set(owners)):
        raise ValueError('Missing or unsupported Android type')
    return jar, rows


def source(rows, probe='JavaTypes'):
    lines = [f'public class {probe} {{', '  public static void main(String[] args) throws Exception {']
    # Each method must fit the JVM Code attribute's 64 KiB limit.
    for start in range(0, len(rows), 320):
        lines.append(f'    group{start}();')
    for index, row in enumerate(rows):
        if index % 320 == 0:
            lines.extend(['  }', f'  static void group{index}() throws Exception {{'])
        binary = row['id'].replace('/', '.')
        literal = binary.replace('$', '.') + '.class'
        if row.get('binary_only'):
            # Protected nested classes cannot be named in a source literal.
            literal = f'loaded{index}'
            lines.append(f'    Class<?> {literal} = {probe}.class.getClassLoader().loadClass("{binary}");')
        lines.append(f'    System.out.println("{index}:" + ('
                     f'{probe}.class.getClassLoader().loadClass("{binary}") == {literal} && '
                     f'{literal}.getName().equals("{binary}") && '
                     f'{literal}.getModifiers() == {row["modifiers"]} && '
                     f'!{literal}.isInstance(null)));')
    return '\n'.join(lines + ['  }', '}', ''])


def reference(directory, jar, rows, probe='JavaTypes'):
    if 'sdk_sha256' in rows[0]:
        return ['java', '-XX:+DisplayVMOutputToStderr', '--patch-module',
                f'java.base={directory / "isolated-modules/java.base"}', '-cp', directory,
                'JavaTypeLoader', '--sha256', probe,
                *(arg for row in rows for arg in (row['module'] + '/' + row['id'], row['sdk_sha256']))]
    args = ['java']
    for module in sorted({row['module'] for row in rows}):
        args.extend(['--patch-module', f'{module}={directory / "modules" / module}'])
    # The SDK still ships this public package, removed from the host JDK.
    if any(row['id'].startswith('java/security/acl/') for row in rows):
        args.extend(['--add-exports', 'java.base/java.security.acl=ALL-UNNAMED'])
    return [*args, '-cp', directory, 'JavaTypeLoader', jar, probe,
            *(row['module'] + '/' + row['id'] for row in rows)]


if __name__ == '__main__':
    directory = Path(sys.argv[1])
    jar, rows = prepare(directory)
    _, isolated = prepare(directory, isolated=True)
    print(json.dumps(dict(jar=str(jar), rows=rows + isolated)))
