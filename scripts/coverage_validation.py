"""Validate local measurements before publication. Preserve archived raw reports."""

from collections import Counter, defaultdict
from datetime import datetime, timezone
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess

from site_coverage import ROOT, PY_LIB_SUITES, pinned_files, sdk_modules
FROZEN = {'c', 'java', 'go', 'go-stdlib', 'kotlin', 'javascript', 'python', 'typescript'}
FRONTENDS = FROZEN | {'lua', 'pascalscript', 'rust'}
UI_SUITES = {'css', 'html', 'react', 'react-native', 'mui', 'x-charts', 'cui'}
UI_COMPARISONS = {'three', 'raylib', 'raygui', 'tkinter', 'xterm'}
UI_REPORTS = UI_SUITES | UI_COMPARISONS | {'direct2d', 'libgdx', 'love'}
OUTCOMES = (('pass', 'passed'), ('fail', 'failed'), ('reject', 'rejected'),
            ('unresolved', 'unresolved'))


def backends(suite):
    # Older snapshots counted every non-failure, including rejection, as passed.
    totals = defaultdict(lambda: {'passed': 0, 'failed': 0})
    fields = dict(OUTCOMES)
    for result in suite['results']:
        for key, state in result.get('backends', {}).items():
            counts = totals[key]
            field = fields.get(state, 'unresolved')
            counts[field] = counts.get(field, 0) + 1
    return dict(totals)


def feature_status(name, key, cases):
    states = {row['status'] for row in cases}
    if 'fail' in states:
        return 'fail'
    if states != {'pass'}:
        return 'untested'
    if name == 'typescript' and key.startswith('library/') and not any(
            row.get('backends', {}).get('zx') == 'pass' for row in cases):
        return 'untested'
    return 'pass'


def validate_inventory(suite, inventory):
    name = suite['name']
    features = suite['features']
    ids = {f['id'] for f in features}
    if (len(ids) != len(features) or ids != {f['id'] for f in inventory['features']}
            or len(features) != len(inventory['features']) or suite['sources'] != inventory['sources']
            or suite['summary']['features'] != len(features)):
        raise ValueError(f'{name}: incomplete inventory')
    observed = defaultdict(list)
    for row in suite['results']:
        if row['feature'] not in ids:
            raise ValueError(f'{name}: unmapped observation')
        observed[row['feature']].append(row)
    for feature in features:
        cases = observed[feature['id']]
        if (feature['status'] != feature_status(name, feature['id'], cases)
                or feature['cases'] != [r['id'] for r in cases]):
            raise ValueError(f'{name}: inconsistent feature {feature["id"]}')


class RetiredInventoryEntries(ValueError):
    """A saved run contains IDs no longer present in this version's inventory."""


def expand_inventory(suite):
    """Carry saved observations forward only across additive, same-version changes."""
    path = ROOT / 'tests/coverage' / suite['name'] / 'inventory.json'
    if not path.is_file():
        return
    inventory = json.loads(path.read_text())
    old = {f['id']: f for f in suite['features']}
    current = inventory['features']
    ids = {f['id'] for f in current}
    if len(ids) != len(current) or len(old) != len(suite['features']):
        raise ValueError(f"{suite['name']}: duplicate inventory IDs")
    if inventory['sources'][0]['version'] != suite['sources'][0]['version']:
        # Preserve the earlier run as evidence, but never award its observations
        # to a different upstream version (even when names are identical).
        suite['previous_inventory'] = {key: suite[key] for key in
            ('sources', 'inventory_version', 'results', 'features', 'summary', 'categories', 'excluded')}
        suite.update(inventory_version=inventory['sources'][0]['version'], results=[],
                     summary=dict(cases=0, passed=0, failed=0, backends={}, case_pass_percent=0))
        old = {}
    if not old.keys() <= ids:
        raise RetiredInventoryEntries(f"{suite['name']}: removed inventory entries require a new measurement")
    if len(old) == len(current):
        validate_inventory(suite, inventory)
        # A runner can now exercise every pinned entry without adding rows here.
        suite['summary']['inventory_complete'] = bool(current) and all(
            f['status'] == 'pass' for f in suite['features'])
        return
    observed = defaultdict(list)
    for result in suite['results']:
        observed[result['feature']].append(result)
    features = []
    categories = defaultdict(Counter)
    for row in current:
        cases = observed[row['id']]
        feature = dict(row, cases=[r['id'] for r in cases],
                       status=feature_status(suite['name'], row['id'], cases))
        features.append(feature)
        categories[row['category']][feature['status']] += 1
    suite.update(features=features, sources=inventory['sources'], excluded=inventory['excluded'])
    suite['categories'] = {}
    for key, counts in categories.items():
        total = sum(counts.values())
        tested = total - counts['untested']
        suite['categories'][key] = dict(total=total, tested=tested, passing=counts['pass'],
            failing=counts['fail'], untested=counts['untested'], tested_percent=round(100 * tested / total, 2))
    total = len(features)
    tested = sum(f['status'] != 'untested' for f in features)
    if 'recognition' in suite:
        recognized = suite['recognition']['recognized']
        properties = suite['categories']['properties']['total']
        suite['recognition'].update(total=properties, percent=round(100 * recognized / properties, 2))
    suite['summary'].update(features=total, tested_features=tested, untested_features=total-tested,
                            tested_feature_percent=round(100 * tested / total, 2), inventory_complete=all(f['status'] == 'pass' for f in features), backends=backends(suite))


def corpus_counts(suite):
    sample = suite['sampling']
    files = [f for f in suite['features'] if f['id'].startswith('test/')]
    allowed = {f['id'] for f in files if f['category'] != 'Outside adapter'}
    eligible = len(allowed)
    selected = set()
    for row in suite['results']:
        key, feature = row['id'], row['feature']
        if not (key.startswith('test/') or feature.startswith('test/')):
            continue
        if key != feature or key not in allowed or key in selected:
            raise ValueError(f'Invalid Test262 case mapping: {key} to {feature}')
        selected.add(key)
    excluded = sum(item['count'] for item in suite['excluded'])
    if (sample['eligible'] != eligible or sample['excluded_files'] != excluded
            or len(files) != eligible + excluded
            or sample['selected'] != len(selected)
            or sample['selected'] != min(sample['limit'], eligible)):
        raise ValueError('Inconsistent Test262 sample or exclusion counts')
    return eligible, excluded


def validate_script_rejection(row, codes, *, resolution=False):
    states = row.get('backends')
    valid = False
    if row['status'] == 'pass':
        detail = row.get('detail') or ''
        location = r' at [1-9][0-9]*:[1-9][0-9]*'
        syntax = r'TS([0-9]+)' + location
        if resolution:
            path = r'test/(?:(?!\.{1,2}/)[\w.-]+/)*[\w.-]+\.'
            diagnostic = re.fullmatch(r'Dependency (' + path + r'js) ' + syntax, detail)
            valid = (re.fullmatch(r'Export [$\w]+ in ' + path + 'js' + location, detail)
                     or re.fullmatch('JSON ' + path + r'json at \d+', detail)
                     or (diagnostic and diagnostic[1] != row['id'] and int(diagnostic[2]) in codes))
        else:
            # syntaxDiagnostic in javascript/syntax.ts reports these two only for an
            # undeclared private name and a static member named prototype.
            diagnostic = re.fullmatch(syntax, detail)
            valid = diagnostic and int(diagnostic[1]) in {*codes, 2339, 2699}
        valid = valid and states == {'reference': 'reject', 'compiler': 'reject'}
    elif row['status'] == 'fail':
        valid = states == {'reference': 'reject', 'compiler': 'fail'}
    elif row['status'] == 'unresolved':
        valid = states == {'reference': 'unresolved'}
    if (not valid or 'assertions' in row or
            row.get('expected') != (None if row['status'] == 'unresolved' else 'SyntaxError')):
        raise ValueError(f"Inconsistent Test262 syntax rejection for {row['id']}")


def valid_console_result(row):
    # JavaScript and TypeScript run the same six Node stream comparisons.
    member = row['id'].removeprefix('console/')
    return (member in {'console', 'log', 'info', 'debug', 'warn', 'error'}
            and row['feature'] == ('library/console' if member == 'console' else f'library/console.{member}')
            and row['status'] in {'pass', 'fail'} and row.get('backends') == {'zx': row['status']})


