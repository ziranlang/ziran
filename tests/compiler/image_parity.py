#!/usr/bin/env python3
"""Audit documented example entries using an existing, read-only SDK build.

Run bounded, resumable parts within the project's resource budget. This
compiles images and inspects their graphs; it does not execute apps or declare
behavior equivalent merely because an example directory has the same name.
It leaves the table of source lines out of every comparison.
"""
import argparse
from collections import Counter, defaultdict
import fnmatch
import hashlib
import json
import os
import re
import signal
from pathlib import Path
import subprocess
import sys
import time
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from image_lines import without_lines

EXTENSIONS = {'.ts', '.tsx', '.js', '.jsx', '.lua', '.py', '.java', '.c'}
EXCLUDED = {'modules', 'node_modules', 'vendor', 'build', '.git'}
AUDIT_SCHEMA = 7


def digest(data):
    return hashlib.sha256(data).hexdigest()


def discover(root):
    groups = defaultdict(list)
    for source in sorted((root / 'examples').rglob('*')):
        relative = source.relative_to(root)
        if not source.is_file() or source.suffix not in EXTENSIONS:
            continue
        if EXCLUDED.intersection(relative.parts[1:-1]):
            continue
        if source.stem.lower() == 'main':
            groups[str(relative.parent)].append(str(relative))
        elif relative.parent == Path('examples/frameworks'):
            stem = source.stem.lower()
            if stem == 'loveorbit':
                stem = 'love'
            if stem in {'love', 'marked', 'react', 'three', 'xterm'}:
                groups['examples/frameworks/' + stem].append(str(relative))
        # These launchers are the public six-language palette entries in
        # website/scripts/site_frameworks.py. Their sample.* files are imported
        # libraries, rather than standalone UI programs.
        elif (relative.parent in {Path('examples/raylib'), Path('examples/raygui')}
              and source.suffix == '.tsx'
              and source.stem in {'ts', 'js', 'c', 'lua', 'java', 'py'}):
            groups[str(relative.parent)].append(str(relative))
        elif relative == Path('examples/gdx/Catch.java'):
            groups['examples/gdx/console'].append(str(relative))
    for manifest in sorted((root / 'examples').rglob('ziran.toml')):
        if EXCLUDED.intersection(manifest.relative_to(root).parts[1:-1]):
            continue
        data = tomllib.loads(manifest.read_text())
        entries = list(data.get('entries', {}).values())
        if data.get('app', {}).get('source'):
            entries.append(data['app']['source'])
        for entry in entries:
            if not isinstance(entry, str):
                continue
            source = (manifest.parent / entry).resolve()
            if root not in source.parents or not source.is_file() or source.suffix not in EXTENSIONS:
                continue
            relative = source.relative_to(root)
            name = str(relative.parent)
            if source.stem.lower() != 'main':
                name += '/' + source.stem
            groups[name].append(str(relative))
    return {name: sorted(set(sources)) for name, sources in sorted(groups.items())}


def git(root, *args):
    return subprocess.check_output(['git', '-C', str(root), *args], text=True).strip()


def source_inventory(root):
    """Include untracked helpers/assets that Git diffs and entry lists omit."""
    paths = [root / path for path in ('examples', 'modules', 'src/compiler')
             if (root / path).is_dir()]
    if not paths:
        return digest(b'')
    listing = subprocess.run(['rg', '--files', '--hidden', '-0', *map(str, paths)],
                             stdout=subprocess.PIPE, check=False)
    if listing.returncode not in (0, 1):
        listing.check_returncode()
    result = hashlib.sha256()
    for raw in sorted(listing.stdout.split(b'\0')):
        if not raw:
            continue
        path = Path(os.fsdecode(raw))
        relative = path.relative_to(root)
        if {'.git', 'build', '__pycache__'}.intersection(relative.parts):
            continue
        result.update(os.fsencode(relative))
        result.update(b'\0')
        with path.open('rb') as stream:
            result.update(hashlib.file_digest(stream, 'sha256').digest())
    return result.hexdigest()


