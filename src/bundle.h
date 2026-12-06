#ifndef BUNDLE_H
#define BUNDLE_H

#include <stddef.h>

struct ModuleGraph;
struct DataOps;

int bundle_run(const char *path);
int bundle_run_memory(const unsigned char *bytes, size_t len);
int bundle_app_run(struct ModuleGraph *graph, const unsigned char *bytes, size_t len,
                   const struct DataOps *ops, const char *data_root);

#endif