def validate_javascript_api(row):
    key, feature = row['id'], row['feature']
    targets = row.get('backends', {})
    if key.startswith('console/'):
        valid = valid_console_result(row)
    else:
        if (not key.startswith('api/') or key == 'api/' or not feature.startswith('library/')
                or row.get('reference') not in {'node', 'chromium'}
                or not isinstance(row.get('expected'), str)):
            raise ValueError(f'Missing JavaScript API reference for {key}')
        states = set(targets.values())
        valid = ((targets == {'compile': 'fail'} and row['status'] == 'fail')
                 or (set(targets) == {'zx', 'native', 'portable'} and states <= {'pass', 'fail'}
                     and row['status'] == ('fail' if 'fail' in states else 'pass')))
    if not valid:
        raise ValueError(f'Inconsistent JavaScript API evidence for {key}')


def ui_targets(name, case):
    if name == 'three':
        return {'webgl2'} if case.endswith('.webgl2') else {'zx', 'native'}
    if name == 'xterm':
        return {'ts', 'c', 'lua'}
    if name == 'tkinter':
        if case.startswith('tkinter-behavior-'):
            return {'py-zx', 'py-native'}
        return {'py-zx', 'py-native', 'ts-zx', 'js-zx', 'java-zx', 'lua-zx', 'c-zx'}
    # raygui and raylib share the C runner. Window and audio fixtures require
    # host providers, and the X11 and SDL probes only run on Linux.
    required = {'compile', 'zx', 'native'}
    if name == 'raylib':
        fixture = case.partition('-')[0]
        if fixture in {'x11.c', 'vibration.c'}:
            return required
        if fixture in {'audio.c', 'window.c', 'managed.c', 'borderless.c'}:
            return required | {'browser'}
    return required | {'browser', 'portable'}


def validate_ui_result(name, row):
    status = row['status']
    targets = row.get('backends')
    if status not in {'pass', 'fail'}:
        raise ValueError(f"{name}: unsupported outcome for {row['id']}")
    if name in {'react', 'mui', 'x-charts'}:
        # Material and chart probes use Chromium. React also runs native probes.
        if status == 'fail' and targets == {'compile': 'fail'}:
            return
        valid = (targets == {'compile': 'pass', 'browser': status} or
                 (name == 'react' and targets == {'compile': 'pass', 'native': status}))
    elif name == 'cui':
        # CUI tests the upstream C engine directly and its ZX bindings in Chromium.
        backend = 'native' if row['feature'].startswith('upstream/') else 'browser'
        valid = targets == {backend: status}
    else:
        valid = targets == {'native': status}
    if not valid:
        raise ValueError(f"{name}: inconsistent execution targets for {row['id']}")
    if status == 'pass' and name in {'react', 'react-native', 'mui', 'x-charts'}:
        actual = row.get('actual')
        if (not isinstance(actual, list) or not actual or actual != row.get('expected')
                or not all(isinstance(value, str) for value in actual)):
            raise ValueError(f"{name}: inconsistent reference comparison for {row['id']}")


def ts_project_diagnostics(summary, *, reference):
    # The checker serializes each virtual root in fixture order. Diagnostics
    # from imports and abnormal exits are observations only, never a match
    # for a diagnostic expected on the root itself.
    entries = {}
    for item in summary.split(', '):
        path, _, code = item.partition(': ')
        if (not re.fullmatch(r'[\w@./-]+\.(?:ts|tsx|mts|cts|js)', path)
                or any(part in ('', '.', '..') for part in path.split('/')) or path in entries):
            raise ValueError('Invalid TypeScript conformance project root')
        if not re.fullmatch(r'accept|TS[0-9]+', code) and (
                reference or not re.fullmatch(r'unclassified rejection|SIG[A-Z]+|[\w@./-]+ TS[0-9]+', code)):
            raise ValueError('Invalid TypeScript conformance project diagnostic')
        entries[path] = code
    if len(entries) < 2:
        raise ValueError('Incomplete TypeScript conformance project')
    return entries


def validate_ts_conformance(row):
    expected, observed = row.get('expected'), row.get('observed')
    if (not isinstance(expected, str) or not isinstance(observed, str) or not observed
            or row['feature'] != 'tests/cases/' + row['id']):
        raise ValueError(f"Invalid TypeScript conformance evidence for {row['id']}")
    if ': ' in expected:
        roots = ts_project_diagnostics(expected, reference=True)
        actual = ts_project_diagnostics(observed, reference=False)
        if list(roots) != list(actual):
            raise ValueError(f"Mismatched TypeScript conformance roots for {row['id']}")
        state = 'pass' if all(code == 'accept' for code in roots.values()) else 'reject'
    elif re.fullmatch(r'accept|TS[0-9]+', expected):
        state = 'pass' if expected == 'accept' else 'reject'
    else:
        raise ValueError(f"Invalid TypeScript conformance evidence for {row['id']}")
    passed = expected == observed
    if (row['status'] != ('pass' if passed else 'fail') or
            row.get('backends') != {'reference': state, 'ziran': state if passed else 'fail'}):
        raise ValueError(f"Inconsistent TypeScript conformance result for {row['id']}")


def score_inventory(name):
    return json.loads((ROOT / 'tests/coverage' / name / 'inventory.json').read_text())