def snapshot(root):
    compiler = root / 'build/ziran-compile'
    revisions = {
        'audit_schema': AUDIT_SCHEMA,
        'sdk': git(root, 'rev-parse', 'HEAD'),
        'compiler': git(root / 'src/compiler', 'rev-parse', 'HEAD'),
        'compiler_binary_sha256': digest(compiler.read_bytes()),
        'independent_reader_sha256': digest((root / 'spec/zx-spec/build/zx01-check').read_bytes()),
        'source_inventory_sha256': source_inventory(root),
        'entry_sources_sha256': digest(json.dumps({source: digest((root / source).read_bytes())
            for sources in discover(root).values() for source in sources}, sort_keys=True).encode()),
        'module_revisions': git(root, 'submodule', 'status', '--recursive'),
        'tracked_diff_sha256': digest(subprocess.check_output(
            ['git', '-C', str(root), 'diff', 'HEAD', '--submodule=diff', '--binary'])),
    }
    revisions['id'] = digest(json.dumps(revisions, sort_keys=True).encode())
    return revisions


def atomic_json(path, value):
    temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(value, indent=2, sort_keys=True) + '\n')
    temporary.replace(path)


def tail(path, limit=12000):
    with path.open('rb') as stream:
        stream.seek(max(0, path.stat().st_size - limit))
        return stream.read().decode('utf-8', errors='replace')


def compile_status(message, cache):
    if message.startswith('timeout:'):
        return 'compile-timeout'
    missing = re.search(r'cannot resolve source package \S+ at ([^\n]+)', message)
    if missing and cache.resolve() in Path(missing[1]).resolve().parents:
        return 'dependency-unprepared'
    return 'compile-error'


def command(args, out, env, timeout, destination=None):
    stdout = destination or out / 'command.stdout'
    stderr = out / 'command.stderr'
    with stdout.open('wb') as output, stderr.open('wb') as errors:
        process = subprocess.Popen([str(x) for x in args], cwd=out, env=env,
                                   stdout=output, stderr=errors, start_new_session=True)
        try:
            process.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
            return False, 'timeout: ' + repr(args) + '\n' + tail(stderr)
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
    if process.returncode:
        return False, f'exit {process.returncode}: {args!r}\n' + tail(stderr) + tail(stdout)
    return True, tail(stderr)


def measure(root, out, env, group, source, revision, timeout):
    key = digest(source.encode())[:20]
    image = out / (key + '.zx')
    graph_file = out / 'inspect.json'
    result = {'group': group, 'source': source, 'language': Path(source).suffix[1:],
              'audit_schema': AUDIT_SCHEMA,
              'revision': revision['id'], 'source_sha256': digest((root / source).read_bytes()),
              'status': 'compile-error', 'behavior': 'not-executed'}
    started = time.monotonic()
    ok, message = command([root / 'build/ziran-compile', 'encode', root / source,
                           '--sdk-from', root, '-o', image], out, env, timeout)
    result['diagnostic'] = message
    if not ok:
        result['status'] = compile_status(message, Path(env['XDG_CACHE_HOME']))
    if ok:
        # Source lines differ between languages by nature.
        data = without_lines(image.read_bytes())
        result.update(bytes=len(data), sha256=digest(data))
        ok, message = command([root / 'spec/zx-spec/build/zx01-check', image],
                              out, env, timeout)
        if not ok:
            result.update(status='verify-error', diagnostic=message)
        else:
            ok, message = command([root / 'build/ziran-compile', 'inspect', image, '--graph'],
                                  out, env, timeout, graph_file)
            if not ok:
                result.update(status='inspect-error', diagnostic=message)
            else:
                try:
                    inspected = json.loads(graph_file.read_text())
                    graph = inspected['graph']
                    modules = []
                    for index, module in enumerate(graph['modules']):
                        functions = [f for f in graph['functions'] if f['module'] == index]
                        operations = Counter(op['op'] for f in functions for block in f['blocks']
                                             for op in block['instructions'])
                        modules.append({'identity': module['identity'],
                                        'body_bytes': sum(f['size'] for f in functions),
                                        'function_count': len(functions),
                                        'functions': dict(Counter(f['name'] for f in functions)),
                                        'function_bytes': {name: sum(f['size'] for f in functions
                                                            if f['name'] == name)
                                                           for name in {f['name'] for f in functions}},
                                        'instruction_bytes': sum(op['size'] for f in functions
                                                for block in f['blocks'] for op in block['instructions']),
                                        'operations': dict(operations)})
                    result.update(status='measured', modules=modules,
                                  imports=graph.get('imports', []),
                                  capabilities=inspected.get('capabilities'),
                                  services=inspected.get('services'),
                                  function_count=len(graph['functions']),
                                  non_function_bytes=result['bytes'] - sum(
                                      m['body_bytes'] for m in modules))
                except (ValueError, KeyError, TypeError) as error:
                    result.update(status='inspect-error', diagnostic=repr(error))
    result['seconds'] = round(time.monotonic() - started, 3)
    if graph_file.exists():
        graph_file.unlink()
    persisted = dict(result)
    if persisted['status'] == 'measured':
        persisted['status'] = 'revision-unsealed'
    atomic_json(out / 'rows' / (key + '.json'), persisted)
    return result


