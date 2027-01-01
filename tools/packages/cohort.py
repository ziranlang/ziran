#!/usr/bin/env python3
'''Workspace orchestrator for the Ziran ZX package cohort.

The cohort is the set of independent SDK module repositories checked out
under modules/ and pinned by this core's gitlinks.  This tool enumerates
that set, renders each module repository's candidate workflow from the one
reusable template (tools/packages/workflow/package.yml), checks the rendered
workflows against the local trees and the Gitea registrations, builds the
whole cohort sequentially with the current core, and publishes the pinned
cohort.

Publishing is a root decision: the pinned gitlink cohort of ziran/ziran is
the package publisher.  `cohort publish` validates that every root HEAD
gitlink matches a clean checked-out module commit and that every staged
manifest and its dependency closure agree with the cohort and the core
toolchain, publishes every module as an immutable build of its version
(<module commit>+<toolchain commit>, so a new core publishes new builds
without new module commits), uploads and byte-verifies every immutable
artifact before writing one atomic latest generation for the cohort, and
never replaces published bytes: the same build (commit and toolchain) must
stage byte-identically, and a disagreement names the exact differing keys.
Module repositories stage and test candidates only and never publish.
'''

import argparse
import base64
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request

TOOLS = os.path.dirname(os.path.abspath(__file__))
CORE = os.path.dirname(os.path.dirname(TOOLS))
TEMPLATE = os.path.join(TOOLS, 'workflow', 'package.yml')
MODULES = os.path.join(CORE, 'modules')
DEFAULT_REGISTRY = 'https://git.waozi.xyz'
WORKFLOW_PATH = '.gitea/workflows/package.yml'

sys.dont_write_bytecode = True
sys.path.insert(0, TOOLS)

import manifest as pkg_manifest  # noqa: E402
import registry as pkg_registry  # noqa: E402
import zxpm as zxpm_module  # noqa: E402

CORE_REPOSITORY = zxpm_module.CORE_REPOSITORY


class CohortError(Exception):
    '''A cohort request that cannot be served from the current workspace.'''


def read_gitmodules():
    '''Map every .gitmodules path to its repository slug (owner/name).'''
    mapping = {}
    path = os.path.join(CORE, '.gitmodules')
    if not os.path.isfile(path):
        return mapping
    current = None
    with open(path, 'r', encoding='utf-8') as handle:
        for raw in handle:
            line = raw.strip()
            if line.startswith('[submodule'):
                current = None
            elif '=' not in line:
                continue
            elif line.startswith('path'):
                current = line.split('=', 1)[1].strip()
            elif line.startswith('url') and current:
                url = line.split('=', 1)[1].strip()
                repository = urllib.parse.urlsplit(url).path.strip('/')
                mapping[current] = repository.removesuffix('.git')
    return mapping


def load_package_name(directory):
    '''The package name declared by one module checkout.'''
    path = os.path.join(directory, 'zx-package.json')
    try:
        with open(path, 'r', encoding='utf-8') as handle:
            package = json.load(handle)
    except (OSError, ValueError) as error:
        raise CohortError('%s is not readable JSON: %s' % (path, error))
    if not isinstance(package, dict) or not isinstance(package.get('name'), str):
        raise CohortError('%s does not declare a package name' % path)
    return package['name']


def cohort_modules():
    '''Sorted (directory, slug, name) rows plus gitlinks without checkouts.

    The directory is the checkout name under modules/ (mesh, crypto, oqs);
    it is also the MODULE_DIR value of the module workflow. The slug is the
    repository path from .gitmodules (for example ziran/mesh).
    '''
    mapping = read_gitmodules()
    rows = []
    missing = []
    for path in sorted(mapping):
        if not path.startswith('modules/'):
            continue
        directory = os.path.join(CORE, path)
        if not os.path.isfile(os.path.join(directory, 'zx-package.json')):
            missing.append(path)
            continue
        rows.append((os.path.basename(path), mapping[path], load_package_name(directory)))
    return rows, missing


