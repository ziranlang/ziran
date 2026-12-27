"""Check timezone object and process state against the pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_io
import ndk_zones


class SeasonalDifference:
    """Track the reference disagreement outside the shared benchmark program."""

    @staticmethod
    def declarations():
        yield '#include <time.h>'

    @staticmethod
    def checks():
        yield 'localtime_rz', '2024-07-01 explicit US daylight rule', '''
            timezone_t z=tzalloc("EST5EDT,M3.2.0/2,M11.1.0/2");
            time_t t=1719792000; struct tm out;
            if (z && localtime_rz(z,&t,&out) && out.tm_zone) {
#ifdef __LP64__
                ok=out.tm_isdst==1 && out.tm_gmtoff==-14400 && !strcmp(out.tm_zone,"EDT");
#else
                ok=out.tm_isdst==0 && out.tm_gmtoff==-18000 && !strcmp(out.tm_zone,"EST");
#endif
            }
            tzfree(z);'''

    @classmethod
    def groups(cls):
        return ndk_io.groups((cls,))

    @classmethod
    def program(cls):
        return ndk_io.program((cls,))

    @classmethod
    def parse(cls, text):
        return ndk_io.parse(text, (cls,))


def main():
    verify(ndk_zones)
    print('Separate seasonal difference, reference only', flush=True)
    verify(SeasonalDifference)


if __name__ == '__main__':
    observe(main)
