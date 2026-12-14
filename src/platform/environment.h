#ifndef ZIRAN_PLATFORM_ENVIRONMENT_H
#define ZIRAN_PLATFORM_ENVIRONMENT_H
/* Return a malloc-owned UTF-8 value, or NULL for an unset variable. */
char *host_environment(const char *name);
#endif