def module_commit(directory):
    '''The full commit of one checkout.'''
    result = subprocess.run(
        ['git', '-C', directory, 'rev-parse', 'HEAD'],
        capture_output=True, text=True,
    )
    if result.returncode != 0 or not result.stdout.strip():
        raise CohortError('git rev-parse failed in %s: %s' % (directory, result.stderr.strip()))
    return result.stdout.strip()


def render_module_workflow(directory):
    '''Render the candidate workflow for a module checkout.'''
    with open(TEMPLATE, 'r', encoding='utf-8') as handle:
        template = handle.read()
    pattern = re.compile(r'^(?P<indent>[ \t]*)MODULE_DIR:[ \t]*\S+[ \t]*$', re.MULTILINE)
    rendered, count = pattern.subn(
        lambda match: match.group('indent') + 'MODULE_DIR: ' + directory,
        template,
    )
    if count != 1:
        raise CohortError('%s must set MODULE_DIR exactly once, found %d' % (TEMPLATE, count))
    if directory in ('mesh', 'oqs'):
        build_step = '      - name: Build every public entry image (staged candidate)\n'
        if rendered.count(build_step) != 1:
            raise CohortError('%s must have exactly one candidate build step' % TEMPLATE)
        prepare = (
            '      - name: Prepare pinned portable liboqs source\n'
            '        run: sh modules/oqs/prepare.sh\n'
            '        working-directory: tao\n\n'
        )
        rendered = rendered.replace(build_step, prepare + build_step)
    return rendered


def warn_missing(missing):
    for path in missing:
        print('warning: %s is pinned in .gitmodules but not checked out' % path, file=sys.stderr)


def gitlink_commit(root_commit, path):
    '''The commit the pinned root tree records for one module path, or None.'''
    result = subprocess.run(
        ['git', '-C', CORE, 'ls-tree', root_commit, '--', path],
        capture_output=True, text=True,
    )
    if result.returncode != 0:
        raise CohortError('git ls-tree failed for %s: %s' % (path, result.stderr.strip()))
    line = result.stdout.strip()
    if not line:
        return None
    fields = line.split('\t', 1)[0].split()
    if len(fields) < 3 or fields[0] != '160000' or fields[1] != 'commit':
        raise CohortError('%s is not a gitlink in Ziran %s' % (path, root_commit))
    return fields[2]


def command_modules(options):
    rows, missing = cohort_modules()
    warn_missing(missing)
    if options.json:
        print(json.dumps(
            [{'dir': directory, 'slug': slug, 'name': name} for directory, slug, name in rows],
            indent=2,
        ))
    else:
        for directory, slug, name in rows:
            print('%s\t%s\t%s' % (directory, slug, name))
    return 0


def command_render(options):
    rows, missing = cohort_modules()
    warn_missing(missing)
    problems = 0
    for directory, slug, _name in rows:
        rendered = render_module_workflow(directory)
        target = os.path.join(MODULES, directory, WORKFLOW_PATH)
        if options.check:
            try:
                with open(target, 'r', encoding='utf-8') as handle:
                    existing = handle.read()
            except (OSError, ValueError):
                print('%-12s %-20s missing (%s)' % (directory, slug, WORKFLOW_PATH))
                problems += 1
                continue
            if existing == rendered:
                print('%-12s %-20s match' % (directory, slug))
            else:
                print('%-12s %-20s differs from the current template render' % (directory, slug))
                problems += 1
        else:
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with open(target, 'w', encoding='utf-8') as handle:
                handle.write(rendered)
            print('%-12s %-20s wrote %s' % (directory, slug, os.path.relpath(target, CORE)))
    return 1 if problems else 0


def registry_token(registry_url):
    '''The credential for the default registry host, or None for public reads.'''
    try:
        return pkg_registry.Registry(registry_url).token
    except pkg_registry.RegistryError as error:
        raise CohortError(str(error))


