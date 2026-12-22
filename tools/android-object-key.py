#!/usr/bin/env python3
"""Hash native inputs using the Android build's existing virtual source roots.

Usage: android-object-key.py SOURCE PREPROCESSED COMPILER ROOT... FLAG...
       android-object-key.py --reuse CACHE OUT UNITS COMPILER ROOT... FLAG...

The second form copies every cached object of the generated UNITS to OUT/N.o and
marks it with OUT/N.reused, where N is the unit's line in the list.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys


def object_key(source, preprocessed, compiler, build, project, sqlite, project_cache, crypto, *flags):
    # These maps already apply during compilation. Hash their virtual names so
    # equivalent SDK inputs do not depend on the owning app's cache directory.
    maps = [(build, '/ziran-android-build'),
            (sqlite, '/ziran-android-sqlite'),
            (crypto, '/ziran-android-openssl'),
            (project, '/ziran-android-project')]
    maps = [(old, new) for old, new in maps if old]
    config_maps = [*maps, (project_cache, '/ziran-android-cache')]
    normalized = []
    for flag in flags:
        for old, new in config_maps:
            if old:
                flag = flag.replace(old, new)
        normalized.append(flag)
    digest = hashlib.sha256(json.dumps(['android-object-2', compiler, normalized]).encode())
    with Path(preprocessed).open('rb') as file:
        if source.endswith('.ll'):
            for block in iter(lambda: file.read(65536), b''):
                digest.update(block)
        else:
            marker = re.compile(rb'^(#\s+\d+\s+")([^"]*)(".*)$')
            # Match Clang's debug filename maps, including package-specific
            # roots. More specific prefixes sort first; repeated keys use the
            # last flag, as they do in Clang's prefix-map table.
            debug_maps = {}
            for flag in flags:
                if flag.startswith(('-ffile-prefix-map=', '-fdebug-prefix-map=')):
                    old, separator, new = flag.split('=', 1)[1].partition('=')
                    if separator:
                        debug_maps[old] = new
            byte_maps = [(os.fsencode(old), os.fsencode(new))
                         for old, new in sorted(debug_maps.items(), reverse=True)]
            for line in file:
                match = marker.match(line)
                if match:
                    filename = match[2]
                    for old, new in byte_maps:
                        if filename.startswith(old):
                            filename = new + filename[len(old):]
                            break
                    line = match[1] + filename + match[3] + b'\n'
                # Rewrite only line-marker filenames. A source string, macro
                # value or LLVM constant containing a real path keeps its value.
                digest.update(line)
    return digest.hexdigest()


def reuse(cache, out, units, compiler, build, *rest):
    for number, unit in enumerate(Path(units).read_text().splitlines(), 1):
        source = os.path.join(build, unit)
        cached = Path(cache, object_key(source, source, compiler, build, *rest) + '.o')
        target = Path(out, f'{number}.o')
        try:
            # Objects are complete when they get their name, so no lock is needed.
            shutil.copyfile(cached, target)
            os.utime(cached)
        except FileNotFoundError:
            continue
        if os.environ.get('ZIRAN_BUILD_TIMINGS') == '1':
            Path(out, f'{number}.o.timing').write_text(f'reused\t{source}\n')
        Path(out, f'{number}.reused').touch()


def main():
    if sys.argv[1] == '--reuse':
        reuse(*sys.argv[2:])
    else:
        print(object_key(*sys.argv[1:]))


if __name__ == '__main__':
    main()
