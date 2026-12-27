"""Compare Android built-in accounts across all four local executors."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
from ndk_children import observe
import ndk_targets as targets


PROGRAM = r'''#include <stdio.h>
#include <pwd.h>
#include <grp.h>
#include <string.h>

int main(void) {
    setpwent();
    setgrent();
    for (int i = 0; i < 117; i++) {
        struct passwd *p = getpwent();
        struct group *g = getgrent();
        if (!p || !g || p->pw_uid != g->gr_gid || strcmp(p->pw_name, g->gr_name)) return 20;
        printf("%s %u %u %s %s %s\n", p->pw_name, (unsigned)p->pw_uid, (unsigned)p->pw_gid,
               p->pw_dir, g->gr_name, g->gr_mem[0]);
        unsigned id = p->pw_uid;
        struct passwd record, *r;
        struct group item, *h;
        char u[256], v[256];
        if (getpwnam_r(p->pw_name, &record, u, sizeof u, &r) || !r || r->pw_uid != id) return 21;
        if (getgrnam_r(g->gr_name, &item, v, sizeof v, &h) || !h || h->gr_gid != id) return 22;
        if (strcmp(r->pw_name, h->gr_name)) return 23;
    }
    endpwent();
    endgrent();
    return 0;
}
'''


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    with tempfile.TemporaryDirectory(prefix='ndk-accounts-') as scratch:
        root = Path(scratch)
        source = root / 'calls.c'
        source.write_text(PROGRAM)
        commands = {}
        for abi in targets.HOST:
            behavior.reference_inputs(tools, None, abi)
            calls = {'getpwnam_r', 'getgrnam_r', 'getpwent', 'getgrent'}
            commands[abi] = [targets.build(tools, abi, source, calls)]
        image = root / 'calls.zx'
        native = root / 'calls'
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        commands.update(zx=[behavior.RUNNER, image], native=[native])
        outputs = [subprocess.check_output(cmd, cwd=root, timeout=10).splitlines() for cmd in commands.values()]
        if len(outputs[0]) != 117 or not outputs[0][-1].startswith(b'overflowuid 65534 '):
            raise ValueError('Unexpected Android account table boundary')
        for index, rows in enumerate(zip(*outputs, strict=True)):
            if len(set(rows)) != 1:
                raise ValueError(f'Built-in account {index} differs: {dict(zip(commands, rows))}')
        print('117 built-in users and groups matched both x86 Bionic targets, ZX and native')


if __name__ == '__main__':
    observe(main)
