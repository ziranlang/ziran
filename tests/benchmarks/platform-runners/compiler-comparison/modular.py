"""Compare language selections to a complete portable compiler on the same checkout."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile

import frontend_links
import paired
from compare import HOST, READER, ROOT, timed

COMPILER = ROOT / 'src/compiler'
RUNNER = ROOT / 'build/ziran-run'
sys.path[:0] = [str(COMPILER / 'tools'), str(ROOT / 'tests/compiler'),
                str(ROOT / 'spec/zx-spec/tests')]
import bootstrap
import library_records
import canonical
import languages

PROGRAMS = languages.PROGRAMS


def revision(repo):
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=repo, text=True).strip()
    return dict(head=git('rev-parse', 'HEAD'), dirty=bool(git('status', '--porcelain',
                '--ignore-submodules=dirty', '--untracked-files=no')))


def selection(names):
    actual = bootstrap.select(names)
    expected = set(names).union(*(languages.NEEDS[name] for name in names))
    if actual != expected:
        raise RuntimeError(f'bootstrap dependencies {actual} differ from expected {expected}')
    sources = bootstrap.sources(actual)
    included = {Path(p).parts[3] for p in sources if p.startswith('src/compiler/frontends/')}
    if included != expected:
        raise RuntimeError(f'frontend sources {included} differ from expected {expected}')
    # A direct tree producer can require checking without the TypeScript parser.
    trees = tuple('src/compiler/' + path for path in bootstrap.TREES)
    tree_units = [path for path in sources if path.startswith(trees)]
    if expected - {'c99', 'lua'}:
        missing = [prefix for prefix in trees if not any(p.startswith(prefix) for p in tree_units)]
        if missing:
            raise RuntimeError(f'missing tree pipeline units {missing}')
    elif tree_units:
        raise RuntimeError('unexpected tree checker or lowering dependency')
    return actual, sources


def sizes(path, env):
    # Validate before walking the two wire tables. Skip function bodies by length
    # so we never materialize millions of instruction objects or a JSON graph.
    timed([READER, path], env)
    r = canonical.Reader(path.read_bytes())
    _, version, size, _ = r.words(4)
    start = r.at
    for _ in range(r.word()):
        r.text()
    text = r.at - start
    for _ in range(r.word()):
        r.blob()
    for _ in range(r.word()):
        r.words(r.word() + 2)
    if version == 2:
        r.vector(lambda: canonical.Image.descriptor(r))
    r.words(4 * r.word())
    r.vector(lambda: canonical.Image.module(r))
    start = r.at
    for _ in range(r.word()):
        length = r.word()
        r.at += length
    return dict(bytes=size, text_bytes=text, code_bytes=r.at - start, sha256=bootstrap.digest(path))


def build(work, label, sources, enabled, env):
    bootstrap.prepare_libraries(enabled)
    path = work / f'{label}.zx'
    timed([HOST, 'build', *sources, *bootstrap.portable_options(enabled),
           '--target', 'zx', '-o', path], env)
    info = sizes(path, env)
    info.update(languages=sorted(enabled), files=len(sources))
    print(label, info, flush=True)
    return path, info


def reject(work, compiler, enabled, env):
    omitted = sorted(PROGRAMS.keys() - enabled)
    for name in omitted:
        file, _, title = PROGRAMS[name]
        dest = work / 'rejected.zx'
        result = subprocess.run([HOST, 'run', compiler, '--', 'build', work / file,
                                 '--target', 'zx', '-o', dest], cwd=ROOT, env=env,
                                capture_output=True, text=True, timeout=300)
        if (result.returncode <= 0 or dest.exists() or
                f'this compiler has no {title} support' not in result.stderr):
            raise RuntimeError(f'{compiler.name} failed exclusion of {title}: {result.stderr[-500:]}')
    return omitted


def cases(work, enabled, env):
    if 'c99' in enabled:
        yield next(paired.additional_inputs(work))
        yield next(paired.inputs(work))
    for name in sorted(enabled):
        yield name, work / PROGRAMS[name][0], b'hi 2\n'
    for name, ext in [('typescript', 'ts'), ('java', 'java'), ('lua', 'lua')]:
        if name in enabled:
            yield 'example-' + name, ROOT / f'examples/hello-world/main.{ext}', b'Hello World\n'
    if 'typescript' in enabled:
        library = work / 'answer.c'
        library.write_text('#include <ziran_value.h>\nstatic void zx_module_init(void) {\n'
                           '  zxv_export("answer", zxv_number(42));\n}\n')
        timed([HOST, 'build', library, '-o', work / 'answer.zx'], env)
        for ext in (['zx', 'c'] if 'c99' in enabled else ['zx']):
            source = work / f'import-{ext}.ts'
            source.write_text(f'import {{ answer }} from "./answer.{ext}";\nconsole.log(answer);\n')
            yield source.stem, source, b'42\n'


def compare(work, case, images, rounds, env):
    label, source, expected = case
    dest = work / 'app.zx'
    args = ['build', source, '--target', 'zx', '-o', dest]
    dest.unlink(missing_ok=True)
    timed([HOST, *args], env)
    timed([READER, dest], env)
    reference = dest.read_bytes()
    if timed([HOST, 'run', dest], env)[1] != expected:
        raise RuntimeError(f'{label}: unexpected program output')
    samples = {key: [] for key in images}
    for i in range(rounds):
        for key in paired.round_order(images, i):
            dest.unlink()
            row, _ = timed([HOST, 'run', images[key], '--', *args], env)
            if dest.read_bytes() != reference:
                raise RuntimeError(f'{label}: {key} output differs from native in round {i+1}')
            samples[key].append(row['ms'])
    selected, complete = map(median, (samples['guest'], samples['reference-guest']))
    share = selected / complete
    print(f'{label:20} {selected:9.3f} {complete:9.3f} {share:7.1%} identical', flush=True)
    return dict(source=bootstrap.digest(source), image=hashlib.sha256(reference).hexdigest(),
                selected_ms=selected, complete_ms=complete, share=share, samples_ms=samples)


def profile(work, name, env):
    source = work / PROGRAMS[name][0]
    # The short language-selection probes can fold to a literal print.
    if name == 'pascalscript':
        source = COMPILER / 'frontends/pascalscript/tests/pointers.ps'
    elif name in ('typescript', 'python'):
        text = {'typescript': library_records.groups_for({'typescript'})['javascript'][0]['console.ts'],
                'python': 'print(bytearray([2, 3]))'}
        source = work / ('profile' + source.suffix)
        source.write_text(text[name] + '\n')
    dest = work / 'native.zx'
    rows = {'source': [], 'records': []}
    reference = None
    clean = dict(env, ZIRAN_COMPILER_PROFILE='1')
    for key in ('ZIRAN_PRELINK_READ', 'ZIRAN_PRELINK_WRITE'):
        clean.pop(key, None)

    def sample(mode):
        nonlocal reference
        options = clean.copy()
        if mode == 'records':
            options['ZIRAN_PRELINK_READ'] = str(library_records.DEFAULT)
        dest.unlink(missing_ok=True)
        proc = subprocess.run([HOST, 'build', source, '--target', 'zx', '-o', dest],
                              cwd=ROOT, env=options,
                              capture_output=True, check=True)
        report, = [json.loads(line) for line in proc.stderr.splitlines()
                   if line.startswith(b'{"compiler_profile":')]
        records = report['records']
        elapsed = report['elapsed_ns']
        if report['incomplete'] or sum(r['self_ns'] for r in records) + report['unscoped_ns'] != elapsed:
            raise RuntimeError(f'{name}: incomplete native profile')
        library = sum(r['self_ns'] for r in records if r['module'].endswith('.c')
                      and Path(r['module']).resolve() != source)
        parsed = sum(r['count'] for r in records if r['phase'] == 'c99.modules.parsed')
        restored = sum(r['count'] for r in records if r['phase'] == 'library.records.read')
        if mode == 'records' and name != 'c99' and (parsed or not restored):
            raise RuntimeError(f'{name}: replay parsed {parsed} C modules and read {restored} records')
        image = bootstrap.digest(dest)
        if reference is None:
            reference = image
        if image != reference:
            raise RuntimeError(f'{name}: {mode} profile output differs from native')
        rows[mode].append(dict(build_ns=elapsed, library_ns=library, parsed=parsed, restored=restored))

    for i in range(11):
        for mode in (('records', 'source') if i % 2 else ('source', 'records')):
            sample(mode)
    results = {}
    for mode, samples in rows.items():
        summary = {key: median(row[key] for row in samples) for key in samples[0]}
        summary['share'] = summary['library_ns'] / summary['build_ns']
        print(f"{name:13} {mode:7} {summary['build_ns']/1e6:9.3f} {summary['library_ns']/1e6:9.3f} "
              f"{summary['share']:7.1%} {summary['parsed']:5} {summary['restored']:5}", flush=True)
        results[mode] = dict(summary, samples=samples)
    baseline = results['source']['library_ns']
    return dict(results['source'], source=bootstrap.digest(source), image=reference, replay=results['records'],
                library_ratio=results['records']['library_ns'] / baseline if baseline else None)


def cold_launch(work, compiler, case, env):
    """Trace one separate Linux launch. Provider time is the build subprocess only."""
    label, source, _ = case
    cache = Path(tempfile.mkdtemp(dir=work, prefix=compiler.stem + '-cold-'))
    dest = work / 'first.zx'
    dest.unlink(missing_ok=True)
    trace = work / (cache.name + '-exec')
    timed(['strace', '-ff', '-ttt', '-s', '256', '-e', 'trace=execve,exit_group',
           '-o', trace, HOST, 'run', compiler, '--', 'build', source, '--target', 'zx',
           '-o', dest], dict(env, XDG_CACHE_HOME=str(cache)))
    start = runner = end = None
    providers = 0.0
    for log in work.glob(trace.name + '.*'):
        with log.open() as stream:
            events = [(float(line.split()[0]), line) for line in stream
                      if ('execve(' in line and line.rstrip().endswith('= 0'))
                      or 'exit_group(' in line]
        for stamp, line in events:
            if f'execve("{HOST}"' in line:
                start = stamp
            if f'execve("{RUNNER}"' in line:
                runner, end = stamp, events[-1][0]
            if 'compiler-cache.py"' in line and '"--providers"' in line:
                providers += events[-1][0] - stamp
    if None in (start, runner, end) or not start + providers <= runner < end:
        raise RuntimeError('cannot identify launcher, provider build and runner in trace')
    row = dict(case=label, launcher_ms=(runner-start-providers)*1000,
               provider_build_ms=providers*1000, runner_ms=(end-runner)*1000,
               total_ms=(end-start)*1000, image=bootstrap.digest(dest))
    print('empty cache (traced)', compiler.stem, row, flush=True)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--languages', action='append', help='comma-separated set, repeat for more sets')
    parser.add_argument('--rounds', type=int, default=11)
    parser.add_argument('--profile', action='store_true', help='also profile native library work')
    parser.add_argument('--cold', action='store_true', help='trace a separate empty-cache launch per pair')
    args = parser.parse_args()
    if args.rounds < 1 or args.output.exists():
        parser.error('use positive rounds and a new output path')
    cpu = min(os.sched_getaffinity(0))
    os.sched_setaffinity(0, {cpu})
    groups = args.languages or list(languages.PROGRAMS)
    if len(groups) != len(set(groups)):
        parser.error('duplicate selection')
    if set(bootstrap.LANGUAGES) != languages.PROGRAMS.keys():
        parser.error('update language test coverage for the current bootstrap')
    complete, sources = selection(list(languages.PROGRAMS))
    choices = {group: selection(group.split(',')) for group in groups}
    inputs = sorted(set(sources).union(*(paths for _, paths in choices.values())))
    links = frontend_links.inventory()
    print(frontend_links.check(links), 'shared references')
    tools = [Path(p) for p in (bootstrap.__file__, library_records.__file__, languages.__file__, paired.__file__,
                               frontend_links.__file__, frontend_links.BASELINE, __file__,
                               Path(__file__).with_name('compare.py'), HOST, RUNNER, READER)]
    initial = bootstrap.input_digests(inputs)
    hashes = {str(path.relative_to(ROOT)): bootstrap.digest(path) for path in tools}
    data = dict(cpu=cpu, sdk=revision(ROOT), compiler=revision(COMPILER), load=os.getloadavg(),
                inputs_sha256=hashlib.sha256(json.dumps(initial, sort_keys=True).encode()).hexdigest(),
                host=bootstrap.digest(HOST), runner=bootstrap.digest(RUNNER), rounds=args.rounds, sets={})
    print(data, flush=True)
    data.update(frontend_links=links, tools=hashes)
    with tempfile.TemporaryDirectory(prefix='modular-') as folder:
        work = Path(folder)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_COMPILER_PROFILE='0',
                   XDG_CACHE_HOME=folder, MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1')
        for file, text, _ in PROGRAMS.values():
            (work / file).write_text(text)
        full, data['complete'] = build(work, 'complete', sources, complete, env)
        data['complete']['rejected'] = reject(work, full, complete, env)
        for group, (enabled, paths) in choices.items():
            selected, info = build(work, group, paths, enabled, env)
            info['size_share'] = info['bytes'] / data['complete']['bytes']
            info['rejected'] = reject(work, selected, enabled, env)
            print(f"size share {info['size_share']:.1%}, rejected {', '.join(info['rejected'])}")
            images = {'guest': selected, 'reference-guest': full}
            workloads = list(cases(work, enabled, env))
            if args.cold:
                info['cold'] = {key: cold_launch(work, image, workloads[0], env)
                                for key, image in images.items()}
            print('case                 selected_ms complete_ms share')
            info['cases'] = {case[0]: compare(work, case, images, args.rounds, env)
                             for case in workloads}
            for row in info.get('cold', {}).values():
                if row['image'] != info['cases'][row['case']]['image']:
                    raise RuntimeError('cold output differs from native')
            data['sets'][group] = info
        if args.profile:
            library_records.ensure(PROGRAMS)
            for group, spec in library_records.groups_for(PROGRAMS).items():
                for filename in [group + '.json', *library_records.record_names(spec[1])]:
                    path = library_records.DEFAULT / filename
                    hashes[str(path.relative_to(ROOT))] = bootstrap.digest(path)
            print('native        mode     build_ms library_ms   share parsed  read')
            data['profiles'] = {name: profile(work, name, env) for name in PROGRAMS}
        bootstrap.check_inputs(inputs, initial)
        for path, expected in hashes.items():
            if bootstrap.digest(ROOT / path) != expected:
                raise RuntimeError(f'{path} changed during measurement')
        if links != frontend_links.inventory():
            raise RuntimeError('shared frontend references changed during measurement')
    data['load_end'] = os.getloadavg()
    with args.output.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main()
