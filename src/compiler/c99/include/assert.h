#ifndef ZIRAN_ASSERT_H
#define ZIRAN_ASSERT_H

void __c_assert_fail(const char *expr, const char *file, int line);

#ifdef NDEBUG
#define assert(ignore) ((void)0)
#else
#define assert(e) ((e) ? (void)0 : __c_assert_fail(#e, __FILE__, __LINE__))
#endif

#endif
