#ifndef BUNDLE_H
#define BUNDLE_H

#include <stddef.h>

int bundle_run(const char *path);
int bundle_run_memory(const unsigned char *bytes, size_t len);

#endif