def registered_workflow(registry_url, repo, token):
    '''(status, text) of the workflow registered on the master branch.

    Status 404 means the file is not registered.  A non-404 status is an
    API problem; status 200 with content that cannot be decoded is an
    unreadable registration.  The token is only ever sent as a header.
    '''
    owner, _, name = repo.partition('/')
    path = '/api/v1/repos/%s/%s/contents/%s?ref=master' % (
        urllib.parse.quote(owner, safe=''),
        urllib.parse.quote(name, safe=''),
        urllib.parse.quote(WORKFLOW_PATH, safe='/'),
    )
    request = urllib.request.Request(
        registry_url.rstrip('/') + path, method='GET',
        headers={'User-Agent': pkg_registry.USER_AGENT, 'Accept': 'application/json'},
    )
    if token:
        request.add_header('Authorization', 'token ' + token)
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            body = json.load(response)
    except urllib.error.HTTPError as error:
        return error.code, None
    except (urllib.error.URLError, ValueError) as error:
        raise CohortError('registry request failed for %s: %s' % (repo, error))
    if not isinstance(body, dict) or body.get('encoding') != 'base64':
        return 200, None
    return 200, base64.b64decode(body.get('content') or '').decode('utf-8', 'replace')


def command_check(options):
    rows, missing = cohort_modules()
    warn_missing(missing)
    token = registry_token(options.registry)
    checks = []
    core_text = None
    try:
        with open(os.path.join(CORE, WORKFLOW_PATH), 'r', encoding='utf-8') as handle:
            core_text = handle.read()
    except (OSError, ValueError):
        pass
    checks.append(('.', CORE_REPOSITORY, 'match' if core_text is not None else 'missing', core_text))
    for directory, slug, _name in rows:
        expected = render_module_workflow(directory)
        state = 'missing'
        try:
            with open(os.path.join(MODULES, directory, WORKFLOW_PATH), 'r', encoding='utf-8') as handle:
                existing = handle.read()
        except (OSError, ValueError):
            pass
        else:
            state = 'match' if existing == expected else 'differs'
        checks.append((directory, slug, state, expected))

    problems = 0
    registered = 0
    for directory, slug, local_state, expected in checks:
        if local_state != 'match':
            remote_state = 'skipped (local ' + local_state + ')'
            problems += 1
        else:
            status, content = registered_workflow(options.registry, slug, token)
            if status == 404:
                remote_state = 'not registered'
                problems += 1
            elif status != 200:
                remote_state = 'api status %d' % status
                problems += 1
            elif content is None:
                remote_state = 'unreadable registration'
                problems += 1
            elif content == expected:
                remote_state = 'registered, matches'
                registered += 1
            else:
                remote_state = 'registered, differs'
                problems += 1
        print('%-12s %-20s local=%-8s remote=%s' % (directory, slug, local_state, remote_state))
    print()
    print('%d checked, %d registered, %d problems' % (len(checks), registered, problems))
    print('note: a workflow becomes live only after its repository push, while a')
    print('runner with the build-primary label is available')
    return 1 if problems else 0


