"""Match Sleep's pre-D8 AndroidX references against the resolved smooth runtime graph."""
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import sys
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'sleep-host'))
import linkage


def index(artifacts):
    libraries = {}
    classes = {}

    def scan(jar, module, nested=None):
        for name in jar.namelist():
            if not name.startswith('androidx/') or not name.endswith('.class'):
                continue
            owner = name[:-6]
            if owner in classes:
                raise ValueError(f'Duplicate {owner} in {module} and {classes[owner][0]}')
            classes[owner] = (module, nested)

    for item in artifacts:
        module, path = item['id'], Path(item['file'])
        if not module.startswith('androidx.'):
            continue
        if module in libraries:
            if path == libraries[module]["path"]:
                continue
            raise ValueError(f'Duplicate runtime module {module}')
        with path.open('rb') as source:
            digest = sha256()
            for block in iter(lambda: source.read(65536), b''):
                digest.update(block)
        libraries[module] = dict(sha256=digest.hexdigest(), path=path)
        with ZipFile(path) as archive:
            if path.suffix == '.jar':
                scan(archive, module)
            elif path.suffix == '.aar':
                for name in archive.namelist():
                    if name == 'classes.jar' or (name.startswith('libs/') and name.endswith('.jar')):
                        with ZipFile(BytesIO(archive.read(name))) as jar:
                            scan(jar, module, name)
            else:
                raise ValueError(f'Unknown artifact type {path.name}')
    return libraries, classes


def declarations(libraries, classes, owners):
    # Only unpack classes reached by the app or their AndroidX bases. Retain
    # synthetic methods because Kotlin generates real calls to default bridges.
    tables = {}
    pending = set(owners)
    while pending:
        groups = defaultdict(list)
        for owner in pending:
            if owner in classes and owner not in tables:
                groups[classes[owner]].append(owner)
        pending.clear()
        for (module, nested), names in groups.items():
            path = libraries[module]['path']
            if nested:
                with ZipFile(path) as archive:
                    path = BytesIO(archive.read(nested))
            with ZipFile(path) as jar:
                for owner in names:
                    entry = owner + '.class'
                    info = {}
                    _, _, fields, methods = linkage.sdk.parse_class(jar.read(entry), entry, type_info=info)
                    keys = {linkage.symbol(owner, n.decode(), desc.decode(), field)
                            for field, members in ((True, fields), (False, methods))
                            for _, n, desc in members}
                    tables[owner] = keys, info['bases']
                    pending.update(info['bases'])
    return tables


def lookup(tables, owner, signature):
    keys, bases = tables.get(owner, ((), ()))
    key = owner + '#' + signature
    if key in keys:
        return {key}
    if signature.startswith('<init>('):
        return set()
    return {match for parent in bases for match in lookup(tables, parent, signature)}


def resolve(app, artifacts):
    refs = {k: v for k, v in app['references'].items() if k.startswith('androidx/')}
    if not any(k.startswith('androidx/compose/runtime/') for k in refs):
        raise ValueError('No compiled Compose runtime calls')
    libraries, classes = index(artifacts)
    tables = declarations(libraries, classes, (key.partition('#')[0] for key in refs))
    counts = Counter()
    rows = []
    for ref, callers in sorted(refs.items()):
        owner, _, signature = ref.partition('#')
        matches = sorted(lookup(tables, owner, signature))
        candidates = {key: classes[key.partition('#')[0]][0] for key in matches}
        if len(matches) == 1:
            counts[candidates[matches[0]]] += 1
        rows.append(dict(reference=ref, candidates=candidates, callers=callers))
    return dict(classes_sha256=app['classes_sha256'], references=rows, counts=dict(counts),
                artifacts={k: v['sha256'] for k, v in libraries.items()})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('classes', type=Path)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    report = resolve(linkage.inventory(args.classes), json.loads(args.manifest.read_text()))
    args.output.write_text(json.dumps(report, sort_keys=True, indent=2) + '\n')
    unresolved = [r for r in report['references'] if len(r['candidates']) != 1]
    print(len(report['artifacts']), 'AndroidX artifacts,', len(report['references']), 'references,',
          len(unresolved), 'missing or ambiguous')
    for row in unresolved[:8]:
        print(row['reference'], len(row['candidates']))
    raise SystemExit(int(bool(unresolved)))
