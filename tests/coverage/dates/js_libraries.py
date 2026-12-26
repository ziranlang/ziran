"""Run against the pinned npm prefix described in README.md and local SDK entries."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
SDK = HERE.parents[2]
PINS = {'date-fns': '4.1.0', 'dayjs': '1.11.13', 'luxon': '3.6.1'}


def project(folder):
    imports = {key: 'ziran/javascript/' + key for key in PINS}
    links, packages, pending = {}, {}, ['ziran/javascript']
    while pending:
        name = pending.pop()
        if name in packages:
            continue
        path = SDK / 'modules' / name.split('/')[1]
        deps = json.loads((path / 'zx-package.json').read_text()).get('dependencies', {})
        links[name] = str(path)
        packages[name] = dict(local=True, dependencies=deps)
        pending.extend(deps)
    def section(name, table):
        return f'[{name}]\n' + ''.join(f'"{k}"="{v}"\n' for k, v in table.items())
    deps = {'ziran/javascript': 'latest'}
    (folder / 'ziran.toml').write_text(section('dependencies', deps) + section('imports', imports))
    (folder / 'ziran.local.toml').write_text(section('links', links))
    # Local SDK fixture, as in tools/packages/tests/distribution.py.
    lock = folder / 'ziran.lock'
    lock.write_text(json.dumps(dict(format=3, dependencies=deps, packages=packages, imports=imports)))
    (folder / 'modules').mkdir()
    stamp = hashlib.sha256(b'modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n' + lock.read_bytes())
    (folder / 'modules/.ziran-installed').write_text(stamp.hexdigest())


def probe_names():
    return ['date_fns_calendar.js', 'js_libraries.js', *(path.name for path in sorted(HERE.glob('*_extra.js')))]


def sources(probe):
    source = (HERE / probe).read_text()
    typed = source.replace("function check(id, value)", "function check(id: string, value: unknown)")
    typed = typed.replace("fns[key]", "(fns as any)[key]")
    typed = typed.replace(".map((d) => d.getTime()", ".map((d: Date) => d.getTime()")
    typed = typed.replace("(options) => options.width", "(options: {width: string}) => options.width")
    for registry in ('formatters', 'lightFormatters', 'longFormatters', 'parsers'):
        typed = typed.replace(f'fns.{registry}.', f'(fns.{registry} as any).')
    return source, typed


if __name__ == '__main__':
    REF = Path(sys.argv[1]).resolve()
    inventory = json.loads(subprocess.check_output(['node', HERE / 'js_libraries_inventory.cjs'], cwd=REF))
    if {name: data['version'] for name, data in inventory.items()} != PINS:
        raise SystemExit('Install the pinned oracle versions in README.md')
    counts = {}
    programs = {}
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        project(folder)
        probes = probe_names()
        if '--probe' in sys.argv:
            probe = sys.argv[sys.argv.index('--probe') + 1]
            if probe not in probes:
                raise SystemExit('Unknown probe: ' + probe)
            probes = [probe]
        if '--calendar-only' in sys.argv:
            probes = probes[:1]
        for probe in probes:
            source, typed = sources(probe)
            for zone in ['UTC', 'America/New_York']:
                env = dict(os.environ, TZ=zone)
                expected = subprocess.check_output(['node', '--input-type=module'], input=source, cwd=REF, text=True, env=env)
                for entry in ['main.js', 'main.ts']:
                    (folder / entry).write_text(typed if entry.endswith('.ts') else source)
                    actual = subprocess.check_output([SDK / 'ziran', 'run', entry], cwd=folder, text=True, env=env)
                    if actual != expected:
                        from itertools import zip_longest
                        differences = [(n, a, b) for n, (a, b) in enumerate(zip_longest(expected.splitlines(), actual.splitlines())) if a != b]
                        print(len(differences), differences[:8])
                        raise SystemExit(zone + ' mismatch')
                    print(entry, zone, len(actual.splitlines()))
                for row in actual.splitlines():
                    key = row.split('=', 1)[0]
                    counts[key] = counts.get(key, 0) + 1
                    programs.setdefault(key, set()).add(probe)
    if '--calendar-only' in sys.argv or '--probe' in sys.argv:
        print(len(counts), 'calendar APIs')
        raise SystemExit(0)
    for name, data in inventory.items():
        data['checks'] = {key: counts.pop(name + '.' + key) for key in data['members'] if name + '.' + key in counts}
        data['programs'] = {key: sorted(programs[name + '.' + key]) for key in data['checks']}
        print(name, len(data['checks']), 'of', len(data['members']))
    if counts:
        raise SystemExit(f'Unknown API identifiers {counts}')
    output = HERE / 'js_libraries_inventory.json'
    text = json.dumps(inventory, indent=2) + '\n'
    if '--write' in sys.argv:
        output.write_text(text)
    elif text != output.read_text():
        raise SystemExit('Inventory changed')