def validate_scores(suite):
    name = suite['name']
    results, features, summary = suite['results'], suite['features'], suite['summary']
    if name == 'libgdx':
        # Inventory.java derives the 14,986 definitions from the pinned core JAR.
        # Pin the full inventory here, independently of case counts and scores.
        inventory = dict(sources=suite['sources'], excluded=suite['excluded'], features=[
            {k: v for k, v in f.items() if k not in ('status', 'cases')} for f in features])
        digest = sha256(json.dumps(inventory, sort_keys=True, separators=(',', ':')).encode()).hexdigest()
        if (suite['inventory_version'] != '1.14.2' or not results
                or digest != '3a711c04fb505d7c14ce3d63b5409909f2c86c5a84c6e7b0e1c2038f6d0890f8'):
            raise ValueError('libgdx: inventory mismatch or no observations')
        game = suite['replay']
        if game['ticks'] != 540 or game['checkpoints'] != 54 or game['mismatches']:
            raise ValueError('libgdx: incomplete or divergent replay')
        required_gdx = {f'{lang} on {target}' for lang in ('Java', 'TypeScript')
                        for target in ('ZX', 'native', 'web')}
        # A browser package without Wasm also exercises the portable JS runner.
        optional = {'Java on portable', 'TypeScript on portable'}
        required_gdx |= optional.intersection(results[0]['backends'])
    else:
        inventory = score_inventory(name)
        definitions = [{k: v for k, v in f.items() if k not in ('status', 'cases')} for f in features]
        if (definitions != inventory['features'] or suite['sources'] != inventory['sources']
                or suite['excluded'] != inventory['excluded'] or not features or not results):
            raise ValueError(f'{name}: inventory mismatch or no observations')
    if name == 'javascript':
        corpus_counts(suite)
        syntax_cases = {f['id'] for f in features if f['category'] == 'Syntax errors'}
        resolution_cases = {f['id'] for f in features if f['category'] == 'Module resolution errors'}
        syntax_codes = set(json.loads((ROOT / 'tests/coverage/javascript/syntax.json').read_text()))
    if name in {'ods', 'xlsx'}:
        from runpy import run_path
        standards = ROOT / 'tests/coverage/standards'
        probes = run_path(str(standards / 'spreadsheet_cases.py'))['probes']
        portable = {key for key, _ in probes(name)}
        with (standards / f'spreadsheet_{name}.jsonl').open() as manifest:
            model = {key for line in manifest for key in json.loads(line)['features']}
    ids = {f['id'] for f in features}
    cases = defaultdict(list)
    seen = set()
    for row in results:
        if not row['id'] or row['id'] in seen or row['feature'] not in ids:
            raise ValueError(f'{name}: duplicate or unmapped case')
        seen.add(row['id'])
        cases[row['feature']].append(row)
        if name in UI_SUITES:
            validate_ui_result(name, row)
            continue
        if name == 'typescript' and (row['id'].startswith('conformance/') or
                                     row['feature'].startswith('tests/cases/conformance/')):
            validate_ts_conformance(row)
        if name == 'javascript':
            if row['id'] in syntax_cases or row['id'] in resolution_cases:
                validate_script_rejection(row, syntax_codes, resolution=row['id'] in resolution_cases)
                continue
            if not row['id'].startswith('test/'):
                validate_javascript_api(row)
                continue
        targets = row.get('backends', {})
        states = set(targets.values())
        negative = name == 'typescript' and targets == {'reference': 'reject', 'ziran': 'reject'}
        required = {'zx', 'native', 'portable'}
        if name == 'typescript' and row['id'].startswith('console/'):
            if not valid_console_result(row):
                raise ValueError(f"Inconsistent TypeScript console evidence for {row['id']}")
            continue
        if name == 'rust':
            required = {'rustc', 'compile', 'host', 'zx'}
            attempted = required if targets.get('compile') == 'pass' else {'rustc', 'compile'}
            if (set(targets) != attempted or targets.get('rustc') != 'pass' or not row.get('expected')
                    or not states <= {'pass', 'fail'} or row['status'] != ('fail' if 'fail' in states else 'pass')):
                raise ValueError(f"Inconsistent Rust execution for {row['id']}")
        if name == 'pascalscript':
            required = {'compile', 'source', 'zx'}
            if row['id'].startswith('linked.'):
                required.add('exports')
            attempted = required if targets.get('compile') == 'pass' else {'compile', 'source'}
            if (set(targets) != attempted or not states <= {'pass', 'fail'} or
                    row['status'] != ('fail' if 'fail' in states else 'pass')):
                raise ValueError(f"Inconsistent Pascal Script stages for {row['id']}")
        if name in {'java', 'go', 'go-stdlib', 'kotlin', 'kotlin-stdlib', 'python', 'direct2d'}:
            required.add('compile')
        if name == 'python' and 'portable' not in targets:
            # GUI cases run only on ZX and native. Programs that need the Wasm
            # C executor run as a web page instead of on the portable runner.
            required.remove('portable')
            required |= {'browser'} & set(targets)
        if name == 'c' and set(targets) == {'compile'}:
            required = {'compile'}  # Compiler diagnostics.
        if name == 'typescript' and 'reference' in targets:
            required = {'reference', 'ziran'}
        if name in UI_COMPARISONS or name in {'libgdx', 'love'}:
            if name == 'libgdx' and row['id'] != f"{row['feature']}/{len(cases[row['feature']])}":
                raise ValueError('libgdx: case ID does not match its API and observation number')
            if name == 'libgdx':
                required = required_gdx
            elif name == 'love':
                required = {'native Lua/C', 'browser C/Wasm'}
            else:
                required = ui_targets(name, row['id'])
            if (set(targets) != required or not states <= {'pass', 'fail'}
                    or row['status'] != ('fail' if 'fail' in states else 'pass')):
                raise ValueError(f'{name}: inconsistent execution targets')
        elif name == 'ip':
            required = {f'{language}/{runtime}' for language in
                        ('typescript', 'javascript', 'lua', 'python', 'java', 'c')
                        for runtime in ('zx', 'native', 'portable')}
        elif name in {'re', 'requests', 'random', 'numpy'}:
            required = {'py-zx', 'py-native', 'ts-zx', 'js-zx', 'java-zx', 'lua-zx', 'c-zx'}
        elif name in {'txt', 'commonmark', 'gfm', 'csv', 'tsv', 'yaml', 'tcpip'}:
            required = {'typescript/zx'}
        elif name in {'odt', 'odp', 'docx', 'pptx'}:
            required = {'c99/native'}
        elif name == 'pdf':
            required = {'c99/linux'}
        elif name == 'gnumeric':
            required = {'c99/native'} if row['feature'].startswith('gnumeric.xsd/') else {'typescript/zx-libspreadsheet'}
        elif name in {'ods', 'xlsx'}:
            required = {'typescript/zx-spreadsheet'}
            if row['feature'].startswith('import-'):
                required.add('typescript/zx-libspreadsheet')
            elif row['feature'].startswith('export-'):
                required = {'typescript/zx-libspreadsheet'}
            elif row['feature'] in model:
                required = {'c99/spreadsheet'}
            elif row['feature'] not in portable:
                required = {'c99/native'}
        if name == 'javascript' and row['id'].startswith('test/') and row['status'] == 'pass':
            # A timeout can leave a partial set of counts. Backend labels alone
            # cannot prove that all three completed the reference assertions.
            counts = row.get('assertions')
            if (not isinstance(counts, dict) or set(counts) != required
                    or any(type(n) is not int or not 0 <= n < 2**53 or str(n) != row.get('expected')
                           for n in counts.values())):
                raise ValueError(f"Inconsistent Test262 assertion counts for {row['id']}")
        if row['status'] == 'pass' and set(targets) != required:
            raise ValueError(f'{name}: missing or unexpected execution targets')
        if (row['status'] not in {'pass', 'fail', 'unresolved'} or
                (row['status'] == 'pass' and states != {'pass'} and not negative)):
            raise ValueError(f'{name}: unsupported outcome for {row["id"]}')
    if name == 'pascalscript':
        for row in results:
            fixture, separator, suffix = row['id'].partition('.')
            other = {'ps': 'script', 'script': 'ps'}.get(suffix.split('/')[0])
            if not separator or not other or f"{fixture}.{other}/{row['feature']}" not in seen:
                raise ValueError(f"Missing paired Pascal Script fixture for {row['id']}")
    categories = defaultdict(Counter)
    for feature in features:
        members = cases[feature['id']]
        status = feature_status(name, feature['id'], members)
        if feature['status'] != status or feature['cases'] != [r['id'] for r in members]:
            raise ValueError(f'{name}: inconsistent feature {feature["id"]}')
        categories[feature['category']][status] += 1
    if set(categories) != set(suite['categories']):
        raise ValueError(f'{name}: category mismatch')
    for key, counts in categories.items():
        expected = dict(total=sum(counts.values()), tested=counts['pass'] + counts['fail'],
                        passing=counts['pass'], failing=counts['fail'], untested=counts['untested'])
        if any(suite['categories'][key].get(k) != v for k, v in expected.items()):
            raise ValueError(f'{name}: inconsistent category {key}')
    outcomes = Counter(r['status'] for r in results)
    untested = sum(c['untested'] for c in categories.values())
    expected = dict(features=len(features), cases=len(results), tested_features=len(features)-untested,
                    untested_features=untested, passed=outcomes['pass'], failed=outcomes['fail'],
                    inventory_complete=all(f['status'] == 'pass' for f in features), backends=backends(suite))
    for key, numerator, denominator in [
            ('tested_feature_percent', len(features) - untested, len(features)),
            ('case_pass_percent', outcomes['pass'], len(results))]:
        expected[key] = round(100 * numerator / denominator, 2)
    if (summary.get('unresolved', 0) != outcomes['unresolved'] or
            any(summary.get(k) != v for k, v in expected.items())):
        raise ValueError(f'{name}: inconsistent summary')


def ancestor_capture(baseline, current):
    revisions = [item['commit'] for item in (baseline, current)]
    return (all(re.fullmatch('[a-f0-9]{40}', rev) for rev in revisions) and
            subprocess.run(['git', 'merge-base', '--is-ancestor', *revisions], cwd=ROOT).returncode == 0)


STANDALONE = {'cui', 'glsl', 'libgdx', 'love', 'mui', 'wgsl'}


def same_standalone_inputs(suite, baseline, current):
    # Compare the pre-run capture with the fresh capture made by update().
    # Only HEAD can move. Keep every path, digest, tracking flag and module pin.
    return (suite['name'] == baseline['suite'] in STANDALONE
            and dict(baseline, commit=current['commit']) == current
            and ancestor_capture(baseline, current))


def same_frozen_inputs(suite, baseline, current):
    # A concurrent commit can change HEAD and clean/dirty flags without
    # changing any byte used by the runner. Keep the original provenance.
    # Standalone reports require exact tracking flags and source links even
    # when the runner also recorded stable imports.
    if (suite['name'] in STANDALONE or suite.get('measurement', {}).get('imports_stable') is not True
            or validated_capture(suite) != baseline or baseline['suite'] != current['suite']):
        return False
    def hashes(snapshot):
        return [(item['path'], item['sha256']) for item in snapshot['inputs']]
    if hashes(baseline) != hashes(current):
        return False
    return ancestor_capture(baseline, current)


# Only language runtimes used to execute the library probes can be pinned.
# Keep the measured modules, drivers, inventory and cases tied to the checkout.
RUNTIME_REPOS = {'lua': ('modules/lua', ''), 'javascript': ('modules/javascript', ''),
                 'compiler': ('src/compiler', 'frontends/c99/include/')}