def summarize(groups, rows, current_revision):
    grouped = defaultdict(list)
    for row in rows:
        grouped[row['group']].append(row)
    summary = {'groups': len(groups), 'variants': sum(map(len, groups.values())),
               'recorded': len(rows), 'current_revision': current_revision,
               'statuses': dict(Counter(row['status'] for row in rows)),
               'comparisons': [], 'causes': [], 'errors': []}
    causes = defaultdict(lambda: {'groups': set(), 'added_body_bytes': 0,
                                  'removed_body_bytes': 0})
    for group, sources in groups.items():
        records = grouped[group]
        good = [r for r in records if r['status'] == 'measured']
        versions = {r['revision'] for r in records}
        complete = len(records) == len(sources)
        verified = complete and len(good) == len(sources) and len(versions) == 1
        comparable = verified and len(sources) > 1
        comparison = {'group': group, 'complete': complete, 'verified': verified,
                      'comparable': comparable,
                      'variants_recorded': len(records), 'variants_expected': len(sources),
                      'semantic_equivalence': 'not-established', 'images': [
                          {key: row.get(key) for key in
                           ('source', 'status', 'bytes', 'sha256', 'revision')}
                          for row in records]}
        if comparable:
            comparison['byte_identical'] = len({r['sha256'] for r in good}) == 1
            comparison['min_bytes'] = min(r['bytes'] for r in good)
            comparison['max_bytes'] = max(r['bytes'] for r in good)
            comparison['size_ratio'] = comparison['max_bytes'] / comparison['min_bytes']
            reference = min(good, key=lambda r: (
                {'.tsx': 0, '.ts': 1, '.jsx': 2, '.js': 3, '.c': 4}.get(
                    Path(r['source']).suffix, 5), r['source']))
            comparison['reference'] = reference['source']
            comparison['dependency_deltas'] = []
            base = {m['identity']: m for m in reference['modules']}
            for row in good:
                if row is reference:
                    continue
                candidate = {m['identity']: m for m in row['modules']}
                deltas = []
                for identity in sorted(set(base) | set(candidate)):
                    left = base.get(identity, {})
                    right = candidate.get(identity, {})
                    difference = right.get('body_bytes', 0) - left.get('body_bytes', 0)
                    if difference or left.get('functions') != right.get('functions'):
                        deltas.append({'module': identity, 'body_byte_delta': difference,
                                       'functions_added': list((Counter(right.get('functions', {})) -
                                                                Counter(left.get('functions', {}))).elements()),
                                       'functions_removed': list((Counter(left.get('functions', {})) -
                                                                  Counter(right.get('functions', {}))).elements()),
                                       'needed_for_semantics': 'requires-review'})
                        cause = causes[identity]
                        cause['groups'].add(group)
                        cause['added_body_bytes'] += max(0, difference)
                        cause['removed_body_bytes'] += max(0, -difference)
                comparison['dependency_deltas'].append({
                    'source': row['source'], 'modules': deltas,
                    'non_function_byte_delta': row['non_function_bytes'] - reference['non_function_bytes'],
                    'imports': row['imports'],
                    'unattributed_difference': row['sha256'] != reference['sha256'] and not deltas})
        summary['comparisons'].append(comparison)
    for identity, cause in causes.items():
        summary['causes'].append({'module': identity, 'groups': len(cause['groups']),
                                 'added_body_bytes': cause['added_body_bytes'],
                                 'removed_body_bytes': cause['removed_body_bytes'],
                                 'needed_for_semantics': 'requires-review'})
    summary['causes'].sort(key=lambda c: c['added_body_bytes'], reverse=True)
    summary['errors'] = [r for r in rows if r['status'] != 'measured']
    return summary


def verification_failures(summary, revision, required):
    return [item['group'] for item in summary['comparisons']
            if not item['verified'] or any(
                row['revision'] != revision for row in item['images'])
            or (item['group'] in required and not item.get('byte_identical'))]


def seal_group(rows, group, started, ending, out):
    """A later edit must invalidate its active group, never earlier sealed groups."""
    stable = started['id'] == ending['id']
    for source, row in rows.items():
        if row['group'] == group:
            if not stable:
                row['status'] = 'revision-changed-retry'
            atomic_json(out / 'rows' / (digest(source.encode())[:20] + '.json'), row)
    return stable



