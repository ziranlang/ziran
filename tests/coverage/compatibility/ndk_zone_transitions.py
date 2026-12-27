"""Check 64-bit zone conversion at gaps, folds and leap days without API credit."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_targets as targets


PROGRAM = r'''#define _GNU_SOURCE 1
#include <errno.h>
#include <stdio.h>
#include <time.h>

int main(void) {
    const char *zones[] = {"EST5EDT,M3.2.0/2,M11.1.0/2", "AAA0BBB,J60,J305",
                           "AEST-10AEDT,M10.1.0,M4.1.0/3", "NPT-5:45", "ABC0:00:30", "UTC0"};
    time_t times[] = {0, 1710053999, 1710054000, 1730613599, 1730613600,
                      1709164800, 1709251200, 1719792000, -1};
    for (int i = 0; i < 6; i++) {
        timezone_t z = tzalloc(zones[i]);
        if (!z) return 1;
        for (int j = 0; j < 9; j++) {
            struct tm t = {0};
            char buf[96];
            if (!localtime_rz(z, &times[j], &t) || !strftime(buf, sizeof buf, "%F %T %z %Z", &t)) return 2;
            time_t back = mktime_z(z, &t);
            if (back != times[j]) return 3;
            printf("%s %ld %s %d\n", zones[i], (long)back, buf, t.tm_isdst);
        }
        if (i == 0) {
            for (int fold = 0; fold < 2; fold++) {
                for (int dst = -1; dst <= 1; dst++) {
                    struct tm t = {0};
                    t.tm_year = 124;
                    t.tm_mon = fold ? 10 : 2;
                    t.tm_mday = fold ? 3 : 10;
                    t.tm_hour = fold ? 1 : 2;
                    t.tm_min = 30;
                    t.tm_isdst = dst;
                    errno = 0;
                    time_t back = mktime_z(z, &t);
                    printf("%d %d %ld %d %d %d\n", fold, dst, (long)back, t.tm_isdst, t.tm_hour, errno);
                }
            }
        }
        tzfree(z);
    }
    struct tm t;
    if (!gmtime_r(&times[0], &t) || !t.tm_zone) return 4;
    puts(t.tm_zone);
    return 0;
}
'''


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    behavior.reference_inputs(tools, None, targets.X64)
    with tempfile.TemporaryDirectory(prefix='ndk-transitions-') as scratch:
        root = Path(scratch)
        source, image, native = (root / f'calls{ext}' for ext in ('.c', '.zx', ''))
        source.write_text(PROGRAM)
        calls = {'tzalloc', 'tzfree', 'localtime_rz', 'mktime_z', 'strftime', 'gmtime_r'}
        reference = targets.build(tools, targets.X64, source, calls)
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        for command in ([reference], [behavior.RUNNER, image], [native]):
            rows = subprocess.check_output(command, cwd=root, text=True, timeout=10).splitlines()
            if len(rows) != 61:
                raise ValueError(f'{command[0].name} printed {len(rows)} rows')
            if command[0] == reference:
                expected = rows
            else:
                for actual, want in zip(rows, expected, strict=True):
                    if actual != want:
                        raise ValueError(f'{command[0].name} returned {actual!r}, expected {want!r}')
            print(command[0].name, '61 calendar results')


if __name__ == '__main__':
    main()
