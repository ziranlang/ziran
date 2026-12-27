/* Android 9 has CLOCK_REALTIME but bionic exports timespec_get from API 29.
 * ZX uses time64_t for local timestamps on ARMv7. */
#include <time.h>
#include <time64.h>
#define localtime localtime64
#define timespec_get(ts, base) (clock_gettime(CLOCK_REALTIME, (ts)) == 0 ? (base) : 0)
