#ifndef MODULE_H
#define MODULE_H

#include <stddef.h>

/* Code belongs to an immutable image. An application instance owns its state. */
typedef struct {
    char *name;
    char *id;
    int app;
} ModuleImport;

typedef struct {
    char *name;
    unsigned char *code;
    size_t length;
    int arity;
    int public;
    int params;
} ModuleExport;

typedef struct {
    char *id;
    ModuleImport *imports;
    size_t import_count;
    ModuleExport *exports;
    size_t export_count;
    const char **strlit;
    int nstrlit;
} Module;

typedef struct ModuleGraph ModuleGraph;
typedef struct ModuleImage ModuleImage;

int module_read(Module *, const unsigned char *, size_t, size_t *);
void module_free(Module *);
int module_id(const char *);
ModuleGraph *module_graph_new(void);
void module_graph_free(ModuleGraph *);
int module_graph_root(ModuleGraph *, const char *);
int module_graph_map(ModuleGraph *, const char *, int app, const char *path);
int module_graph_map_memory(ModuleGraph *, const char *, int app,
                            const unsigned char *, size_t);
int module_graph_map_memory(ModuleGraph *, const char *, int app,
                            const unsigned char *, size_t);
ModuleImage *module_graph_load(ModuleGraph *, const char *, int app);
const Module *module_image_module(const ModuleImage *);
const unsigned char *module_image_bytes(const ModuleImage *, size_t *);
const ModuleExport *module_export(const Module *, const char *);
const Module *module_graph_import(ModuleGraph *, const Module *, const char *, int app);
int module_graph_link(ModuleGraph *, const Module *);
size_t module_graph_count(const ModuleGraph *);
const Module *module_graph_module(const ModuleGraph *, size_t);
const char *module_graph_error(const ModuleGraph *);

#endif
