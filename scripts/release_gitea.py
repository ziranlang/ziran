#!/usr/bin/env python3
"""Publish the tested VERSION at its release commit from the Gitea release workflow."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
from urllib.error import HTTPError
from urllib.request import HTTPRedirectHandler, ProxyHandler, Request, build_opener

REPOSITORY = 'ziran/ziran'
REVISION = re.compile('[0-9a-f]{40}')
VERSION = re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)')


class NoRedirects(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def api_client(origin, token):
    if origin != 'https://git.waozi.xyz' or not token:
        raise ValueError('Expected the Ziran Gitea server and Actions job credential')
    endpoint = f'{origin}/api/v1/repos/{REPOSITORY}'
    opener = build_opener(ProxyHandler({}), NoRedirects)

    def request(method, path, data=None):
        headers = {'User-Agent': 'Ziran Gitea release workflow', 'Authorization': 'token '+token, 'Content-Type': 'application/json'}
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
                link = f'https://git.waozi.xyz/{REPOSITORY}/src/tag/v{version}/CHANGELOG.md'
                return f'{summary.strip()}\n\n[Full changelog]({link})'
            if notes:
                return notes
    raise ValueError('The new VERSION needs a populated CHANGELOG.md section')


def released_versions(api):
    """The versions that already have a v* tag at Gitea."""
    versions, page = set(), 1
    while True:
        tags = api('GET', f'/tags?page={page}&limit=50')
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
    tag_path = '/tags/'+tag
    release_path = '/releases/tags/'+tag
    existing_tag = get_optional(api, tag_path)
    if existing_tag is not None and existing_tag['commit']['sha'] != revision:
        raise ValueError(f"{tag} already tags {existing_tag['commit']['sha']}, not the tested commit {revision}")
    released = released_versions(api)
    if existing_tag is None and released and tuple(map(int, version.split('.'))) < max(released):
        raise ValueError(f'VERSION {version} is below the newest release tag')
    notes = release_notes(changelog, version)
    # Later pushes may be on master already; the tested commit only has to be part of it.
    if api('GET', '/compare/master...'+revision)['total_commits'] != 0:
        raise ValueError('The tested commit is no longer on master')
    release = get_optional(api, release_path)
    created = release is None
    if created:
        try:
            api('POST', '/releases', {'tag_name': tag, 'target_commitish': revision, 'name': 'Ziran '+version,
                'body': notes, 'draft': False, 'prerelease': False, 'tag_message': 'Ziran '+version})
        except HTTPError as error:
            if error.code != 409:
                raise
        release = api('GET', release_path)
    if (api('GET', tag_path)['commit']['sha'] != revision or release['tag_name'] != tag
            or release['draft'] or release['prerelease']):
        raise ValueError('Gitea did not return a published release for the tested commit')
    return tag if created else None


def checked_git(*args):
    return subprocess.check_output(['git', *args], text=True, timeout=15).strip()


def version_revision(api, push):
    """Queued pushes can point at newer work. Only the VERSION commit is a candidate."""
    if not REVISION.fullmatch(push):
        raise ValueError('Expected the full master push revision')
    changes = api('GET', f'/commits?sha={push}&path=VERSION&limit=1&stat=false&files=false&verification=false')
    if not changes or not REVISION.fullmatch(changes[0]['sha']):
        raise ValueError('Cannot identify the VERSION commit for this push')
    return changes[0]['sha']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', action='store_true', help='Check out the release source without publishing')
    args = parser.parse_args()
    env = os.environ
    if (env.get('GITHUB_REPOSITORY'), env.get('GITHUB_EVENT_NAME'), env.get('GITHUB_REF')) != (
            REPOSITORY, 'push', 'refs/heads/master'):
        raise ValueError('Release requires the Ziran master push job')
    push = env['GITHUB_SHA']
    if checked_git('rev-parse', 'HEAD') != push:
        raise ValueError('Release requires the checked master push')
    api = api_client(env['GITHUB_SERVER_URL'].rstrip('/'), env.pop('ZIRAN_RELEASE_TOKEN'))
    revision = version_revision(api, push)
    if not args.prepare and env.get('ZIRAN_TESTED_REVISION') != revision:
        raise ValueError('The check job must pass on the VERSION commit for this push')
    version = Path('VERSION').read_text().strip()
    if revision != push:
        subprocess.run(['git', 'fetch', '--no-tags', '--depth=1', '--filter=blob:none', 'origin', revision], check=True)
        subprocess.run(['git', 'checkout', '--detach', revision], check=True)
    if checked_git('rev-parse', 'HEAD') != revision or Path('VERSION').read_text().strip() != version:
        raise ValueError('The release checkout does not match the requested revision and version')
    if args.prepare:
        print(f'Checking Ziran {version} at {revision}')
        return
    tag = publish(api, version, revision, Path('CHANGELOG.md').read_text())
    if tag:
        print(f'Published and verified https://git.waozi.xyz/{REPOSITORY}/releases/tag/{tag}')
    else:
        print(f'Ziran {version} is already released.')


if __name__ == '__main__':
    main()