def compiler_modules(snapshot):
    # Mirror stagedInputs in freeze.ts. Only build-only modules are absent
    # from the sealed import tree. They remain in the full capture digest.
    names = snapshot.get('compiler_modules', [])
    paths = {row['path'] for row in snapshot['inputs'] if row['path'].startswith('modules/')}
    if (not isinstance(names, list) or not all(isinstance(path, str) and path in paths for path in names)
            or names != sorted(set(names)) or names and snapshot['suite'] not in {'javascript', 'typescript', 'python'}):
        raise ValueError('Invalid compiler module inventory')
    return set(names)


def verified_sdk_imports(suite, frozen):
    extra = {'tests/coverage/pylibs/java_values.c'}
    if any(row['path'] in extra for row in frozen['inputs']):
        # Python library probes also compile a Java driver.
        extra.add('src/compiler/shared/jvm/tables.bin')
    if frozen.get('suite') in {'java', 'kotlin'}:
        # Older measurements predate extraction of the shared JVM sources.
        paths = {row['path'] for row in frozen['inputs']}
        extra = {'src/compiler/frontends/java/numeric.c'}
        if 'src/compiler/frontends/java/zip.c' in paths:
            extra.update({'src/compiler/frontends/java/files.c', 'src/compiler/frontends/java/zip.c'})
        else:
            extra.add('src/compiler/frontends/java/archives.c')
        if 'src/compiler/shared/jvm/calendar.c' in paths:
            extra.update({'src/compiler/shared/jvm/calendar.c', 'src/compiler/shared/jvm/tables.bin'})
        else:
            extra.add('src/compiler/frontends/java/calendar.c')
        # Measurements before 2027 had no text output without a line break, and no sleep.
        extra.update({'src/compiler/frontends/java/console.c',
                      'src/compiler/frontends/java/host.c'} & paths)
        # Since 2027 the modules of a program share these instead of having copies.
        extra.update(path for path in paths if path.endswith('.ts') and
                     (path.startswith('src/compiler/shared/jvm/') or
                      Path(path).parent == Path('src/compiler/frontends/java')))
        required = extra | {'modules/time/gregorian.h', 'src/compiler/frontends/c99/include/math.h'}
        if not required <= {row['path'] for row in frozen['inputs']}:
            raise ValueError('Missing Java SDK imports')
    built = compiler_modules(frozen)
    prefixes = ('modules/', 'src/compiler/frontends/c99/include/')
    if frozen.get('suite') not in {'javascript', 'typescript'}:
        prefixes += ('src/compiler/frontends/java/library/', 'src/compiler/frontends/java/runtime/')
    imports = [row for row in frozen['inputs'] if row['path'] not in built
               and (row['path'].startswith(prefixes) or row['path'] in extra)]
    encoded = json.dumps(imports, separators=(',', ':'), ensure_ascii=False).encode()
    if sha256(encoded).hexdigest() != suite['measurement'].get('frozen_imports_sha256'):
        raise ValueError('Frozen SDK import digest mismatch')
    return imports


def pinned_blob(files, path):
    if path not in files:
        raise ValueError(f'Missing committed coverage input {path}')
    repo, _, _, mode, oid = files[path]
    if mode not in {'100644', '100755'}:
        raise ValueError(f'Expected regular coverage input {path}')
    return subprocess.check_output(['git', 'cat-file', 'blob', oid], cwd=ROOT / repo)


def archive_added_files(name, baseline, current, revision):
    # New files cannot have been imported from the frozen SDK. Prove both
    # complete inventories and every addition before comparing the old
    # files byte for byte in historical_runtimes. Never excuse a deletion.
    repo, subdir = RUNTIME_REPOS[name]
    prefix = repo + '/' + subdir
    old, new = ({i['path']: i['sha256'] for i in snapshot['inputs'] if i['path'].startswith(prefix)}
                for snapshot in (baseline, current))
    if not new.keys() - old.keys():
        return current
    if not re.fullmatch('[a-f0-9]{40}', revision):
        raise ValueError('Invalid ' + name + ' revision')
    git = ['git', '-C', str(ROOT / repo)]
    pin = subprocess.check_output(['git', 'rev-parse', current['commit'] + ':' + repo], cwd=ROOT, text=True).strip()
    if not old.keys() < new.keys() or subprocess.run([*git, 'merge-base', '--is-ancestor', revision, pin]).returncode:
        raise ValueError(f'Changed {name} file history')
    for rev, files in [(revision, old), (pin, new)]:
        committed = pinned_files(repo, rev, subdir)
        if committed.keys() != files.keys():
            raise ValueError(f'Changed {name} file inventory')
    added = new.keys() - old.keys()
    for path in added:
        data = pinned_blob(committed, path)
        if sha256(data).hexdigest() != new[path]:
            raise ValueError(f'Unverified {name} file addition')
    return dict(current, inputs=[i for i in current['inputs'] if i['path'] not in added])


def historical_runtimes(suite, current, revisions):
    frozen = validated_capture(suite)
    allowed = {'numpy': RUNTIME_REPOS.keys(), 'random': RUNTIME_REPOS.keys(),
               'typescript': {'compiler', 'javascript'}, 'javascript': {'compiler', 'javascript'}}
    if not frozen or not revisions or revisions.keys() - allowed.get(suite['name'], set()):
        raise ValueError('Invalid library runtime selection')
    imports = verified_sdk_imports(suite, frozen)
    hashes = {}
    for name, rev in revisions.items():
        repo, subdir = RUNTIME_REPOS[name]
        git = ['git', '-C', str(ROOT / repo)]
        if (not re.fullmatch('[a-f0-9]{40}', rev) or
                subprocess.run([*git, 'merge-base', '--is-ancestor', rev, 'origin/master']).returncode):
            raise ValueError(f'Unpublished runtime revision for {name}')
        prefix = repo + '/' + subdir
        files = {row['path'] for row in current['inputs'] if row['path'].startswith(prefix)}
        expected = {row['path']: row['sha256'] for row in imports if row['path'].startswith(prefix)}
        if not files or files != expected.keys():
            raise ValueError(f'Changed runtime file inventory for {name}')
        committed = pinned_files(repo, rev, subdir)
        for path in sorted(files):
            if '..' in Path(path).parts:
                raise ValueError('Unsafe runtime path')
            data = pinned_blob(committed, path)
            hashes[path] = sha256(data).hexdigest()
            if hashes[path] != expected[path]:
                raise ValueError(f'Runtime revision mismatch for {path}')
    return hashes


def python_build_rules(source):
    """Keep all rules except the compiler choice for the separate Android host tool."""
    # The Android profile compiler is a deferred variable used by this recipe
    # alone. Never mask other assignments, targets, prerequisites or recipes.
    target = b'$(BUILD_DIR)/ziran-android-crypto: '
    blocks = source.split(b'\n\n')
    for index, block in enumerate(blocks):
        lines = block.split(b'\n')
        if not any(line.startswith(target) for line in lines):
            continue
        while lines and lines[0].startswith(b'# ') and not lines[0].endswith(b'\\'):
            lines.pop(0)
        if lines and lines[0].startswith(b'ANDROID_PROFILE_CC = ') and not lines[0].endswith(b'\\'):
            lines.pop(0)
        if len(lines) != 3 or not lines[0].startswith(target) or not lines[2].startswith(b'\t$('):
            return None
        lines[0] = lines[0].removesuffix(b' Makefile')
        lines[2] = lines[2].replace(b'\t$(ANDROID_PROFILE_CC) ', b'\t$(CC) ', 1)
        blocks[index] = b'\n'.join(lines)
        rules = b'\n\n'.join(blocks)
        if b'ANDROID_PROFILE_CC' not in rules and rules.count(target) == 1:
            return rules
    return None


