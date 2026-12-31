"""Run a pinned converter, or build the outputs requested by a Ziran project."""

import os
from pathlib import Path
import subprocess
import sys

from registry import PINS, tool_image

ZIRAN = Path(__file__).resolve().parents[2] / 'ziran'
OUTPUTS = {
    'zx2asm': ('.s',),
    'zx2native': ('',),
    'zx2exe': ('.exe',),
    'zx2apk': ('.apk',),
    'zx2wasm': ('.wasm', '-web.zx', '.js', '.html', '-native-module.mjs'),
}


def run(*args):
    subprocess.run([ZIRAN, *args], check=True)


def saved_arguments(name, args):
    # zx2exe also supports Windows projects, sources and additional build flags.
    if name == 'zx2exe' and (not args or not args[0].endswith('.zx')):
        return args
    if not args or not args[0].endswith('.zx') or not Path(args[0]).is_file():
        raise ValueError(f'{name} requires an existing .zx file')
    # zx2asm and zx2exe validate their own target-specific flags.
    if name not in ('zx2exe', 'zx2asm') and len(args) != 1 and not (
        len(args) == 3 and args[1] == '-o' and args[2]
    ):
        raise ValueError(f'usage: {name} IMAGE.zx [-o OUTPUT]')
    image = os.path.abspath(args[0])
    args = [image, *args[1:]]
    for i, flag in enumerate(args[:-1]):
        if flag != '-o':
            continue
        output = args[i + 1] = os.path.abspath(args[i + 1])
        outputs = [output]
        if name == 'zx2wasm':
            stem = output.removesuffix('.wasm')
            outputs.extend(stem + suffix for suffix in OUTPUTS[name])
        if any(Path(out).exists() and os.path.samefile(out, image) for out in outputs):
            raise ValueError('output would overwrite input')
    return args


def convert(name, args):
    if name not in PINS:
        raise ValueError(f'unknown converter {name!r}')
    args = saved_arguments(name, args)
    run('run', tool_image(name), '--', *args)


def project(folder):
    if sys.version_info < (3, 11):
        raise ValueError('project converters require Python 3.11 or newer')
    import tomllib

    root = Path(folder).resolve()
    with (root / 'ziran.toml').open('rb') as file:
        manifest = tomllib.load(file)
    build = manifest.get('build', {})
    if not isinstance(build, dict):
        raise ValueError('expected a [build] table in ziran.toml')
    names = build.get('converters', [])
    if not isinstance(names, list) or not all(isinstance(n, str) and n in PINS for n in names):
        raise ValueError('[build] converters must be a list of ' + ', '.join(PINS))
    if len(names) != len(set(names)):
        raise ValueError('duplicate converter in [build] converters')
    if 'zx2apk' in names:
        edition = os.environ.get('ZIRAN_ANDROID_EDITION') or 'standard'
        distribution = 'direct' if edition == 'standard' else edition
        if os.environ.setdefault('ZIRAN_DISTRIBUTION', distribution) != distribution:
            raise ValueError('ZIRAN_DISTRIBUTION conflicts with the Android edition')

    # The driver owns entry validation, linking and the flat output directory.
    # Explicit targets bypass project conversion, including this nested ZX build.
    entries = manifest.get('entries', {})
    if not isinstance(entries, dict):
        raise ValueError('expected an [entries] table')
    # Target-specific tables such as [entries.android] are not source entries.
    entries = [key for key, value in entries.items() if isinstance(value, str)]
    reserved = {entry + '.zx' for entry in entries}
    for entry in entries:
        for name in names:
            for suffix in OUTPUTS[name]:
                output = entry + suffix
                if output in reserved:
                    raise ValueError(f'conflicting project outputs at build/{output}')
                reserved.add(output)
    run('build', root, '--target', 'zx')
    for entry in entries:
        image = root / 'build' / f'{entry}.zx'
        for name in names:
            convert(name, [str(image)])


if __name__ == '__main__':
    try:
        if sys.argv[1] == 'build':
            project(sys.argv[2])
        else:
            convert(sys.argv[1], sys.argv[2:])
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode if error.returncode > 0 else 1)
    except (OSError, ValueError) as error:
        sys.exit(f'ziran: {error}')
