#!/usr/bin/env python3
"""Publish a tested release/<version> branch from the GitHub release workflow."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
from urllib.error import HTTPError
from urllib.request import HTTPRedirectHandler, ProxyHandler, Request, build_opener

REPOSITORY = 'ziranlang/ziran'
REVISION = re.compile('[0-9a-f]{40}')
VERSION = re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)')
BRANCH = re.compile(r'refs/heads/release/([0-9]+\.[0-9]+\.[0-9]+)')


class NoRedirects(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def api_client(origin, token):
    if origin != 'https://github.com' or not token:
        raise ValueError('Expected the Ziran GitHub server and Actions job credential')
    endpoint = f'https://api.github.com/repos/{REPOSITORY}'
    opener = build_opener(ProxyHandler({}), NoRedirects)

    def request(method, path, data=None):
        headers = {'User-Agent': 'Ziran GitHub release workflow', 'Authorization': 'Bearer '+token, 'Content-Type': 'application/json'}
        target = Request(endpoint+path, method=method, headers=headers,
                         data=json.dumps(data).encode() if data is not None else None)
        with opener.open(target, timeout=15) as response:
            return json.load(response)

    return request


def get_optional(api, path):
    try:
        return api('GET', path)
    except HTTPError as error:
        if error.code == 404:
            return None
        raise


def release_notes(changelog, version):
    headings = list(re.finditer(r'(?m)^## \[([^\]]+)\].*$', changelog))
    for index, heading in enumerate(headings):
        if heading[1] == version:
            end = headings[index+1].start() if index+1 < len(headings) else len(changelog)
            notes = changelog[heading.end():end].strip()
            summary, separator, _ = notes.partition('\n### All changes\n')
            if separator:
                link = f'https://github.com/{REPOSITORY}/blob/v{version}/CHANGELOG.md'
                return f'{summary.strip()}\n\n[Full changelog]({link})'
            if notes:
                return notes
    raise ValueError('The new VERSION needs a populated CHANGELOG.md section')


def released_versions(api):
    """The versions that already have a v* tag at GitHub."""
    versions, page = set(), 1
    while True:
        tags = api('GET', f'/tags?page={page}&per_page=50')
        for tag in tags:
            if tag['name'].startswith('v') and VERSION.fullmatch(tag['name'][1:]):
                versions.add(tuple(map(int, tag['name'][1:].split('.'))))
        if len(tags) < 50:
            return versions
        page += 1


def publish(api, version, revision, changelog):
    """Release VERSION at the tested commit, or confirm that its tag already holds that commit."""
    if not VERSION.fullmatch(version) or not REVISION.fullmatch(revision):
        raise ValueError('Expected a numeric release version and an exact source commit')
    tag = 'v'+version
    tag_path = '/commits/'+tag
    release_path = '/releases/tags/'+tag
    ref = get_optional(api, '/git/ref/tags/'+tag)
    existing_tag = api('GET', tag_path) if ref is not None else None
    if existing_tag is not None and existing_tag['sha'] != revision:
        raise ValueError(f"{tag} already tags {existing_tag['sha']}, not the tested commit {revision}")
    released = released_versions(api)
    if existing_tag is None and released and tuple(map(int, version.split('.'))) < max(released):
        raise ValueError(f'VERSION {version} is below the newest release tag')
    notes = release_notes(changelog, version)
    release = get_optional(api, release_path)
    created = release is None
    if created:
        try:
            api('POST', '/releases', {'tag_name': tag, 'target_commitish': revision, 'name': 'Ziran '+version,
                'body': notes, 'draft': False, 'prerelease': False})
        except HTTPError as error:
            if error.code != 409:
                raise
        release = api('GET', release_path)
    if (api('GET', tag_path)['sha'] != revision or release['tag_name'] != tag
            or release['draft'] or release['prerelease']):
        raise ValueError('GitHub did not return a published release for the tested commit')
    return tag if created else None


def checked_git(*args):
    return subprocess.check_output(['git', *args], text=True, timeout=15).strip()


def newest_commit(branch):
    return checked_git('ls-remote', 'origin', branch).split('\t')[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', action='store_true', help='Check the release source without publishing')
    args = parser.parse_args()
    env = os.environ
    branch = env.get('GITHUB_REF', '')
    named = BRANCH.fullmatch(branch)
    if (env.get('GITHUB_REPOSITORY'), env.get('GITHUB_EVENT_NAME')) != (REPOSITORY, 'push') or not named:
        raise ValueError('Release requires a push to a release/<version> branch of Ziran')
    revision, version = env['GITHUB_SHA'], Path('VERSION').read_text().strip()
    if checked_git('rev-parse', 'HEAD') != revision:
        raise ValueError('Release requires the checked branch push')
    if args.prepare:
        if version != named[1]:
            print(f'VERSION is still {version}. Nothing to release from {branch} yet.')
            return
        Path('release-ready').touch()
        print(f'Checking Ziran {version} at {revision}')
        return
    if version != named[1] or env.get('ZIRAN_TESTED_REVISION') != revision:
        raise ValueError('The check job must pass on this push of the release branch')
    if newest_commit(branch) != revision:
        raise ValueError(f'{branch} has a newer commit. Its own run releases it.')
    api = api_client(env['GITHUB_SERVER_URL'].rstrip('/'), env.pop('ZIRAN_RELEASE_TOKEN'))
    tag = publish(api, version, revision, Path('CHANGELOG.md').read_text())
    if tag:
        print(f'Published and verified https://github.com/{REPOSITORY}/releases/tag/{tag}')
    else:
        print(f'Ziran {version} is already released.')


if __name__ == '__main__':
    main()