def script_build_rules(source):
    """Compare every rule consumed by the script compiler and its three runners."""
    # The standalone zx-core executable is not linked into any of them.
    # Accept only the complete old and static-PIE blocks from d09b38b0b and
    # its parent. Extra consumers of the link variable must still invalidate.
    start = source.find(b'\n\n# Small, statically selected host for headless')
    end = source.find(b'\n\n# A port supplies the context switches', start)
    if start >= 0 and end > start and sha256(source[start:end]).hexdigest() in {
            '5cb0533201c8232ac1c5966f2438ad1177db3a5e1e39552ea3627ab9075741a3',
            '4bd7d4bd10148072c768814403870d038499aa9e492ee06bb89555e508c7bd1d'}:
        remainder = source[:start] + source[end:]
        if b'ZX_CORE_LINK' in remainder:
            return None
        source = source[:start] + b'\n\n# verified standalone zx-core block' + source[end:]
    lines = source.splitlines(keepends=True)
    uses = [line for line in lines if re.search(rb'\b(?:HDRS|ZX_VIEW_HEADERS)\b', line)
            and not line.startswith((b'HDRS := ', b'HDRS += '))]
    if (len(uses) != 3 or not uses[0].startswith(b'ZX_VIEW_HEADERS := ')
            or uses[0].count(b'$(HDRS)') != 1
            or not uses[1].startswith(b'$(BUILD_DIR)/ziran-ui: ')
            or not uses[2].startswith(b'$(BUILD_DIR)/zx-view.so: ')
            or any(b'$(ZX_VIEW_HEADERS)' not in line for line in uses[1:])):
        return None
    # Never strip make expressions, compiler flags, recipes or continuations.
    return b''.join(line for index, line in enumerate(lines) if
                    not re.fullmatch(rb'HDRS \+= modules/[\w-]+/[\w-]+\.h\n', line)
                    or not index or lines[index - 1].rstrip().endswith(b'\\'))


def archived_script_makefile(baseline, current, revisions):
    if archived_makefile(baseline, current, script_build_rules):
        return True
    # The CLI now watches the existing DOM declarations when deciding to
    # rebuild. Accept only this dependency addition, with both declarations
    # verified against Git and the actual frozen compiler verified separately.
    if not revisions or 'compiler' not in revisions:
        return False
    path = 'frontends/typescript/dom.inc'
    pin = subprocess.check_output(['git', 'rev-parse', current['commit'] + ':src/compiler'], cwd=ROOT, text=True).strip()
    for snap, rev in [(baseline, revisions['compiler']), (current, pin)]:
        data = pinned_blob(pinned_files('src/compiler', rev, path), 'src/compiler/' + path)
        if [i['sha256'] for i in snap['inputs'] if i['path'] == 'src/compiler/' + path] != [sha256(data).hexdigest()]:
            return False
    def rules(source):
        fixed = [line for line in source.splitlines() if line.startswith(b'COMPILER_FIXED_HEADERS := ')]
        if len(fixed) != 1 or fixed[0].count(b'src/compiler/frontends/typescript/library.inc ') != 1:
            return None
        dom = b' src/compiler/frontends/typescript/dom.inc'
        anchor = b'src/compiler/frontends/typescript/library.inc'
        return script_build_rules(source.replace(fixed[0], fixed[0].replace(anchor + dom + b' ', anchor + b' '), 1))
    return archived_makefile(baseline, current, rules)


def archived_python_makefile(baseline, current):
    return archived_makefile(baseline, current, python_build_rules)


def archived_makefile(baseline, current, build_rules):
    """Prove a changed Makefile from both Git revisions before comparing build rules."""
    rules = []
    for snapshot in (baseline, current):
        rows = [item for item in snapshot['inputs'] if item['path'] == 'Makefile']
        if len(rows) != 1 or rows[0].get('tracked') is not True or rows[0].get('modified') is not False:
            return False
        source = subprocess.check_output(['git', 'cat-file', 'blob', snapshot['commit'] + ':Makefile'], cwd=ROOT)
        if sha256(source).hexdigest() != rows[0]['sha256']:
            return False
        rules.append(build_rules(source))
    if None in rules:
        return False
    if rules[0] == rules[1]:
        return True
    if build_rules is not script_build_rules or baseline.get('suite') != 'javascript':
        return False
    # dffedc9a5 moved publication of the completed file from Make to the
    # per-target lock holder. fb6134528 fixed its locale-dependent timestamp.
    # Compare both complete rule sets and the publication scripts to those
    # revisions. Never drop a compiler command, option or prerequisite.
    def blob(revision, path):
        return subprocess.check_output(['git', 'cat-file', 'blob', revision + ':' + path], cwd=ROOT)

    before = 'f93e81fdf409d63e9d483f49261bc65f01a4af89'
    after = 'dffedc9a54e83b50b120b5fc5032399f7237ff05'
    locale = 'fb613452866760c4eb4fab928791fab750b43767'
    script = 'tools/build-steady.sh'
    return (rules == [script_build_rules(blob(rev, 'Makefile')) for rev in (before, after)]
            and blob(baseline['commit'], script) == blob(before, script)
            and blob(current['commit'], script) in (blob(after, script), blob(locale, script)))


def sdk_source(revision, path):
    """Read either a pinned provider file or its historical SDK blob."""
    root = ROOT
    for mount in ('src/ui', 'src/platform', 'tests/coverage'):
        if path.startswith(mount + '/'):
            entry = subprocess.check_output(['git', 'ls-tree', revision, '--', mount], cwd=root)
            if entry.startswith(b'160000 commit '):
                root = root / mount
                revision = entry.split()[2].decode()
                path = path.removeprefix(mount + '/')
            break
    entry = subprocess.check_output(['git', 'ls-tree', revision, '--', path], cwd=root)
    data = subprocess.check_output(['git', 'cat-file', 'blob', revision + ':' + path], cwd=root,
                                   stderr=subprocess.PIPE)
    return entry, data


def native_source_matches(revision, item):
    """Verify native sources and linked ZX files against the SDK's exact Git pins."""
    path = item['path']
    if (item.get('tracked') is not True or item.get('modified') is not False
            or not re.fullmatch(r'src/(?:ui/html/dom\w*|ui/css/\w+|ui/scene3d_\w+|platform/x11/\w+|zx/\w+)\.[ch]', path)):
        return False
    def git(*args, cwd=ROOT):
        return subprocess.check_output(['git', *args], cwd=cwd, stderr=subprocess.PIPE)
    try:
        entry, data = sdk_source(revision, path)
        if path.startswith('src/zx/'):
            if not entry.startswith(b'120000 blob '):
                return False
            # The SDK exposes runner and specification files next to runtime
            # sources. Only follow the canonical link recorded in this tree.
            for repo in ('zx-runtime', 'zx-runner', 'spec/zx-spec'):
                source = 'src/' + Path(path).name if repo == 'spec/zx-spec' else path
                if data == f'../../{repo}/{source}'.encode():
                    break
            else:
                return False
            module = git('ls-tree', revision, '--', repo)
            if not module.startswith(b'160000 commit '):
                return False
            pin = module.split()[2].decode()
            if not git('ls-tree', pin, '--', source, cwd=ROOT / repo).startswith(b'100644 blob '):
                return False
            data = git('cat-file', 'blob', pin + ':' + source, cwd=ROOT / repo)
        elif not entry.startswith(b'100644 blob '):
            return False
        return sha256(data).hexdigest() == item['sha256']
    except subprocess.CalledProcessError:
        return False


def javascript_sdk_blob(revision, item):
    """Return the exact source of a regular, clean file in the measured SDK."""
    path = item['path']
    if (item.get('tracked') is not True or item.get('modified') is not False
            or not re.fullmatch('[a-f0-9]{40}', revision)
            or not re.fullmatch(r'[\w./-]+', path) or '..' in Path(path).parts or Path(path).is_absolute()):
        return None
    try:
        entry, data = sdk_source(revision, path)
        if not entry.startswith(b'100644 blob '):
            return None
        return data if sha256(data).hexdigest() == item['sha256'] else None
    except subprocess.CalledProcessError:
        return None


def javascript_driver_matches(baseline, current):
    sources = []
    for snapshot in (baseline, current):
        rows = [i for i in snapshot['inputs'] if i['path'] == 'tests/coverage/run.ts']
        if len(rows) != 1:
            return False
        data = javascript_sdk_blob(snapshot['commit'], rows[0])
        if data is None:
            return False
        sources.append(data.decode())
    return subprocess.run(['node', 'tests/coverage/javascript/driver.ts'], cwd=ROOT,
                          input=json.dumps(sources).encode(), stderr=subprocess.PIPE).returncode == 0


