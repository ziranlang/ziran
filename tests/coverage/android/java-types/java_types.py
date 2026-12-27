"""Prepare a focused Android java.* type batch for the reference JVM and ZX."""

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


def prepare(directory, owners=None):
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    if run.sha256_of(jar) != pin['sha256']:
        raise ValueError('Unpinned Android SDK')
    rows = []
    modules = directory / 'modules'
    modules.mkdir()
    with zipfile.ZipFile(jar) as sdk:
        for entry in sorted(sdk.namelist()):
            if not entry.endswith('.class'):
                continue
            module = 'java.base' if patchable(entry[:-6]) else MODULES.get(entry.rpartition('/')[0])
            # ModulePatcher uses these to read the patch files themselves.
            if entry in ('java/nio/channels/Channels.class',
                         'java/nio/channels/FileChannel.class',
                         'java/nio/channels/spi/AbstractInterruptibleChannel.class'):
                continue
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
    print(json.dumps(dict(jar=str(jar), rows=rows)))
