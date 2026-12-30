#!/usr/bin/env python3
"""Deploy site/ to Cloudflare Pages only when it is complete.

A Pages deploy replaces the whole site. The galleries and previews are build
outputs that Git ignores, so a deploy from a tree without them takes /ui, /mui
and /cui down. This refuses unless:

- the tracked files in site/ are committed, with the core pages rendered from
  the current module pins,
- every generated output from scripts/site_assets.py is present,
- every runtime file a committed page or script names exists,
- every local stylesheet and script a committed page links carries ?v= with
  the hash of its current contents, so a browser never pairs a new page with
  an old cached asset,
- scripts/site_links.py passes.

Both kinds of deploy publish only commits that are on origin/master, record the
commit in /build.json and never replace a newer commit's pages with older ones.

CI passes --from-commit: it renders the pages in a fresh checkout of the pushed
commit, so changed files under site/ are the build itself, and every file
outside site/ must still be exactly as committed. An outdated report keeps its
last verified numbers there instead of blocking the other pages.

    python3 scripts/site_deploy.py --check   # checks only
    python3 scripts/site_deploy.py           # checks, then deploys
"""
import argparse
from functools import cache
from hashlib import sha256
import json
import re
import subprocess
import sys
import time
import urllib.error
import urllib.request
from http.client import HTTPException
from site_assets import asset_version
import site_evidence
import site_network_text
import site_numerics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SITE = ROOT / 'site'
ORIGIN = 'https://ziran.run'
BUILD_RECORD = ORIGIN + '/build.json'
COVERAGE = ORIGIN + '/coverage'
WRANGLER = 'wrangler@4.152.0'
# Written by scripts/site_assets.py and ignored by Git.
GENERATED = ['mui.html', 'cui.html', 'mui', 'cui', 'examples',
             'assets/mui-runtime', 'assets/cui-runtime', 'assets/framework-runtime']
RUNTIME = re.compile(r'assets/(?:mui|cui|framework)-runtime/[A-Za-z0-9._-]+')
# The same links that scripts/site_assets.py versions.
ASSET = re.compile(r'(?:href|src|data-runtime)="([^"?#]+\.(?:css|js))(?:\?v=([0-9a-f]+))?(?:[?#][^"]*)?"')


def git(*args):
    return subprocess.run(['git', '-C', str(ROOT), *args], capture_output=True, text=True,
                          check=True).stdout