def javascript_header_digest(snapshot):
    # Same ordered path/hash pairs as the private header tree in javascript/run.ts.
    headers = [[row['path'], row['sha256']] for row in snapshot['inputs']
               if row['path'].startswith(('src/', 'modules/'))
               and row['path'].endswith(('.h', '.inc', '.def', '.generic'))]
    return sha256(json.dumps(headers, separators=(',', ':'), ensure_ascii=False).encode()).hexdigest()


# Read while preparing a run or loaded before its first result. The runner then
# uses frozen copies, so later checkout edits cannot reach the measurement.
JAVASCRIPT_SOURCES = re.compile(
    r'(?:tests/coverage/(?!run\.ts$).+|tools/.+|src/platform/(?:web|posix)/.+|src/platform/\w+\.c|src/pcre2\.c'
    r'|src/ui/html/library/.+|src/zx/(?:format|opcodes|reader)\.ts|src/ui/graphical\.mk|zx-(?:runner|runtime)/\w+\.mk'
    r'|package(?:-lock)?\.json|Makefile|ziran)')


def javascript_source_matches(revision, item):
    """Prove a measured source against the exact file in its recorded Git revision."""
    path = item['path']
    if not re.fullmatch(r'[\w./-]+', path) or '..' in Path(path).parts or Path(path).is_absolute():
        return False

    def git(*args, cwd=ROOT):
        return subprocess.check_output(['git', *args], cwd=cwd, stderr=subprocess.PIPE)

    def matches(data):
        return sha256(data).hexdigest() == item['sha256']

    try:
        linked = path.startswith(('zx-runner/', 'zx-runtime/'))
        if not linked:
            if item.get('tracked') is not True or item.get('modified') is not False:
                return False
            entry, data = sdk_source(revision, path)
            mode = entry.split(b' ')[0]
            if mode in {b'100644', b'100755'}:
                return matches(data)
            if mode != b'120000':
                return False
            path = os.path.normpath(Path(path).parent / data.decode())
        # The SDK links files of these repositories, and captures list their
        # own paths as untracked. The pin in this revision fixes the bytes.
        for repo in ('zx-runner', 'zx-runtime', 'spec/zx-spec'):
            if path.startswith(repo + '/'):
                entry = git('ls-tree', revision, '--', repo)
                if not entry.startswith(b'160000 commit '):
                    return False
                pin, source = entry.split()[2].decode(), path[len(repo) + 1:]
                if not git('ls-tree', pin, '--', source, cwd=ROOT / repo).startswith(b'100644 blob '):
                    return False
                return matches(git('cat-file', 'blob', pin + ':' + source, cwd=ROOT / repo))
    except subprocess.CalledProcessError:
        pass
    return False


def javascript_dependency_matches(revision, item):
    """Prove a frozen dependency against the submodule pinned by this SDK."""
    path = item['path']
    match = re.fullmatch(r'modules/(bytes|host|json|math|text|time)/([\w./-]+)', path)
    if (not match or item.get('tracked') is not True or item.get('modified') is not False
            or any(part in {'', '.', '..'} for part in match[2].split('/'))):
        return False
    name, source = match.groups()
    repo = 'modules/' + name

    def git(*args, cwd=ROOT):
        return subprocess.check_output(['git', *args], cwd=cwd, stderr=subprocess.PIPE)

    try:
        pin = sdk_modules.committed(ROOT, revision).get(name)
        if not pin:
            return False
        if item.get('source_url') != f'https://git.waozi.xyz/ziran/{name}/src/commit/{pin}/{source}':
            return False
        if not git('ls-tree', pin, '--', source, cwd=ROOT / repo).startswith(b'100644 blob '):
            return False
        data = git('cat-file', 'blob', pin + ':' + source, cwd=ROOT / repo)
        return sha256(data).hexdigest() == item['sha256']
    except (subprocess.CalledProcessError, ValueError):
        return False