def write_report(out, summary):
    comparable = [row for row in summary['comparisons'] if row['comparable']]
    exact = sum(row['byte_identical'] for row in comparable)
    lines = ['# Example image comparison', '',
             f"Recorded {summary['recorded']} of {summary['variants']} variants in "
             f"{summary['groups']} groups.", '',
             f"Complete comparable groups: {len(comparable)}. Byte-identical: {exact}. "
             f"Different images: {len(comparable) - exact}.", '',
             'This report checks compilation, the independent image reader, byte equality and '
             'dependency graphs. Images are compared without their tables of source lines, which '
             'differ by nature. It does not establish app behavior or that differently written '
             'sources have the same meaning. SDK/compiler/binary identities are in revision-*.json; '
             'each result names its revision. Groups with mixed revisions are not compared.', '',
             '## Dependency differences', '',
             'Positive function-body byte differences relative to the selected reference, summed '
             'across measured variants. These are measured dependency differences, not proof '
             'that each dependency is unnecessary. Other image bytes remain separately recorded.', '',
             '| Module | Groups | Added body bytes | Removed body bytes | Needed? | Follow-up |',
             '|---|---:|---:|---:|---|---|']
    for cause in summary['causes']:
        identity = cause['module']
        owner = ('Lua/runtime-removal' if '/lua/' in identity else
                 'Python-size/runtime-removal' if '/python' in identity else
                 'WASM-4 provider' if '/wasm4/' in identity else
                 'Shared UI' if '/react/' in identity else 'Owning module/shared compiler')
        lines.append(f"| {identity} | {cause['groups']} | {cause['added_body_bytes']} | "
                     f"{cause['removed_body_bytes']} | Review | {owner} |")
    lines.extend(['', '## Every example', '',
                  'Contributors name the two largest module-body differences for each variant '
                  'against its TSX/TS/JSX/JS/C reference. Other image bytes include all remaining '
                  'tables, descriptors, names and locations; they are not attributed to one cause. '
                  'A measured contributor still requires review before calling it unnecessary.', '',
                  '| Example | Variant bytes or error | Comparison | Measured contributors |',
                  '|---|---|---|---|'])
    for group in summary['comparisons']:
        variants = '; '.join(Path(row['source']).name + ': ' +
                             (str(row['bytes']) if row['status'] == 'measured' else row['status'])
                             for row in group['images'])
        result = ('identical' if group.get('byte_identical') else
                  f"different ({group['size_ratio']:.2f}x largest/smallest)" if group['comparable']
                  else 'single entry; build verified' if group['verified']
                  else 'not yet comparable')
        contributors = []
        for variant in group.get('dependency_deltas', []):
            if variant['source'] == group['reference']:
                continue
            largest = sorted(variant['modules'], key=lambda m: -abs(m['body_byte_delta']))[:2]
            details = [f"{module['body_byte_delta']:+d} B " +
                       module['module'].removeprefix('package://ziran/') for module in largest]
            if variant['non_function_byte_delta']:
                details.append(f"{variant['non_function_byte_delta']:+d} B other image bytes")
            if not details and variant['unattributed_difference']:
                details.append('different bytes; same summarized body sizes')
            if details:
                contributors.append(Path(variant['source']).name + ': ' + ', '.join(details))
        lines.append(f"| {group['group']} | {variants or 'pending'} | {result} | "
                     + '; '.join(contributors) + ' |')
    lines.extend(['', '## Unverified builds and reader errors', '',
                  '`dependency-unprepared` means the selected package cache lacks a locked '
                  'source package. It is an unmet build prerequisite, not evidence of a '
                  'missing dependency declaration or a compiler defect.', ''])
    for row in summary['errors']:
        lines.extend([f"### {row['source']}", '', row['status'], '', '```text',
                      row.get('diagnostic', '')[-2000:], '```', ''])
    lines.extend(['## Source differences requiring review', '',
                  '- Sum: TS/JS use a signal; other variants use locals. This explains different '
                  'lowering inputs, but unused reactivity may still be removable by proof.',
                  '- Counter: TSX includes application metadata and exported component behavior; '
                  'Lua uses React state and conversion wrappers, while C uses native bindings. '
                  'Separate observable differences from avoidable implementation overhead.',
                  '- Generated library entries have language-specific assertions and adapters. '
                  'The successful message alone does not prove identical failure behavior.', '',
                  'Full errors, imports, operations, function names and module body sizes are in '
                  'rows/*.json and summary.json. No unexplained gap is marked necessary.', ''])
    (out / 'report.md').write_text('\n'.join(lines))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--cache-home', type=Path,
                        help='Use an existing installed package cache instead of an isolated cache')
    parser.add_argument('--select', default='*')
    parser.add_argument('--seconds', type=float, default=55)
    parser.add_argument('--timeout', type=float, default=40)
    parser.add_argument('--retry-errors', action='store_true')
    parser.add_argument('--refresh', action='store_true',
                        help='Re-measure complete groups from an earlier SDK/compiler revision')
    parser.add_argument('--check', action='store_true',
                        help='Fail incomplete, stale, erroneous or explicitly unequal results')
    parser.add_argument('--require-equal', action='append', default=['examples/hello-world'])
    args = parser.parse_args()
    root, out = args.root.resolve(), args.out.resolve()
    if out == root or root in out.parents:
        parser.error('--out must be outside the read-only SDK')
    out.mkdir(parents=True, exist_ok=True)
    for name in ('rows', 'cache', 'tmp'):
        (out / name).mkdir(exist_ok=True)
    cache = args.cache_home.resolve() if args.cache_home else out / 'cache'
    env = dict(os.environ, ZIRAN_ROOT=str(root), ZIRAN_CACHE=str(cache),
               XDG_CACHE_HOME=str(cache), TMPDIR=str(out / 'tmp'),
               ZIRAN_BUILD_JOBS='1', MAKEFLAGS='-j1')
    groups = {k: v for k, v in discover(root).items() if fnmatch.fnmatch(k, args.select)}
    priority = ['hello-world', 'sum', 'greetings', 'lua-total', 'counter', 'css',
                'accessibility', 'desktop', 'terminal', 'wasm4']
    rank = {'examples/' + name: index for index, name in enumerate(priority)}
    groups = dict(sorted(groups.items(), key=lambda item: (rank.get(item[0], 100), item[0])))
    if not groups:
        parser.error('No examples matched --select')
    revision = snapshot(root)
    atomic_json(out / ('revision-' + revision['id'] + '.json'), revision)
    atomic_json(out / 'inventory.json', groups)
    rows = {r['source']: r for path in (out / 'rows').glob('*.json')
            for r in [json.loads(path.read_text())]}
    started = time.monotonic()
    for group, sources in groups.items():
        previous_group = [rows.get(source) for source in sources]
        if (not args.refresh and all(previous_group) and
                all(row.get('audit_schema') == AUDIT_SCHEMA for row in previous_group) and
                len({row['revision'] for row in previous_group}) == 1 and
                all(row['status'] not in {'revision-changed-retry', 'revision-unsealed'} and
                    (row['status'] == 'measured' or not args.retry_errors) and
                    row['source_sha256'] == digest((root / row['source']).read_bytes())
                    for row in previous_group)):
            continue
        measured = []
        for source in sources:
            previous = rows.get(source)
            source_hash = digest((root / source).read_bytes())
            if (previous and previous.get('audit_schema') == AUDIT_SCHEMA and
                    previous['revision'] == revision['id'] and
                    previous['source_sha256'] == source_hash and
                    previous['status'] not in {'revision-changed-retry', 'revision-unsealed'} and
                    (previous['status'] == 'measured' or not args.retry_errors)):
                continue
            if time.monotonic() - started >= args.seconds:
                break
            row = measure(root, out, env, group, source, revision, args.timeout)
            rows[source] = row
            measured.append(source)
            print(f"{row['status']} {source}: {row.get('bytes', '-')} bytes "
                  f"({row['seconds']}s)", flush=True)
        if measured:
            ending = snapshot(root)
            if not seal_group(rows, group, revision, ending, out):
                print(f'SDK/compiler changed during {group}; this group requires a rerun.', flush=True)
            revision = ending
            atomic_json(out / ('revision-' + revision['id'] + '.json'), revision)
        if time.monotonic() - started >= args.seconds:
            break
    ending = snapshot(root)
    selected_sources = {source for sources in groups.values() for source in sources}
    selected_rows = [r for r in rows.values() if r['source'] in selected_sources]
    summary = summarize(groups, selected_rows, revision['id'])
    atomic_json(out / 'summary.json', summary)
    write_report(out, summary)
    print(json.dumps({k: summary[k] for k in ('groups', 'variants', 'recorded', 'statuses')}), flush=True)
    print('This is an image audit; behavior and whether differences are necessary need separate checks.', flush=True)
    if args.check:
        failures = verification_failures(summary, ending['id'], args.require_equal)
        if failures:
            raise SystemExit('Unverified or unequal groups: ' + ', '.join(failures))


if __name__ == '__main__':
    main()
