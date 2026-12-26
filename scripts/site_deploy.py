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

    python3 scripts/site_deploy.py --check   # checks only
    python3 scripts/site_deploy.py           # checks, then deploys
"""
import argparse
import hashlib
import re
import subprocess
import sys
import site_network_text
import site_numerics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SITE = ROOT / 'site'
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


def problems():
    found = site_network_text.publication_problems(SITE) + site_numerics.publication_problems(SITE)
    if found:
        found.append('Regenerate the coverage pages with python3 scripts/site_network_text.py')
    # A page rendered again here differs only when its committed copy is outdated.
    subprocess.run([sys.executable, 'scripts/site_core.py'], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    dirty = git('status', '--porcelain', '--untracked-files=no', '--', 'site')
    if dirty:
        found.append('uncommitted site files:\n' + dirty.rstrip())
    for name in GENERATED:
        path = SITE / name
        if not path.exists() or (path.is_dir() and not any(path.iterdir())):
            found.append(f'site/{name} is missing; run python3 scripts/site_assets.py')
    named = set()
    for name in git('ls-files', '--', 'site').splitlines():
        if name.endswith(('.html', '.js', '.mjs', '.json')):
            text = (ROOT / name).read_text(errors='replace')
            named.update((match, name) for match in RUNTIME.findall(text))
    for runtime, page in sorted(named):
        if not (SITE / runtime).is_file():
            found.append(f'{page} names site/{runtime}, which is missing')
    for name in git('ls-files', '--', 'site').splitlines():
        if not name.endswith('.html'):
            continue
        page = ROOT / name
        for path, version in ASSET.findall(page.read_text(errors='replace')):
            if path.startswith(('https://', 'http://', '//')):
                continue
            asset = SITE / path[1:] if path.startswith('/') else page.parent / path
            if not asset.is_file():
                continue  # site_links.py names missing files
            if version != hashlib.sha256(asset.read_bytes()).hexdigest()[:12]:
                found.append(f'{name} links {path} without its current ?v= hash; '
                             'run python3 scripts/site_assets.py and commit the pages')
    links = subprocess.run([sys.executable, str(ROOT / 'scripts/site_links.py')],
                           capture_output=True, text=True)
    if links.returncode:
        found.append('scripts/site_links.py failed:\n' + (links.stdout + links.stderr).strip()[-2000:])
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--check', action='store_true', help='check only, do not deploy')
    args = parser.parse_args()
    found = problems()
    if found:
        sys.exit('Not deploying:\n- ' + '\n- '.join(found))
    print('site/ is complete')
    if args.check:
        return
    head = git('rev-parse', 'HEAD').strip()
    subprocess.run(['npx', '--yes', WRANGLER, 'pages', 'deploy', str(SITE), '--project-name=ziran',
                    '--branch=master', f'--commit-hash={head}'], cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