def archived_toolchain(suite, baseline, current, runtime_revisions=None):
    """Only for historical site snapshots. Never used by registry publication."""
    if suite['name'] in {'c', 'go', 'go-stdlib', 'java', 'kotlin'}:
        # These suites seal their compiler, native runtime and workers before
        # executing cases. Only compiler build sources may advance. Keep all
        # runtime imports, headers, tools, drivers and cases byte-identical.
        if (runtime_revisions or validated_capture(suite) != baseline or
                suite['measurement'].get('imports_stable') is not True or
                current['suite'] != suite['name'] or not ancestor_capture(baseline, current)):
            return False
        if suite['name'] in {'java', 'kotlin'}:
            verified_sdk_imports(suite, baseline)

        def required(snapshot):
            for row in snapshot['inputs']:
                path = row['path']
                if (path.startswith('src/compiler/') and path.endswith(('.c', '.h', '.inc'))
                        and not path.startswith(('src/compiler/frontends/c99/include/',
                                                 'src/compiler/frontends/java/',
                                                 'src/compiler/shared/jvm/'))):
                    continue
                yield path, row['sha256']
        return list(required(baseline)) == list(required(current))
    if suite['name'] == 'rust':
        # An open executable stays fixed across atomic replacements of the build.
        # Allow only those replacements, never changes to the cases or libraries.
        if (runtime_revisions or validated_capture(suite) != baseline or
                not ancestor_capture(baseline, current) or current['suite'] != 'rust'):
            return False
        # New independent frontend fixtures cannot enter a sealed run. Preserve
        # every original path, including unassigned fixtures and dependencies.
        fixtures = 'src/compiler/frontends/rust/tests/programs/'
        original = {row['path'] for row in baseline['inputs']}
        assigned = {row['id'].split('/', 1)[0] for row in suite.get('results', [])}

        def sources(snapshot):
            return [(row['path'], row['sha256']) for row in snapshot['inputs']
                    if row['path'] not in RUST_TOOLS.values() and
                    (row['path'] in original or not row['path'].startswith(fixtures) or
                     Path(row['path']).suffix not in {'.rs', '.c'} or Path(row['path']).name in assigned)]
        return sources(baseline) == sources(current) and all(
            any(row['path'] == path for row in current['inputs']) for path in RUST_TOOLS.values())
    language = suite['name'] in {'typescript', 'javascript', 'python'}
    ui = suite['name'] in {'cui', 'html', 'love', 'mui', 'x-charts'}
    if ((not language and not ui and suite['name'] not in {'ip', 'requests', 're', 'lua', 'numpy', 'random'})
            or validated_capture(suite) != baseline
            or suite['measurement'].get('imports_stable') is not True
            or current['suite'] != baseline['suite']):
        return False
    revisions = [item['commit'] for item in (baseline, current)]
    if not all(re.fullmatch('[a-f0-9]{40}', rev) for rev in revisions):
        return False
    if subprocess.run(['git', 'merge-base', '--is-ancestor', *revisions], cwd=ROOT).returncode:
        return False
    if suite['name'] in {'typescript', 'javascript'}:
        for name in ('compiler', 'javascript'):
            if name in (runtime_revisions or {}):
                current = archive_added_files(name, baseline, current, runtime_revisions[name])
    pinned = historical_runtimes(suite, current, runtime_revisions) if runtime_revisions else {}
    if language or ui:
        # The web engine is frozen by language suites. UI probes freeze the
        # compiler but still require the live web and native sources to match.
        artifacts = suite['measurement']['artifacts']
        if language and not {'web_worker', 'web_module', 'web_wasm'} <= artifacts.keys():
            return False
        harness = ['tests/coverage/freeze.ts', 'scripts/site_coverage.py']
        if ui:
            harness.append('tests/coverage/run.ts')
        # The Python workers invoke the frozen compiler and runner directly.
        # The checkout launcher is build tooling. Retain its exact Git hash
        # alongside the harness, never the hash of an uncommitted launcher.
        if suite['name'] == 'python':
            if not any(item['path'] == 'ziran' for item in current['inputs']):
                return False
            harness.append('ziran')
        for path in harness:
            _, source = sdk_source(revisions[0], path)
            pinned[path] = sha256(source).hexdigest()
    # Compiler, runner and web artifacts were hashed before and after use.
    # Verify explicitly pinned language runtimes from Git and all other
    # modules, drivers, inventories and cases from the live checkout.
    def checked_inputs(snapshot):
        result = {}
        for item in snapshot['inputs']:
            path = item['path']
            # The native JS dependency graph includes system libxml2 headers.
            # Accept only those present in the independently captured graph,
            # and compare their hashes like every other live input.
            system_header = (suite['name'] == 'javascript' and path.startswith('/usr/include/libxml2/')
                             and path.endswith('.h') and any(i['path'] == path for i in current['inputs']))
            if (Path(path).is_absolute() and not system_header) or '..' in Path(path).parts:
                raise ValueError('Unsafe archived input path')
            if language or ui:
                # Keep drivers, cases, SDK imports, web sources and C99 headers
                # byte-identical. Android and desktop GPU hosts aren't run here.
                if language and path.startswith(('src/platform/android/', 'src/platform/gpu/')):
                    continue
                if path.startswith('src/compiler/') and not path.startswith('src/compiler/frontends/c99/include/'):
                    continue
                result[path] = item['sha256']
                continue
            if path in {'Makefile', 'tests/coverage/README.md', 'scripts/site_coverage.py', 'tools/compiler-cache.py'}:
                continue
            if path.startswith(('src/compiler/', 'src/zx/', 'src/platform/', 'src/ui/')) and not path.startswith(
                    'src/compiler/frontends/c99/include/'):
                continue
            result[path] = item['sha256']
        return result
    measured, live = checked_inputs(baseline), checked_inputs(current)
    if ui and any(live.get(path) != digest for path, digest in pinned.items()):
        return False
    # Both script runners preprocess the native runtime before measuring
    # and hash the resulting object, copied headers and providers at both
    # ends. Only accept drift between two independently verifiable Git blobs.
    if suite['name'] in {'javascript', 'typescript'} and {'zx-html.so', 'zx-modules.so'} <= artifacts.keys():
        before, after = ({row['path']: row for row in snap['inputs']} for snap in (baseline, current))
        if suite['name'] == 'javascript':
            driver = 'tests/coverage/run.ts'
            if measured.get(driver) != live.get(driver):
                if not javascript_driver_matches(baseline, current):
                    return False
                pinned[driver] = measured[driver]
            # The worker compiles each native entry against the private header
            # tree. Prove the complete tree, then verify each changed Git blob.
            headers = [path for path in live if path.startswith('src/')
                       and path.endswith(('.h', '.inc', '.def', '.generic'))
                       and not path.startswith(('src/zx/', 'src/compiler/')) and measured.get(path) != live[path]]
            if headers and javascript_header_digest(baseline) != artifacts['native_headers']:
                return False
            for path in headers:
                if not javascript_source_matches(revisions[1], after[path]):
                    return False
                if path in measured:
                    if not javascript_source_matches(revisions[0], before[path]):
                        return False
                    pinned[path] = measured[path]
                else:
                    # A newly linked DOM header cannot have been read from the
                    # frozen tree. Reject omissions of pre-existing files.
                    if (not re.fullmatch(r'src/ui/html/dom\w*\.h', path)
                            or subprocess.check_output(['git', 'ls-tree', revisions[0], '--', path], cwd=ROOT)):
                        return False
                    del live[path]
            # Only runs that also froze the API worker are independent of later
            # edits. The measured file must be the committed one. A file that
            # appeared later must not have existed in the measured revision.
            if 'api_worker' in artifacts:
                for path in sorted(measured.keys() | live.keys()):
                    # A package file that only later cases import. Its package
                    # has to be the measured one.
                    package = re.match(r'node_modules/(?:@[^/]+/)?[^/]+/', path)
                    if package and path not in measured:
                        shared = [other for other in measured if other.startswith(package[0])]
                        if not shared or any(measured[other] != live.get(other) for other in shared):
                            return False
                        del live[path]
                        continue
                    if measured.get(path) == live.get(path) or not JAVASCRIPT_SOURCES.fullmatch(path):
                        continue
                    if path in measured:
                        if not javascript_source_matches(revisions[0], before[path]):
                            return False
                        live[path] = measured[path]
                    elif subprocess.check_output(['git', 'ls-tree', revisions[0], '--', path], cwd=ROOT):
                        return False
                    else:
                        del live[path]
        if measured.keys() != live.keys():
            return False
        if measured.get('Makefile') != live.get('Makefile'):
            if not archived_script_makefile(baseline, current, runtime_revisions):
                return False
            pinned['Makefile'] = measured['Makefile']
        # JavaScript executes from the frozen SDK. A dependency may move
        # during the run. Require the complete frozen import digest and both
        # exact SDK gitlinks. The tested runtime still needs its explicit pin.
        if suite['name'] == 'javascript':
            dependencies = [path for path in measured if path.startswith('modules/')
                            and not path.startswith('modules/javascript/') and measured[path] != live[path]]
            if dependencies:
                verified_sdk_imports(suite, baseline)
            for path in dependencies:
                if not (javascript_dependency_matches(revisions[0], before[path])
                        and javascript_dependency_matches(revisions[1], after[path])):
                    return False
                pinned[path] = measured[path]
        # CSS is linked into the frozen HTML provider. Window and scene
        # sources are captured by the SDK inventory but never run headlessly.
        for path in measured:
            if path not in pinned and measured[path] != live[path] and path.startswith(('src/ui/', 'src/zx/', 'src/platform/x11/')):
                if not (native_source_matches(revisions[0], before[path])
                        and native_source_matches(revisions[1], after[path])):
                    return False
                pinned[path] = measured[path]
    if suite['name'] == 'python' and measured.get('Makefile') != live.get('Makefile'):
        if not archived_python_makefile(baseline, current):
            return False
        pinned['Makefile'] = measured['Makefile']
    return measured == (live | pinned)


def validate(report, suite, baseline, current, *, archive=False, runtime_revisions=None):
    if compiler_modules(baseline) != compiler_modules(current):
        raise ValueError('Changed compiler module inventory')
    if runtime_revisions and not archive:
        raise ValueError('Historical runtimes require --archive')
    name = suite['name']
    stamp = datetime.fromisoformat(report['generated_at'])
    if (report['format'] != 1 or stamp.tzinfo is None or stamp > datetime.now(timezone.utc)
            or report['commit'] != baseline['commit'] or name != baseline['suite']
            or not baseline['inputs']
            or (archive and not archived_toolchain(suite, baseline, current, runtime_revisions))
            or (not archive and baseline != current and not same_frozen_inputs(suite, baseline, current)
                and not same_standalone_inputs(suite, baseline, current))):
        raise ValueError(f'{name}: invalid date, stale checkout or changed measurement inputs')
    if name in FROZEN | {'numpy', 'random'} and not suite.get('measurement'):
        raise ValueError(f'{name}: missing frozen artifacts')
    if name in {'javascript', 'typescript'} and suite['measurement'].get('imports_stable') is not True:
        raise ValueError(f'{name}: missing proof of stable imports')
    if name in FRONTENDS | UI_REPORTS | {'ip', 'tcpip', 'requests', 're', 'random', 'numpy'}:
        validate_scores(suite)
    elif (ROOT / 'tests/coverage' / name / 'inventory.json').is_file():
        inventory = json.loads((ROOT / 'tests/coverage' / name / 'inventory.json').read_text())
        validate_inventory(suite, inventory)



def python_uses_input_engine(results, inputs):
    """Match the selected programs' Stdin headers in tests/coverage/python/verify.ts."""
    # Historical input reports also require the full engine evidence.
    if any(row["feature"] == "builtin.input" for row in results):
        return True
    programs = {row["id"].removesuffix("-" + row["feature"]) for row in results if "id" in row}
    hashes = {item["path"]: item["sha256"] for item in inputs}
    for name in sorted(programs):
        path = "tests/coverage/python/programs/" + name
        if not re.fullmatch(r"[\w.-]+\.py", name) or path not in hashes:
            raise ValueError("Missing captured Python program")
        source = (ROOT / path).read_bytes()
        if sha256(source).hexdigest() != hashes[path]:
            raise ValueError(f"Python program differs from frozen input: {name}")
        lines = source.decode("utf8").splitlines()
        if len(lines) > 1 and lines[1].startswith("# Stdin: "):
            stdin = json.loads(lines[1].removeprefix("# Stdin: "))
            if not isinstance(stdin, str):
                raise ValueError("Stdin must be a JSON string")
            if stdin:
                return True
    return False


RUST_TOOLS = {'compiler': 'src/compiler/frontends/rust/build/rust', 'zx': 'build/ziran-compile',
              'runner': 'build/ziran-run'}