def problems(from_commit=False):
    found = site_network_text.publication_problems(SITE) + site_numerics.publication_problems(SITE)
    if found:
        found.append('Regenerate the coverage pages with python3 scripts/site_network_text.py')
    # A page rendered again here differs only when its committed copy is outdated.
    subprocess.run([sys.executable, 'scripts/site_core.py'], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    if from_commit:
        dirty = git('status', '--porcelain', '--untracked-files=no', '--ignore-submodules=untracked',
                    '--', '.', ':(exclude)site')
        label = 'the build changed files outside site/'
    else:
        dirty = git('status', '--porcelain', '--untracked-files=no', '--', 'site')
        label = 'uncommitted site files'
    if dirty:
        found.append(f'{label}:\n' + dirty.rstrip())
    for name in GENERATED:
        path = SITE / name
        if not path.exists() or (path.is_dir() and not any(path.iterdir())):
            found.append(f'site/{name} is missing; run python3 scripts/site_assets.py')
    named = set()
    # Check each link against the final bytes, independently of the build.
    version_of = cache(asset_version)
    for name in git('ls-files', '--', 'site').splitlines():
        if not name.endswith(('.html', '.js', '.mjs', '.json')):
            continue
        page = ROOT / name
        html = name.endswith('.html')
        text = page.read_text(errors='replace')
        named.update((match, name) for match in RUNTIME.findall(text))
        if not html:
            continue
        for path, version in ASSET.findall(text):
            if path.startswith(('https://', 'http://', '//')):
                continue
            asset = SITE / path[1:] if path.startswith('/') else page.parent / path
            if not asset.is_file():
                continue  # site_links.py names missing files
            if version != version_of(asset.resolve()):
                found.append(f'{name} links {path} without its current ?v= hash; '
                             'run python3 scripts/site_assets.py and commit the pages')
    for runtime, page in sorted(named):
        if not (SITE / runtime).is_file():
            found.append(f'{page} names site/{runtime}, which is missing')
    links = subprocess.run([sys.executable, str(ROOT / 'scripts/site_links.py')],
                           capture_output=True, text=True)
    if links.returncode:
        found.append('scripts/site_links.py failed:\n' + (links.stdout + links.stderr).strip()[-2000:])
    return found


def public_file(url):
    request = urllib.request.Request(url, headers={'User-Agent': 'ziran-site-deploy',
                                                   'Cache-Control': 'no-cache'})
    with urllib.request.urlopen(request, timeout=30) as response:
        return response.read()


def live_commit():
    """The commit the live site was built from, or None before the first record."""
    try:
        body = public_file(BUILD_RECORD)
    except urllib.error.HTTPError as error:
        if error.code == 404:
            return None
        raise
    # A missing file is answered with an HTML page.
    if body.lstrip().startswith(b'<'):
        return None
    record = json.loads(body)
    commit = record.get('commit') if isinstance(record, dict) else None
    if not isinstance(commit, str) or not re.fullmatch('[0-9a-f]{40}', commit):
        raise ValueError(f'Invalid commit in {BUILD_RECORD}')
    return commit


def coverage_scores(html):
    ids = re.findall(r'<article\s+id="([\w-]+)-card"\s+class="standard-card catalog-card"', html)
    scores = re.findall(r'<title id="([\w-]+)-diagram-title">([^<]+)</title>', html)
    cards = {key: ' '.join(text.split()) for key, text in scores}
    if (not cards or not all(cards.values()) or len(cards) != len(scores)
            or len(ids) != len(cards) or set(ids) != cards.keys()):
        raise ValueError('Missing or duplicate coverage scores')
    return cards


def android_report(html):
    _, marker, data = html.partition('<script type="application/json" id="snapshot-data">')
    payload, end, _ = data.partition('</script>')
    if not marker or not end:
        raise ValueError('Missing Android coverage snapshot')
    snapshot = json.loads(payload)
    if not isinstance(snapshot, dict) or not isinstance(snapshot.get('android_report'), str):
        raise ValueError('Missing Android report URL')
    return snapshot['android_report']


def android_assets():
    """Capture the exact report and evidence linked by the rendered page before upload."""
    path = '/assets/android-coverage.json'
    data = (SITE / path[1:]).read_bytes()
    report = f'{path}?v={sha256(data).hexdigest()[:12]}'
    if android_report((SITE / 'coverage/android.html').read_text()) != report:
        raise ValueError('Stale Android report URL in coverage/android.html')
    captures = json.loads(data)['shards']['captures']
    if not isinstance(captures, list) or not captures:
        raise ValueError('Missing Android captures')
    files = {report: data}
    for index, url in enumerate(captures):
        path = f'/assets/coverage/android/captures-{index}.json'
        data = (SITE / path[1:]).read_bytes()
        if url != f'{path}?v={sha256(data).hexdigest()[:16]}':
            raise ValueError(f'Stale Android capture URL for {path}')
        files[url] = data
    return report, files


def verify_android(report, files):
    # The scores can stay unchanged even when the captured output changes.
    if android_report(public_file(COVERAGE + '/android').decode()) != report:
        raise ValueError('Stale public Android report URL')
    for url, data in files.items():
        if public_file(ORIGIN + url) != data:
            raise ValueError(f'Different public Android evidence at {url}')


def verify_publication(head, expected, android):
    """Allow the public routes to converge. Only repeat reads, never uploads."""
    for delay in (0, 3, 6, 12, 24, 45):
        if delay:
            time.sleep(delay)
        try:
            live = live_commit()
            if live != head:
                reason = f'public build is {live or "missing"}'
                continue
            actual = coverage_scores(public_file(COVERAGE).decode())
            if actual == expected:
                verify_android(*android)
                print(f'Verified {head}, all {len(actual)} public coverage scores and Android evidence')
                return
            changed = sorted(key for key in actual.keys() | expected.keys()
                             if actual.get(key) != expected.get(key))
            reason = 'different public scores for ' + ', '.join(changed)
        except (OSError, HTTPException, ValueError) as error:
            reason = str(error)
    sys.exit(f'Upload completed but could not verify {head} on ziran.run: {reason}')


def is_ancestor(older, newer):
    return subprocess.run(['git', '-C', str(ROOT), 'merge-base', '--is-ancestor', older, newer],
                          capture_output=True).returncode == 0


def superseded(head):
    """True when the live site already shows a later commit."""
    git('fetch', '--quiet', 'origin', 'master')
    if not is_ancestor(head, 'origin/master'):
        sys.exit(f'Not deploying: {head} is not on origin/master')
    live = live_commit()
    if live is None or is_ancestor(live, head):
        return False
    if is_ancestor(head, live):
        print(f'Not deploying {head}: the live site already shows the newer {live}')
        return True
    sys.exit(f'Not deploying: the live commit {live} is not part of the history of {head}')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--check', action='store_true', help='check only, do not deploy')
    parser.add_argument('--from-commit', action='store_true',
                        help='CI: publish pages rendered from a fresh checkout of a pushed commit')
    args = parser.parse_args()
    site_evidence.keep_stale = args.from_commit
    found = problems(args.from_commit)
    if found:
        sys.exit('Not deploying:\n- ' + '\n- '.join(found))
    expected = coverage_scores((SITE / 'coverage.html').read_text())
    android = android_assets()
    print('site/ is complete')
    if args.check:
        return
    head = git('rev-parse', 'HEAD').strip()
    if superseded(head):
        return
    (SITE / 'build.json').write_text(json.dumps({'commit': head}) + '\n')
    subprocess.run(['npx', '--yes', WRANGLER, 'pages', 'deploy', str(SITE), '--project-name=ziran',
                    '--branch=master', f'--commit-hash={head}'], cwd=ROOT, check=True)
    verify_publication(head, expected, android)


if __name__ == '__main__':
    main()
