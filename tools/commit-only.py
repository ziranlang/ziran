#!/usr/bin/env python3
"""Commit and push exactly the named files of a folder that several people edit at once.

    tools/commit-only.py -m MESSAGE [-c LINE [--replace TEXT]] PATH...

Run it in the repository's own folder; it works in modules too. Nothing is staged, so
no other commit can pick your files up, and files that others have staged stay out of
yours. A PATH is one of:

    src/app.c              the file as it is in the folder, or its removal
    zx-runtime=COMMIT      a submodule, moved to that commit
    src/app.c:             the file as staged, to commit single hunks (git add -p)

-c adds one line on top of CHANGELOG.md and leaves other open lines there alone. With
--replace it takes the place of the one line that contains TEXT. --no-push only commits."""

import argparse
import os
import subprocess
import sys


def git(*args, text=None, check=True):
    result = subprocess.run(['git', *args], input=text, capture_output=True, text=True)
    if check and result.returncode:
        sys.exit(f'git {args[0]}: {result.stderr.strip()}')
    return result.stdout if check else result


def store(text):
    return git('hash-object', '-w', '--stdin', text=text).strip()


def entry(path):
    """The path, and what stands there: mode, kind and object, or None if removed."""
    if '=' in path:
        path, commit = path.rsplit('=', 1)
        commit = git('-C', path, 'rev-parse', '--verify', commit + '^{commit}').strip()
        return path, ('160000', 'commit', commit)
    if path.endswith(':'):
        path = path[:-1]
        staged = git('ls-files', '-s', '--', path).split()
        if not staged:
            sys.exit(f'{path} is not staged')
        return path, (staged[0], 'blob', staged[1])
    if os.path.islink(path):
        return path, ('120000', 'blob', store(os.readlink(path)))
    if os.path.isdir(path):
        sys.exit(f'{path} is a folder: name files, or a submodule as {path}=COMMIT')
    if not os.path.exists(path):
        return path, None
    mode = '100755' if os.access(path, os.X_OK) else '100644'
    return path, (mode, 'blob', git('hash-object', '-w', '--', path).strip())


def with_entry(tree, parts, value):
    """The tree with one entry changed, or None if nothing is left in it."""
    rows = {}
    for row in git('ls-tree', '-z', tree).split('\0') if tree else []:
        if row:
            rows[row.split('\t', 1)[1]] = row.split('\t', 1)[0]
    if len(parts) > 1:
        below = rows.get(parts[0], '').split()
        inner = with_entry(below[2] if below else None, parts[1:], value)
        value = ('040000', 'tree', inner) if inner else None
    if value:
        rows[parts[0]] = ' '.join(value)
    else:
        rows.pop(parts[0], None)
    listing = ''.join(f'{what}\t{name}\0' for name, what in rows.items())
    return git('mktree', '-z', text=listing).strip() if rows else None


def with_line(text, line, replaced):
    rows, line = text.split('\n'), '- ' + line
    if line in rows:
        return text
    if replaced:
        found = [n for n, row in enumerate(rows) if replaced in row]
        if len(found) != 1:
            sys.exit(f'Nothing committed: {len(found)} changelog lines contain {replaced!r}')
        rows.pop(found[0])
    rows.insert(next(n for n, row in enumerate(rows) if row.startswith('- ')), line)
    return '\n'.join(rows)


def commit(message, entries, line, replaced):
    """Tries once. Answers nothing if somebody else committed in between."""
    head = git('rev-parse', 'HEAD').strip()
    tree = git('rev-parse', 'HEAD^{tree}').strip()
    for path, value in entries.items():
        tree = with_entry(tree, path.split('/'), value)
    if line:
        log = with_line(git('show', 'HEAD:CHANGELOG.md'), line, replaced)
        tree = with_entry(tree, ['CHANGELOG.md'], ('100644', 'blob', store(log)))
    changed = set(git('diff', '--name-only', '-z', '--no-renames', head, tree).split('\0'))
    wanted = set(entries) | ({'CHANGELOG.md'} if line else set())
    if changed - {''} != wanted:
        sys.exit(f'Nothing committed: no change in {sorted(wanted - changed)}')
    new = git('commit-tree', tree, '-p', head, '-m', message).strip()
    if git('update-ref', '-m', 'commit: ' + message, 'HEAD', new, head, check=False).returncode:
        return None
    return new


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('-m', dest='message', required=True)
    parser.add_argument('-c', dest='line')
    parser.add_argument('--replace', metavar='TEXT')
    parser.add_argument('--no-push', action='store_true')
    parser.add_argument('paths', nargs='+', metavar='PATH')
    options = parser.parse_args()
    if options.replace and not options.line:
        parser.error('--replace needs -c')
    os.chdir(git('rev-parse', '--show-toplevel').strip())
    branch = git('symbolic-ref', '--short', 'HEAD').strip()
    entries = dict(entry(path) for path in options.paths)
    for _ in range(5):
        new = commit(options.message, entries, options.line, options.replace)
        if new:
            break
    else:
        sys.exit('Nothing committed: others kept committing at the same moment')

    # The index follows, so that the files don't look staged the other way around.
    for path, value in entries.items():
        if value:
            git('update-index', '--add', '--cacheinfo', f'{value[0]},{value[2]},{path}')
        else:
            git('update-index', '--force-remove', '--', path)
    if options.line:
        staged = with_line(git('show', ':CHANGELOG.md'), options.line, options.replace)
        git('update-index', '--cacheinfo', f'100644,{store(staged)},CHANGELOG.md')
        with open('CHANGELOG.md') as file:
            text = file.read()
        if with_line(text, options.line, options.replace) != text:
            with open('CHANGELOG.md', 'w') as file:
                file.write(with_line(text, options.line, options.replace))
    print(git('show', '--stat', '--format=%h %s', new), end='')
    if not options.no_push:
        git('push', '-q', 'origin', f'{new}:refs/heads/{branch}')
        print(f'pushed to origin/{branch}')


if __name__ == '__main__':
    main()