def build_module(row, staging, registry, compiler_inputs):
    '''Stage one module and return its exit code and combined output.'''
    directory, _slug, _name = row
    command = [
        sys.executable, os.path.join(TOOLS, 'zxpm.py'), 'build',
        '--root', os.path.join(MODULES, directory),
        '--out', os.path.join(staging, directory),
        '--compiler-inputs', compiler_inputs,
    ]
    if registry:
        command += ['--registry', registry]
    result = subprocess.run(command, cwd=CORE, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    return result.returncode, result.stdout


def command_build(options):
    rows, missing = cohort_modules()
    warn_missing(missing)
    if options.only:
        wanted = set(options.only)
        rows = [row for row in rows if row[0] in wanted]
        unknown = sorted(wanted - {row[0] for row in rows})
        if unknown:
            raise CohortError('no checked-out module directory: %s' % ', '.join(unknown))
    if options.jobs < 1:
        raise CohortError('--jobs must be at least 1')
    root_commit = module_commit(CORE)
    staging = cohort_staging_root()
    if staged_commit(staging) != root_commit:
        shutil.rmtree(staging, ignore_errors=True)
        os.makedirs(staging)
        with open(os.path.join(staging, 'from'), 'w', encoding='ascii') as note:
            note.write(root_commit)
    if options.jobs > 1:
        # Every module build starts the ./ziran launcher, which rebuilds the
        # shared compiler when it is out of date. Bring it up to date once here
        # so the concurrent builds only read it.
        build_dir = os.environ.get('BUILD_DIR') or 'build'
        subprocess.run(['make', '-sr', '-C', CORE, os.path.join(build_dir, 'ziran-compile')],
                       check=True)
    results = []
    # Listing the compiler's sources took most of the time of a package, twice each. The
    # list is the same for all of them; each build still checks the files on it for changes.
    with (tempfile.NamedTemporaryFile('w', suffix='.json') as inputs,
          concurrent.futures.ThreadPoolExecutor(max_workers=options.jobs) as pool):
        json.dump(sorted(zxpm_module.compiler_inputs(CORE)), inputs)
        inputs.flush()
        futures = [pool.submit(build_module, row, staging, options.registry, inputs.name)
                   for row in rows]
        # Print each module's output in cohort order as soon as it is ready.
        for (directory, slug, _name), future in zip(rows, futures):
            code, output = future.result()
            print('== building modules/%s (%s)' % (directory, slug))
            print(output, end='', flush=True)
            results.append((directory, slug, code))
    print()
    print('%-12s %-24s %-14s %s' % ('module', 'slug', 'commit', 'result'))
    ok = 0
    for directory, slug, code in results:
        try:
            commit = module_commit(os.path.join(MODULES, directory))[:12]
        except CohortError:
            commit = 'unknown'
        state = 'ok' if code == 0 else 'FAILED (exit %d)' % code
        if code == 0:
            ok += 1
        print('%-12s %-24s %-14s %s' % (directory, slug, commit, state))
    for path in missing:
        print('%-12s %-24s %-14s %s' % (os.path.basename(path), '', '', 'missing checkout'))
    print()
    print('%d built, %d failed, %d missing checkouts' % (ok, len(results) - ok, len(missing)))
    print('staged builds only; nothing was published')
    return 1 if ok != len(results) or missing else 0


def command_provenance(options):
    rows, missing = cohort_modules()
    warn_missing(missing)
    core_commit = module_commit(CORE)
    lines = []
    if options.markdown:
        lines.append('## Package cohort provenance')
        lines.append('')
        lines.append('- core: %s @ %s' % (CORE_REPOSITORY, core_commit))
        lines.append('- modules: %d' % len(rows))
        for directory, slug, _name in rows:
            commit = module_commit(os.path.join(MODULES, directory))
            lines.append('- modules/%s (%s) @ %s' % (directory, slug, commit))
    else:
        lines.append('%s @ %s' % (CORE_REPOSITORY, core_commit))
        for directory, slug, _name in rows:
            commit = module_commit(os.path.join(MODULES, directory))
            lines.append('%s\t%s\t%s' % (directory, slug, commit))
    print('\n'.join(lines))
    return 0


def unpublished(pins, index):
    '''The packages of PINS whose pinned commit is not the one in the index.'''
    return sorted(name for name, commit in pins.items()
                  if (index.get(name) or {}).get('commit') != commit)


def publication_report(pins, index, published_at):
    '''Whether the index has every pin, and one line that says so.'''
    behind = unpublished(pins, index)
    if not behind:
        return True, 'PASS the package index has all %d packages at the SDK pins' % len(pins)
    builds = [row['build'] for row in index.values() if row.get('build')]
    last = max(set(builds), key=builds.count) if builds else None
    return False, ('%d of %d packages are not published at the SDK pins (last publication: SDK %s, %s): %s'
                   % (len(behind), len(pins), last[:9] if last else 'none',
                      published_at(last) if last else 'never', ', '.join(behind)))


def command_published(options):
    rows, missing = cohort_modules()
    warn_missing(missing)
    pins = {name: gitlink_commit('HEAD', 'modules/' + directory) for directory, _slug, name in rows}
    try:
        reg = pkg_registry.Registry(options.registry, token='')
        index = {'%s/%s' % (owner, package): row
                 for owner in sorted({name.split('/')[0] for name in pins})
                 for package, row in reg.read_latest_index(owner)['packages'].items()}
    except pkg_registry.RegistryError as error:
        raise CohortError('cannot read the package index: %s' % error) from error

    def published_at(commit):
        result = subprocess.run(['git', '-C', CORE, 'log', '-1', '--format=%cd', '--date=iso', commit],
                                capture_output=True, text=True)
        return result.stdout.strip() or 'unknown date'

    passed, line = publication_report(pins, index, published_at)
    if passed:
        print(line)
    elif options.markdown:
        print('::error::' + line)
    else:
        print('cohort: ' + line.split('): ')[0] + ')')
    if options.markdown and not passed and os.environ.get('GITHUB_STEP_SUMMARY'):
        with open(os.environ['GITHUB_STEP_SUMMARY'], 'a', encoding='utf-8') as summary:
            summary.write('## Packages are not published\n\n%s\n' % line)
    return 0 if passed else 1


# ---- publish ------------------------------------------------------------


def closure_summary(existing_data, staged_data):
    '''The top-level keys two publication manifests disagree on.'''
    try:
        existing = pkg_registry.Registry.parse_manifest(existing_data)
        staged = pkg_registry.Registry.parse_manifest(staged_data)
    except (ValueError, pkg_registry.RegistryError):
        return 'content differs'
    keys = ('format', 'imageFormat', 'name', 'commit', 'dirty', 'toolchain', 'dependencies',
            'entries', 'hosts', 'assets', 'bundle')
    differing = [key for key in keys if existing.get(key) != staged.get(key)]
    return 'differing: ' + (', '.join(differing) if differing else 'unknown fields')


def artifact_signature(manifest):
    '''The bytes and pins a build contributes, independent of the toolchain.

    Two builds of one module commit that agree here contribute identical
    bytes, so the cohort leaves their latest pointer alone.
    '''
    entries = {}
    for key, record in sorted((manifest.get('entries') or {}).items()):
        entries[key] = tuple(
            record.get(field) for field in (
                'file', 'sha256', 'capability', 'excludedSource', 'excludedFile',
                'interface', 'interface_sha256',
            )
        )
    return (
        entries,
        (manifest.get('bundle') or {}).get('sha256'),
        json.dumps(manifest.get('dependencies') or {}, sort_keys=True),
    )


def verify_files(reg, owner, package, version, files):
    for filename, expected in files.items():
        stored = reg.get_file(owner, package, version, filename, fresh=True)
        if stored is None:
            raise CohortError('registry is missing %s/%s@%s/%s' % (owner, package, version, filename))
        if pkg_manifest.sha256_bytes(stored) != expected:
            raise CohortError('registry bytes differ for %s/%s@%s/%s' % (owner, package, version, filename))


def closure_conflicts(publication, rows_by_name, root_commit):
    '''Exact ways one staged manifest disagrees with the pinned cohort.'''
    conflicts = []
    toolchain = publication.get('toolchain') or {}
    if toolchain.get('repository') != CORE_REPOSITORY:
        conflicts.append(
            'toolchain repository is %s, not %s' % (toolchain.get('repository'), CORE_REPOSITORY)
        )
    if toolchain.get('commit') != root_commit:
        conflicts.append(
            'toolchain commit %s is not the root HEAD %s; rebuild staging with the current core'
            % (toolchain.get('commit'), root_commit)
        )
    for name, resolved in sorted((publication.get('dependencies') or {}).items()):
        directory = rows_by_name.get(name)
        if directory is None:
            continue
        sibling = module_commit(os.path.join(MODULES, directory))
        if resolved.get('commit') != sibling:
            conflicts.append(
                'peer %s is pinned at %s but the cohort checkout %s is at %s;'
                ' publish a new %s version with the updated pin'
                % (name, resolved.get('commit'), directory, sibling, publication.get('name'))
            )
    return conflicts


def cohort_source_dirty():
    tracked = zxpm_module.git(
        CORE, 'status', '--porcelain', '--ignore-submodules=all', '-uno',
    )
    return bool(tracked) or zxpm_module.toolchain_source_dirty(CORE)


def cohort_staging_root():
    """The staged cohort. The file `from` in it names the commit that it was made of."""
    return os.path.join(CORE, os.environ.get('BUILD_DIR') or 'build', 'cohort')


def staged_commit(staging):
    try:
        with open(os.path.join(staging, 'from'), encoding='ascii') as note:
            return note.read()
    except FileNotFoundError:
        return None


def _publish_cohort(options, rows, reg):
    '''Validate the pinned cohort, upload and verify, then move latest.'''
    root_commit = module_commit(CORE)
    if cohort_source_dirty():
        raise CohortError('publish requires committed root files and Ziran toolchain sources')
    staging_root = cohort_staging_root()
    if staged_commit(staging_root) != root_commit:
        raise CohortError('no cohort of %s is staged; run cohort.py build first' % root_commit[:12])
    rows_by_name = {name: directory for directory, _slug, name in rows}
    owners = {pkg_registry.Registry.split_name(name)[0] for name in rows_by_name}
    if len(owners) != 1:
        raise CohortError('an atomic package cohort must belong to one registry owner')
    owner, = owners
    directories = {pkg_registry.Registry.split_name(name)[1]: directory
                   for name, directory in rows_by_name.items()}
    retired_names = set(options.retire_latest)
    retired = set()
    for name in sorted(retired_names):
        package_owner, package = pkg_registry.Registry.split_name(name)
        if (package_owner != owner or not pkg_registry.PACKAGE_SLUG.fullmatch(package)
                or package.lower() == pkg_registry.INDEX_PACKAGE or package in directories):
            raise CohortError('cannot retire %s from the %s cohort' % (name, owner))
        retired.add(package)
    retired_pointers = {}
    if retired:
        baseline = reg.read_latest_index(owner)['packages']
        retired_pointers = {package: baseline.get(package) for package in retired}

    # Validation first: nothing is written until the whole cohort agrees.
    print('Validating %d staged packages for Ziran %s' % (len(rows), root_commit), flush=True)
    publications = {}
    conflicts = []
    for directory, slug, name in rows:
        root = os.path.join(MODULES, directory)
        recorded = gitlink_commit(root_commit, 'modules/' + directory)
        checkout = module_commit(root)
        if recorded is None:
            raise CohortError(
                'the root HEAD gitlink for modules/%s is missing; integrate the cohort first'
                % directory
            )
        if recorded != checkout:
            raise CohortError(
                'modules/%s is checked out at %s but the root HEAD gitlink is %s;'
                ' integrate the gitlink before publishing'
                % (directory, checkout[:12], recorded[:12])
            )
        staging = os.path.join(staging_root, directory)
        data, publication = zxpm_module.load_staged_publication(root, staging)
        if publication.get('name') != name:
            raise CohortError('modules/%s staged a publication for another package' % directory)
        retired_peers = retired_names.intersection(publication.get('dependencies', {}))
        if retired_peers:
            raise CohortError('%s still depends on %s' % (name, ', '.join(sorted(retired_peers))))
        publications[directory] = (data, publication)
        conflicts.extend(
            'modules/%s: %s' % (directory, conflict)
            for conflict in closure_conflicts(publication, rows_by_name, root_commit)
        )
    if conflicts:
        raise CohortError(
            'cohort staging disagrees with the pinned cohort:\n  ' + '\n  '.join(conflicts)
        )

    # Check every existing publication and latest pointer before uploading.
    print('Checking existing immutable versions and latest pointers', flush=True)
    plans = {}
    pointers = {}
    uploads = {}
    for directory, slug, name in rows:
        data, publication = publications[directory]
        owner, package = pkg_registry.Registry.split_name(publication['name'])
        version = zxpm_module.publication_version(publication)
        staging = os.path.join(staging_root, directory)
        files = zxpm_module.artifact_hashes(publication)

        previous = reg.latest_manifest_bytes(owner, package)
        previous_manifest = None
        if previous is not None:
            previous_manifest = pkg_registry.Registry.parse_manifest(previous, publication['name'])
            if (
                previous_manifest['commit'] == publication['commit']
                and artifact_signature(previous_manifest) == artifact_signature(publication)
            ):
                # The new toolchain compiled the same committed sources to the
                # same bytes: nothing to upload and latest stays where it is.
                pointers[directory] = 'latest stays (identical bytes)'
                uploads[directory] = 'nothing to upload (identical bytes)'
                continue
        existing = reg.get_file(owner, package, version, zxpm_module.MANIFEST_NAME)
        if existing is not None and existing != data:
            raise CohortError(
                '%s/%s already holds immutable bytes for build %s (%s);'
                ' one build must stay deterministic, and published bytes are'
                ' never replaced'
                % (owner, package, version, closure_summary(existing, data))
            )
        if existing is not None:
            verify_files(reg, owner, package, version, files)
            uploads[directory] = 'already published (%d files verified)' % (len(files) + 1)
        else:
            files[zxpm_module.MANIFEST_NAME] = pkg_manifest.sha256_bytes(data)
            plans[directory] = (owner, package, version, staging, files)
            uploads[directory] = 'would upload %d files' % len(files)

        if previous is None:
            pointers[directory] = 'would create latest'
        elif previous == data:
            pointers[directory] = 'latest already at this build'
        else:
            previous_toolchain = previous_manifest.get('toolchain')
            zxpm_module.ensure_pointer_moves_forward(
                os.path.join(MODULES, directory),
                previous_manifest['commit'],
                publication['commit'],
                previous_toolchain.get('commit') if isinstance(previous_toolchain, dict) else None,
                publication['toolchain']['commit'],
            )
            pointers[directory] = 'would move latest'

    # Phase A: every immutable upload, byte-verified, before any pointer.
    if not options.dry_run:
        print('Uploading and verifying %d new immutable versions' % len(plans), flush=True)
    def upload(plan):
        directory, (owner, package, version, staging, files) = plan
        uploaded = 0
        for filename, expected in files.items():
            if filename == zxpm_module.MANIFEST_NAME:
                blob = publications[directory][0]
            else:
                blob = zxpm_module.read_staged_artifact(staging, filename, expected)
            uploaded += bool(reg.put_file(owner, package, version, filename, blob))
        verify_files(reg, owner, package, version, files)
        return directory, ('uploaded %d of %d files' % (uploaded, len(files)) if uploaded
                           else 'verified %d files' % len(files))

    # Most of the time goes to waiting for the registry, so a few packages share it.
    if not options.dry_run:
        with concurrent.futures.ThreadPoolExecutor(3) as pool:
            uploads.update(pool.map(upload, plans.items()))

    # Phase B: one atomic generation after every immutable upload.
    if not options.dry_run:
        if module_commit(CORE) != root_commit or cohort_source_dirty():
            raise CohortError('Ziran root changed during publication; latest was not updated')

        def validate_previous(package, previous):
            directory = directories[package]
            publication = publications[directory][1]
            previous_manifest = pkg_registry.Registry.parse_manifest(previous, publication['name'])
            previous_toolchain = previous_manifest.get('toolchain')
            zxpm_module.ensure_pointer_moves_forward(
                os.path.join(MODULES, directory),
                previous_manifest['commit'],
                publication['commit'],
                previous_toolchain.get('commit') if isinstance(previous_toolchain, dict) else None,
                publication['toolchain']['commit'],
            )

        def validate_snapshot(index):
            for package, expected in retired_pointers.items():
                current = index['packages'].get(package)
                if current is not None and current != expected:
                    raise CohortError('latest %s/%s changed during retirement' % (owner, package))

        print('All immutable versions verified. Publishing one latest index generation', flush=True)
        moving = {
            package: directory
            for package, directory in directories.items()
            if pointers[directory] != 'latest stays (identical bytes)'
        }
        moved = reg.put_latest_manifests(
            owner, {package: publications[directory][0] for package, directory in moving.items()},
            validate_previous, validate_snapshot=validate_snapshot, retire=retired,
        )
        for package, directory in directories.items():
            pointers[directory] = (
                pointers[directory]
                if pointers[directory] == 'latest stays (identical bytes)'
                else ('published latest' if package in moved else 'latest already at commit')
            )
        for package in sorted(retired):
            print('%s/%s: %s' % (owner, package, 'latest retired' if package in moved else 'already retired'))

    print()
    print('%-12s %-20s %-14s %-32s %s' % ('module', 'slug', 'commit', 'version', 'latest'))
    for directory, slug, name in rows:
        publication = publications[directory][1]
        print(
            '%-12s %-20s %-14s %-32s %s'
            % (directory, slug, publication['commit'][:12], uploads[directory], pointers[directory])
        )
    print()
    if options.dry_run:
        for package, pointer in sorted(retired_pointers.items()):
            print('%s/%s: %s' % (owner, package, 'would retire latest' if pointer else 'already retired'))
        created = sum(1 for state in pointers.values() if state == 'would create latest')
        moved = sum(1 for state in pointers.values() if state == 'would move latest')
        print(
            'dry run: %d modules validated, %d latest pointers would move, %d would be created;'
            ' nothing was written' % (len(rows), moved, created)
        )
    else:
        moved = sum(1 for state in pointers.values() if state == 'published latest')
        print(
            '%d modules published, %d latest pointers moved;'
            ' one latest index generation after all immutable uploads'
            % (len(rows), moved)
        )
        try:
            shutil.rmtree(staging_root)
        except FileNotFoundError:
            pass


def command_publish(options):
    '''Publish immutable versions and advance the cohort index atomically.'''
    rows, missing = cohort_modules()
    warn_missing(missing)
    if missing:
        raise CohortError(
            'cannot publish: %s is pinned in .gitmodules but not checked out' % missing[0]
        )
    reg = pkg_registry.Registry(options.registry)
    try:
        _publish_cohort(options, rows, reg)
    except (zxpm_module.CommandError, pkg_registry.RegistryError) as error:
        raise CohortError(str(error)) from None
    return 0


def parser():
    program = argparse.ArgumentParser(description='Ziran ZX package cohort orchestrator')
    sub = program.add_subparsers(dest='command', required=True)

    modules = sub.add_parser('modules', help='enumerate the checked-out module cohort')
    modules.add_argument('--json', action='store_true', help='print JSON rows instead of TSV')

    render = sub.add_parser('render', help='write each module repository workflow file')
    render.add_argument(
        '--check', action='store_true',
        help='compare existing files with the template render instead of writing',
    )

    check = sub.add_parser('check', help='compare local workflow files with the Gitea registrations')
    check.add_argument('--registry', default=DEFAULT_REGISTRY, help='Gitea base URL')

    build = sub.add_parser(
        'build',
        help='build the whole cohort (staging only; continues past failures to report every module)',
    )
    build.add_argument('--registry', default=DEFAULT_REGISTRY, help='Gitea base URL')
    build.add_argument('--only', action='append', help='restrict the build to these module directories')
    build.add_argument('--jobs', type=int, default=1, help='modules to build at the same time')

    provenance = sub.add_parser('provenance', help='print the core and module commits')
    provenance.add_argument('--markdown', action='store_true', help='emit a CI job-summary Markdown list')

    published = sub.add_parser(
        'published', help='compare the public package index with the SDK pins')
    published.add_argument('--registry', default=DEFAULT_REGISTRY, help='Gitea base URL')
    published.add_argument('--markdown', action='store_true', help='report as a CI error and in the job summary')

    publish = sub.add_parser(
        'publish',
        help='publish the pinned gitlink cohort from clean staged module builds',
    )
    publish.add_argument('--registry', default=DEFAULT_REGISTRY, help='Gitea base URL')
    publish.add_argument(
        '--retire-latest', action='append', default=[], metavar='OWNER/PACKAGE',
        help='remove a former cohort package from the new index, preserving published versions',
    )
    publish.add_argument(
        '--dry-run',
        action='store_true',
        help='validate the cohort and predict uploads and pointer moves without writing',
    )
    return program


def main(argv=None):
    options = parser().parse_args(argv)
    handlers = {
        'modules': command_modules,
        'render': command_render,
        'check': command_check,
        'build': command_build,
        'provenance': command_provenance,
        'published': command_published,
        'publish': command_publish,
    }
    try:
        return handlers[options.command](options)
    except CohortError as error:
        print('cohort: %s' % error, file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