def validated_capture(suite):
    measurement = suite.get("measurement")
    if measurement is None:
        return None
    expected_artifacts = {
        "rust": {*RUST_TOOLS, "reference", "host", "library"},
        "lua": {"compiler", "runner", "zx-modules.so", "reference", "web_module", "web_wasm", "web_bridge", "native_host", "native_runtime", "native", "expected"},
        **{name: {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so"}
           for name in PY_LIB_SUITES},
        "requests": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-http.so", "zx-modules.so"},
        "ip": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so", "lua_worker", "lua_module", "lua_wasm"},
        "json": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so", "lua_worker", "lua_module", "lua_wasm"},
        "xml": {"compiler", "reference"},
        **{name: {"compiler", "reference"} for name in ("cui", "love", "mui", "x-charts")},
        "react": {"compiler", "runner", "zx-html.so", "zx-modules.so", "reference",
                  "react_provider", "react_config"},
        "html": {"compiler", "runner", "zx-html.so", "zx-modules.so", "input_probe", "markup_probe", "reference"},
        "javascript": {"compiler", "runner", "worker", "reference", "engine262", "native_runtime",
                       "native_headers", "zx-html.so", "web_worker", "web_module", "web_wasm"},
        "python": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-http.so"},
        "raygui": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "raylib": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "direct2d": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "c": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "go": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "go-stdlib": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "kotlin": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "java": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "typescript": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "three": {"compiler", "runner", "module", "image", "reference", "native_runtime", "native_headers"},
    }.get(suite["name"])
    if suite["name"] == "react" and measurement.get("imports_stable") is not True:
        raise ValueError("Unverified React imports")
    if suite["name"] == "javascript":
        inputs = {item["path"] for item in measurement.get("capture", {}).get("inputs", [])}
        if "tools/runner/register.c" in inputs:
            expected_artifacts.add("zx-modules.so")
        if "modules/javascript/temporal.c" in inputs:
            expected_artifacts.add("library_worker")
        if "tests/coverage/javascript/api-worker.ts" in inputs:
            expected_artifacts.add("api_worker")
        if any(row["id"].startswith("api/") for row in suite["results"]):
            expected_artifacts.update({"library_worker", "library_programs"})
            required = {"tests/coverage/javascript/library.ts", "tests/coverage/typescript/programs.ts",
                        "tests/coverage/typescript/oracle.ts", "tests/coverage/portable.ts"}
            if not required <= inputs:
                raise ValueError("Missing JavaScript API measurement inputs")
    if suite["name"] in {"javascript", "typescript"} and any(
            row.get("feature", "").startswith("library/WebTransport") for row in suite.get("results", [])):
        expected_artifacts.add("libzx-webtransport.so")
    if suite["name"] in {"javascript", "typescript", "java"} and any(
            row["path"] == "tools/web/reader.mjs" for row in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("image_reader")
    if suite["name"] == "c" and any(item["path"] == "tests/coverage/python/providers.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("zx-process.so")
    if suite["name"] == "python":
        # Input fixtures use the bundled web engine. Older captures and runs
        # limited to other fixtures did not build these three artifacts.
        inputs = {item["path"] for item in measurement.get("capture", {}).get("inputs", [])}
        if "tests/coverage/python/providers.c" in inputs:
            expected_artifacts.add("python_host")
        if "modules/process/command-host.c" in inputs:
            expected_artifacts.add("zx-process.so")
        if "tools/runner/register.c" in inputs:
            expected_artifacts.update({"zx-modules.so", "zx-html.so"})
        if "tests/coverage/web-engine.ts" in inputs and python_uses_input_engine(
                suite["results"], measurement["capture"]["inputs"]):
            expected_artifacts.update({"web_worker", "web_module", "web_wasm"})
    if suite["name"] == "go-stdlib" and any(item["path"] == "modules/process/node-descriptors.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("descriptors.node")
    if suite["name"] == "go-stdlib" and any(item["path"] == "modules/process/system.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("zx-process.so")
    if suite["name"] == "go-stdlib" and any(item["path"] == "modules/time/instants.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("zx-modules.so")
    if suite["name"] == "typescript":
        # Use the frozen build inputs to identify older runs. A missing artifact
        # must never downgrade a measurement to an earlier set of requirements.
        inputs = {item["path"] for item in measurement.get("capture", {}).get("inputs", [])}
        if "tests/coverage/javascript/api-worker.ts" in inputs:
            expected_artifacts.update({"api_worker", "browser_reference", "typescript_cases"})
        if "tests/coverage/web-engine.ts" in inputs or "tools/native-env" in inputs:
            expected_artifacts.update({"web_worker", "web_module", "web_wasm"})
        if "tools/native-env" in inputs:
            expected_artifacts.add("zx-html.so")
        if "tools/runner/register.c" in inputs:
            expected_artifacts.add("zx-modules.so")
    if suite["name"] == "ip":
        for language in ("typescript", "javascript", "java", "c"):
            if language + "_wasm" in measurement.get("artifacts", {}):
                expected_artifacts.update(language + suffix for suffix in ("_worker", "_module", "_wasm"))
    if suite["name"] in {"ip", "json"} and "python_wasm" in measurement.get("artifacts", {}):
        expected_artifacts |= {"python_worker", "python_module", "python_wasm"}
    if suite["name"] == "raygui" and any(
            "browser" in result.get("backends", {}) for result in suite["results"]):
        expected_artifacts |= {"browser_worker", "controls_image", "controls_web_html",
                               "controls_web_js", "controls_web_image"}
    if suite["name"] == "raylib" and any(
            "browser" in result.get("backends", {}) for result in suite["results"]):
        expected_artifacts |= {
            "audio_provider", "audio_browser_worker", "audio_image", "audio_web_html",
            "audio_web_js", "audio_web_image", "audio_web_module", "audio_web_wasm"}
    if suite["name"] == "raylib":
        if any(result["id"].startswith("cases.c-") and "browser" in result.get("backends", {})
               for result in suite["results"]):
            expected_artifacts |= {"graphics_image", "graphics_web_html", "graphics_web_js",
                                   "graphics_web_image"}
        for program in ("window", "managed", "borderless"):
            if any(result["id"].startswith(f"{program}.c-") for result in suite["results"]):
                expected_artifacts.add("window_provider")
                expected_artifacts.update(f"{program}_{suffix}" for suffix in
                                          ("image", "web_html", "web_js", "web_image"))
    if (expected_artifacts is None
            or measurement.get("validated_before_and_after_freeze") is not True
            or measurement.get("artifacts_stable") is not True
            or set(measurement.get("artifacts", {})) != expected_artifacts
            or not all(re.fullmatch("[a-f0-9]{64}", value) for value in measurement["artifacts"].values())):
        raise ValueError("Invalid frozen coverage measurement")
    capture = measurement["capture"]
    canonical = json.dumps(capture, separators=(",", ":"), ensure_ascii=False).encode()
    if sha256(canonical).hexdigest() != measurement.get("capture_sha256"):
        raise ValueError("Frozen capture digest mismatch")
    if (capture.get("suite") != suite["name"] or not capture.get("inputs")
            or len({item["path"] for item in capture["inputs"]}) != len(capture["inputs"])
            or not all(re.fullmatch("[a-f0-9]{64}", item["sha256"]) for item in capture["inputs"])):
        raise ValueError("Invalid frozen source inputs")
    if suite['name'] == 'rust':
        hashes = {row['path']: row['sha256'] for row in capture['inputs']}
        if (measurement.get('imports_stable') is not True or
                any(hashes.get(path) != measurement['artifacts'][key] for key, path in RUST_TOOLS.items())):
            raise ValueError('Rust tool digest mismatch')
    if suite["name"] in {"javascript", "typescript"}:
        # Older captures predate the shared SDK import inventory. Once both
        # kinds are captured, omitting the digest must not bypass the check.
        paths = {item["path"] for item in capture["inputs"]}
        required = {"modules/javascript/parents.c", "src/compiler/frontends/c99/include/math.h"}
        if required <= paths or "frozen_imports_sha256" in measurement:
            if not required <= paths:
                raise ValueError("Missing ECMAScript SDK imports")
            verified_sdk_imports(suite, capture)
    if suite["name"] in {"c", "kotlin"} and "frozen_imports_sha256" in measurement:
        verified_sdk_imports(suite, capture)
    if suite["name"] == "java" and ("image_reader" in expected_artifacts or "frozen_imports_sha256" in measurement):
        if "image_reader" not in expected_artifacts:
            raise ValueError("Missing Java image reader")
        verified_sdk_imports(suite, capture)
    return capture
