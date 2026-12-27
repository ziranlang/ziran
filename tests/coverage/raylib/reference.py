"""Build a headless reference from the official Linux x86-64 release."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile

HERE = Path(__file__).resolve().parent
VERSION = '6.2'
BASE = f'raylib-{VERSION}_linux_amd64'
PROJECT = 'https://github.com/raysan5/raylib'
ARCHIVE = f'{PROJECT}/releases/download/{VERSION}/{BASE}.tar.gz'
ARCHIVE_SHA = '586bbc32f3596d439382b1c5dbc6c1c573eb7e1d00fe92be7d4deb116883720d'
HEADER_SHA = '7cb38915fa10786af6284abb68d56f1508bf3da2e74d93b9874950981c1fbab9'
HEADER = f'{PROJECT}/blob/{VERSION}/src/raylib.h'


def verify(file, expected):
    with file.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != expected:
            raise ValueError(f'Unexpected SHA-256 for {file}')


def header_members(header, url):
    # Stop before embedded implementations. Include the constants clients use
    # to configure a call as distinct entries from the callable itself.
    text = header.read_text().split('#if defined(RAYGUI_IMPLEMENTATION)', 1)[0]
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', text, flags=re.S)
    members = {}

    def add(category, name):
        members[name] = dict(id='header/' + name, category=category, name=name, url=url)

    for kind, body, owner in re.findall(r'typedef\s+(enum|struct)\s*\w*\s*\{([^{}]*)\}\s*(\w+)\s*;', text):
        add('Types', owner)
        if kind == 'enum':
            for entry in body.split(','):
                if match := re.match(r'\s*([A-Za-z_]\w*)', entry):
                    add('Enum values', match[1])
        else:
            for field in body.split(';'):
                for part in field.split(','):
                    if match := re.search(r'(\w+)\s*(?:\[[^]]*\])?\s*$', part):
                        add('Fields', owner + '.' + match[1])
    for name in re.findall(r'^#define\s+([A-Z][A-Z_0-9]+)[ \t]+\S+', text, re.M):
        if not name.startswith(('RAYGUI_', 'RL_', 'RAYLIB_')):
            add('Macros', name)
    return list(members.values())


def inventory(header):
    features = []
    category = None
    for number, line in enumerate(header.read_text().splitlines(), 1):
        if match := re.search(r'\(Module: (\w+)\)', line):
            category = match[1]
        if line.startswith('RLAPI '):
            name = re.search(r'(\w+)\s*\(', line)[1]
            features.append(dict(id=name, category=category, name=name, url=f'{HEADER}#L{number}'))
    if len(features) != 619 or len({row['id'] for row in features}) != len(features):
        raise ValueError('Incomplete or duplicate raylib declarations')
    return {
        '$schema': '../inventory.schema.json', 'suite': 'raylib',
        'sources': [
            dict(name='raylib.h', version=VERSION, url=HEADER, sha256=HEADER_SHA, license='Zlib'),
            dict(name='raylib Linux x86-64', version=VERSION, url=ARCHIVE,
                 sha256=ARCHIVE_SHA, license='Zlib'),
        ],
        'features': features + header_members(header, HEADER), 'excluded': []
    }


def extract(directory):
    if 'RAYLIB_ARCHIVE' in os.environ:
        archive = Path(os.environ['RAYLIB_ARCHIVE'])
    else:
        archive = directory / 'raylib.tar.gz'
        subprocess.run(['curl', '-fsSL', ARCHIVE, '-o', archive], check=True)
    verify(archive, ARCHIVE_SHA)
    with tarfile.open(archive, 'r:gz') as release:
        for member in ['include/raylib.h', 'include/rlgl.h', 'lib/libraylib.a']:
            with release.extractfile(f'{BASE}/{member}') as source:
                (directory / Path(member).name).write_bytes(source.read())
    header = directory / 'raylib.h'
    verify(header, HEADER_SHA)
    return header


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--suite', choices=['raylib', 'raygui'], default='raylib')
    program = parser.add_mutually_exclusive_group()
    program.add_argument('--audio', action='store_true', help='Run device and playback cases')
    program.add_argument('--window', action='store_true', help='Run input and presentation cases')
    program.add_argument('--managed', action='store_true', help='Run managed window cases')
    program.add_argument('--borderless', action='store_true', help='Run borderless desktop cases')
    program.add_argument('--refresh', action='store_true')
    args = parser.parse_args()
    if (args.audio or args.window or args.managed or args.borderless) and args.suite != 'raylib':
        parser.error('Device and window cases require raylib')
    directory = args.directory.resolve()
    directory.mkdir(parents=True, exist_ok=True)
    header = extract(directory)
    expected = inventory(header)
    suite = HERE.parent / args.suite
    if args.suite == 'raygui':
        gui = Path(os.environ.get('RAYGUI_HEADER', directory / 'raygui.h'))
        if 'RAYGUI_HEADER' not in os.environ:
            subprocess.run(['curl', '-fsSL', 'https://raw.githubusercontent.com/raysan5/raygui/5.0/src/raygui.h', '-o', gui], check=True)
        digest = '9428525eef081eaec45f8fedbb68199bcbe876f2ce927d5e2a69e811a01ae3a9'
        verify(gui, digest)
        (directory / 'raygui.h').write_bytes(gui.read_bytes())
        url = 'https://github.com/raysan5/raygui/blob/5.0/src/raygui.h'
        features = []
        for line, text in enumerate(gui.read_text().splitlines(), 1):
            if text.startswith('RAYGUIAPI '):
                name = re.search(r'(\w+)\s*\(', text)[1]
                group = 'State and style' if line < 813 else 'Icons and text' if line < 825 else 'Controls'
                features.append(dict(id=name, category=group, name=name, url=f'{url}#L{line}'))
        if len(features) != 61 or len({row['id'] for row in features}) != len(features):
            raise ValueError('Incomplete or duplicate raygui inventory')
        expected.update(suite='raygui', features=features + header_members(gui, url))
        expected['sources'].insert(0, dict(name='raygui.h', version='5.0', url=url, sha256=digest, license='Zlib'))
    pinned = suite / 'inventory.json'
    if args.refresh:
        pinned.write_text(json.dumps(expected, indent=2) + '\n')
        return
    if json.loads(pinned.read_text()) != expected:
        raise ValueError('Pinned raylib inventory differs from the release header')
    name = 'cases'
    if args.audio:
        name = 'audio'
    elif args.window:
        name = 'window'
    elif args.managed:
        name = 'managed'
    elif args.borderless:
        name = 'borderless'
    source = suite / f'{name}.c'
    binary = directory / ('reference' if name == 'cases' else f'{name}-reference')
    observe = ['-DRAYLIB_REFERENCE', '-Wl,--wrap=free'] if args.suite == 'raylib' else []
    if args.window:
        observe.extend(['-lXfixes', '-lXcursor'])
    elif args.managed or args.borderless:
        observe = ['-DRAYLIB_REFERENCE']
    subprocess.run(['cc', '-std=c99', '-O2', '-I', directory, source, *observe,
                    directory / 'libraylib.a', '-lX11', '-lm', '-ldl', '-pthread',
                    '-o', binary], check=True)
    env = os.environ.copy()
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    env['HARMONY_DESKTOP_RECOVERY'] = '0'
    command = [HERE.parents[2] / 'tools/private-display', binary]
    if args.window or args.managed or args.borderless:
        command = ['python3', HERE / ('input.py' if args.window else 'managed.py'), binary]
    subprocess.run(command, cwd=directory, env=env, check=True)


if __name__ == '__main__':
    main()
