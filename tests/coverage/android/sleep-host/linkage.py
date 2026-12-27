"""Inventory JVM symbolic member references before D8, including Compose and Room output.

Run after compiling the current Sleep debug variant. Counts are linkage requirements,
not call frequencies, executed code, transitive library dependencies or ZX passes.
"""
import argparse
from collections import Counter, defaultdict
from functools import cache
import hashlib
import json
from pathlib import Path
import sys
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import run as sdk


def references(data):
    reader = sdk.Reader(data)
    if reader.u4() != 0xCAFEBABE:
        raise sdk.ParseError('bad class magic')
    reader.skip(4)
    pool = sdk.constant_pool(reader, members=True)
    for entry in pool:
        if not entry or entry[0] not in (9, 10, 11):
            continue
        tag, owner_index, signature_index = entry
        pair = pool[signature_index]
        if not pair or pair[0] != 12:
            raise sdk.ParseError('expected NameAndType')
        owner = sdk.class_bytes(pool, owner_index).decode('utf8')
        name = sdk.utf8(pool, pair[1]).decode('utf8')
        descriptor = sdk.utf8(pool, pair[2]).decode('utf8')
        yield owner, name, descriptor, tag == 9


def symbol(owner, name, descriptor, field):
    return owner + '#' + name + (':' if field else '') + descriptor


def declarations(jar):
    @cache
    def members(owner):
        key = owner + '.class'
        if key not in jar.NameToInfo:
            return set(), []
        info = {}
        _, _, fields, methods = sdk.parse_class(jar.read(key), key, type_info=info)
        visible = {(name.decode(), desc.decode(), field) for field, table in
                   [(True, fields), (False, methods)] for access, name, desc in table if sdk.visible(access)}
        return visible, info['bases']

    def lookup(owner, name, desc, field):
        signatures, bases = members(owner)
        if (name, desc, field) in signatures:
            return {symbol(owner, name, desc, field)}
        if name == '<init>':
            return set()
        return {match for base in bases for match in lookup(base, name, desc, field)}
    return lookup


def inventory(classes):
    package = 'xyz/waozi/sleep/'
    paths = sorted((classes / package).rglob('*.class'))
    names = {path.stem for path in paths}
    required = {'MainActivity', 'SleepApp', 'Tracker', 'Ringer', 'Store_Impl', 'SleepDb_Impl'}
    if not required <= names:
        raise ValueError('Compile Sleep with KSP first. Missing ' + ', '.join(sorted(required - names)))
    digest = hashlib.sha256()
    clients = defaultdict(set)
    for path in paths:
        data = path.read_bytes()
        caller = path.relative_to(classes).as_posix()[:-6]
        digest.update(caller.encode() + b'\0' + hashlib.sha256(data).digest())
        for ref in references(data):
            if not ref[0].startswith(package):
                clients[ref].add(caller)
    platforms = {}
    for platform in ('android-36', sdk.load_pin()['platform']):
        path = sdk.resolve_jar({'platform': platform})
        sha = sdk.sha256_of(path)
        if platform == sdk.load_pin()['platform'] and sha != sdk.load_pin()['sha256']:
            raise ValueError('SDK differs from pinned jar')
        with ZipFile(path) as jar:
            lookup = declarations(jar)
            matches = {symbol(*ref): sorted(lookup(*ref)) for ref in sorted(clients) if ref[0].startswith('android/')}
            platforms[platform] = dict(sha256=sha, candidates=matches,
                                       counts=dict(Counter(len(v) for v in matches.values())))
    groups = Counter()
    for owner, *_ in clients:
        groups[next((prefix for prefix in ('android/', 'androidx/compose/', 'androidx/', 'java/', 'kotlin/',
                    'kotlinx/', 'com/google/') if owner.startswith(prefix)), 'other')] += 1
    return dict(classes=len(paths), classes_sha256=digest.hexdigest(), distinct_external=len(clients),
                groups=dict(groups), platforms=platforms,
                references={symbol(*ref): sorted(callers) for ref, callers in sorted(clients.items())})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('classes', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    result = inventory(args.classes)
    args.output.write_text(json.dumps(result, indent=2, sort_keys=True) + '\n')
    print(result['classes'], 'classes;', result['distinct_external'], 'distinct references;', result['groups'])
    for name, report in result['platforms'].items():
        print(name, 'candidate multiplicities', report['counts'])
