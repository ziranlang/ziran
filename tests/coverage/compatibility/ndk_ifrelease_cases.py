"""Observe each real free, keeping network details out of the results."""


def declarations():
    yield '''#include <stdint.h>
#ifdef __BIONIC__
extern void __real_free(void *);
#else
#define __real_free free
#endif

/* Store addresses as integers before release. Never read a released object. */
static uintptr_t *expected;
static size_t remaining;
static int watching, unexpected;
void __wrap_free(void *ptr) {
    if (watching && ptr) {
        size_t i = 0;
        while (i < remaining && expected[i] != (uintptr_t)ptr) i++;
        if (i == remaining) unexpected = 1;
        else {
            remaining--;
            expected[i] = expected[remaining];
        }
    }
    __real_free(ptr);
}
#ifndef __BIONIC__
#define free __wrap_free
#endif
#include <net/if.h>
#include <ifaddrs.h>
#ifndef __BIONIC__
#undef free
#endif

static int begin_release(size_t count) {
    expected = count ? calloc(count, sizeof *expected) : NULL;
    remaining = count;
    unexpected = 0;
    return !count || expected != NULL;
}
static int end_release(int saved) {
    watching = 0;
    int matched = errno == saved && !remaining && !unexpected;
    free(expected);
    expected = NULL;
    return matched;
}

/* The pinned Bionic archive owns each node and each index name separately.
 * The image packs the complete snapshot in one allocation. */
static int release_addresses(struct ifaddrs *list, int saved) {
    size_t count = 0;
#ifdef __BIONIC__
    for (struct ifaddrs *p = list; p; p = p->ifa_next) count++;
#else
    count = list != NULL;
#endif
    if (!begin_release(count)) return 0;
    struct ifaddrs *p = list;
    for (size_t i = 0; i < count; i++) {
        expected[i] = (uintptr_t)p;
        p = p->ifa_next;
    }
    errno = saved;
    watching = 1;
    freeifaddrs(list);
    return end_release(saved);
}
static int release_names(struct if_nameindex *list, int saved) {
    size_t count = list != NULL;
#ifdef __BIONIC__
    if (list) {
        for (size_t i = 0; list[i].if_name; i++) count++;
    }
#endif
    if (!begin_release(count)) return 0;
    if (list) expected[0] = (uintptr_t)list;
    for (size_t i = 1; i < count; i++) expected[i] = (uintptr_t)list[i-1].if_name;
    errno = saved;
    watching = 1;
    if_freenameindex(list);
    return end_release(saved);
}
static int live_addresses(struct ifaddrs *list) {
    int found = 0;
    for (struct ifaddrs *p = list; p; p = p->ifa_next) {
        if (!p->ifa_name || !*p->ifa_name) return 0;
        if (!strcmp(p->ifa_name, "lo") && (p->ifa_flags & IFF_LOOPBACK)) found = 1;
    }
    return found;
}
static int live_names(struct if_nameindex *list) {
    int found = 0;
    size_t i = 0;
    for (; list[i].if_name; i++) {
        if (!list[i].if_index || !*list[i].if_name) return 0;
        if (!strcmp(list[i].if_name, "lo")) found = 1;
    }
    return found && !list[i].if_index;
}'''


def snapshot(kind, var):
    if kind == 'addresses':
        return f'struct ifaddrs *{var} = NULL; if (getifaddrs(&{var}) || !{var}) return 40;'
    return f'struct if_nameindex *{var} = if_nameindex(); if (!{var}) return 41;'


def checks():
    for name, kind, other in [('if_freenameindex', 'names', 'addresses'),
                              ('freeifaddrs', 'addresses', 'names')]:
        yield name, 'null list with a live snapshot', f'''
            {snapshot(kind, 'a')}
            ok = release_{kind}(NULL, EDOM) && live_{kind}(a);
            if (!release_{kind}(a, EINTR)) ok = 0;'''
        for saved in ('0', 'EDOM', 'EINTR'):
            yield name, 'all allocations exactly once with errno ' + saved, f'''
                {snapshot(kind, 'a')}
                ok = live_{kind}(a);
                if (!release_{kind}(a, {saved})) ok = 0;'''
        for survivor in (kind, other):
            for first in (True, False):
                a, b = (snapshot(kind, 'a'), snapshot(survivor, 'b'))
                order = 'older' if first else 'newer'
                yield name, f'free {order} list while {survivor} remain live', f'''
                    {a if first else b}
                    {b if first else a}
                    ok = live_{kind}(a) && live_{survivor}(b);
                    if (!release_{kind}(a, EDOM) || !live_{survivor}(b)) return 42;
                    if (!release_{survivor}(b, EINVAL)) ok = 0;'''
