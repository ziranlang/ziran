"""Differential filename matching across all five Bionic flag bits, without API credit."""

import itertools
import json
import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_targets as targets


PATTERNS = (
    '', 'a', '*', '?', '**', '*?', '?*', '*.', '*.x', '*.*', '*/*', 'a*', '*a*', 'a/*',
    'a/*.*', 'a/.?', 'a*/b', 'a/*/b', '*b*', 'a*b*', 'a?/b', 'a?*', 'a[!x]', 'a[!/]',
    '[a-z]', '[a-zA-Z]', '[!a-z]', '[^a]', '[.]', '[a.]', '[A-C]', '[a-C]', '[abc]',
    '[a-]', '[-ab]', '[!]]', '[]a]', '[', '[a', '[]', '[[:digit:]]', '[[:alnum:]]',
    '[[:alpha:]]', '[[:lower:]]', '[[:upper:]]', '[[:space:]]', '[[:punct:]]', '[[:unknown:]]',
    'a\\', r'\*', r'\?', r'[\]]', r'*\?', r'\.x', r'a\/b', 'a**.x', '[0-9]', 'a[/-Z]b',
    '*.[ch]', 'a/b', '*a', 'a?', 'ab', 'a*b', '[[:blank:]]', '[[:print:]]', '[[:graph:]]',
    '[[:xdigit:]]', '[[:cntrl:]]', '[[:word:]]', '[[:foo:]]', '[[:bad:]a]', '[[:alpha:]0]',
    '[![:digit:]]', '[a/b]', r'[\/a]')
NAMES = (
    '', 'a', 'A', 'b', 'B', 'ab', 'a/b', 'a/', 'a/b/c', 'a/.', 'a/.x', 'a./b', 'a/./b',
    'a.b', '.', '..', '.x', '.c', 'a.c', 'a.h', 'x', '1', '/', 'a//b', 'a\\', '[]', '[',
    '[a', ']', '?', '*', '-', ' ', '0', '@', 'z', 'Z', 'a/bb', 'a.b/c', 'a/c/b', 'a/b.bb',
    'abc', './a', '.a', 'a/.h', 'ab/c', 'b/c', 'aa/b', 'z/a/', 'a/a/b/c', 'a./b/c', 'a/b/',
    '//', '_', '\t', '\n', '\r')
FLAGS = range(32)


def program():
    return '''#include <stdio.h>
#include <fnmatch.h>
int main(void) {
    const char *patterns[]={%s};
    const char *names[]={%s};
    for (unsigned i=0;i<sizeof patterns/sizeof *patterns;i++) {
        for (unsigned j=0;j<sizeof names/sizeof *names;j++) {
            for (int k=0;k<%d;k++) {
                int code=fnmatch(patterns[i],names[j],k);
                if (code!=0 && code!=FNM_NOMATCH) return 1;
                putchar('0'+code);
            }
        }
    }
    return 0;
}
''' % (','.join(map(json.dumps, PATTERNS)), ','.join(map(json.dumps, NAMES)), len(FLAGS))


def compare(target, reference, output):
    cases = itertools.product(PATTERNS, NAMES, FLAGS)
    for case, expected, actual in zip(cases, reference, output, strict=True):
        if expected != actual:
            raise ValueError(f'{target} fnmatch{case!r} returned {chr(actual)}, expected {chr(expected)}')
    print(f'{target} matched {len(output)} calls')


def main():
    if len(set(PATTERNS)) != len(PATTERNS) or len(set(NAMES)) != len(NAMES):
        raise ValueError('Duplicate filename matching input')
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    pin = inventory('android-ndk', symbols=True)
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    with tempfile.TemporaryDirectory(prefix='ndk-fnmatch-') as scratch:
        root = Path(scratch)
        source = root / 'match.c'
        image, native = root / 'match.zx', root / 'match'
        source.write_text(program())
        reference = None
        for abi in targets.HOST:
            if {p.name: behavior.digest(p) for p in targets.archives(tools, abi)} != targets.ARCHIVES[abi]:
                raise ValueError('Unexpected NDK libraries')
            binary = targets.build(tools, abi, source, {'fnmatch'})
            output = subprocess.check_output(['unshare', '--user', '--map-current-user', '--pid', '--fork',
                                              binary], cwd=root, timeout=30)
            if reference is None:
                reference = output
            else:
                compare(abi, reference, output)
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        compare('zx', reference, subprocess.check_output([behavior.RUNNER, image], cwd=root, timeout=30))
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        compare('native', reference, subprocess.check_output([native], cwd=root, timeout=30))


if __name__ == '__main__':
    main()
