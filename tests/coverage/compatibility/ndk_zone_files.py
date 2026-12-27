"""Compare named TZif projections with zoneinfo without Android API credit."""

from datetime import datetime
from pathlib import Path
import subprocess
import tempfile
from zoneinfo import ZoneInfo

import ndk_behavior as behavior


ZONES = ('America/New_York', 'Australia/Sydney', 'Europe/Berlin', 'Asia/Kathmandu', 'UTC')
TIMES = (0, 1704067200, 1710053999, 1710054000, 1719792000, 1730613599, 1730613600,
         2147483648, 2524608000, 2540246400)
PROGRAM = r'''#define _GNU_SOURCE 1
#include <stdio.h>
#include <time.h>
int main(void) {
    const char *zones[]={ZONES};
    time_t times[]={TIMES};
    for (unsigned i=0;i<sizeof zones/sizeof zones[0];i++) {
        timezone_t z=tzalloc(zones[i]);
        if (!z) return 1;
        for (unsigned j=0;j<sizeof times/sizeof times[0];j++) {
            struct tm t={0};
            char buf[96];
            if (!localtime_rz(z,&times[j],&t) || !strftime(buf,sizeof buf,"%F %T %z %Z",&t)) return 2;
            time_t back=mktime_z(z,&t);
            printf("%s %ld %s %d\n",zones[i],(long)back,buf,t.tm_isdst);
        }
        tzfree(z);
    }
    return 0;
}'''.replace('ZONES', ','.join(f'"{name}"' for name in ZONES)).replace('TIMES', ','.join(map(str, TIMES)))


def main():
    expected = []
    for name in ZONES:
        zone = ZoneInfo(name)
        for timestamp in TIMES:
            time = datetime.fromtimestamp(timestamp, zone)
            expected.append(f'{name} {timestamp} {time:%Y-%m-%d %H:%M:%S %z %Z} {int(bool(time.dst()))}')
    with tempfile.TemporaryDirectory(prefix='ndk-tzif-') as scratch:
        root = Path(scratch)
        source, image, native = (root / f'calls{ext}' for ext in ('.c', '.zx', ''))
        source.write_text(PROGRAM)
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        for command in ([behavior.RUNNER, image], [native]):
            rows = subprocess.check_output(command, cwd=root, text=True, timeout=10).splitlines()
            for actual, want in zip(rows, expected, strict=True):
                if actual != want:
                    raise ValueError(f'{command[0].name} returned {actual!r}, expected {want!r}')
            print(command[0].name, len(rows), 'named timezone results')


if __name__ == '__main__':
    main()
