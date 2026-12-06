#ifndef ZIRAN_PROJECT_TOOL_H
#define ZIRAN_PROJECT_TOOL_H
#include "package.h"
#include <stddef.h>
#include <stdint.h>

#define IMAGE_LIMIT (16u * 1024u * 1024u)
#define MAX_MODULES 64
#define MAX_DEPS 64

typedef struct {
  char *data;
  size_t len, cap;
} Buf;

typedef struct {
  char id[BUNDLE_MAX_APP_ID];
  int app;
} Dependency;

typedef struct {
  char id[BUNDLE_MAX_APP_ID];
  char source[4096];
  char kind[16];
  char version[64];
  char file[256];
  char **files;
  int nfiles;
  int has_source;
} ModuleCfg;

typedef struct {
  char app_id[BUNDLE_MAX_APP_ID];
  char app_source[4096];
  char directory[4096];
  char registry[512];
  ModuleCfg modules[MAX_MODULES];
  int nmodules;
} Manifest;

typedef struct {
  char id[BUNDLE_MAX_APP_ID];
  char kind[16];
  char path[4096];
  char sha256[65];
  char version[64];
} ImageInfo;

typedef struct {
  Manifest *manifest;
  char registry[512];
  char cache[4096];
  char auth[1600];
  ImageInfo images[MAX_MODULES];
  int nimages;
  char resolving[MAX_MODULES][BUNDLE_MAX_APP_ID];
  int nresolving;
} Resolver;

void trim_whitespace(char *text);
void bundle_fatal(const char *fmt, ...);
void buf_add(Buf *b, const char *text, size_t len);
void buf_puts(Buf *b, const char *text);
void buf_printf(Buf *b, const char *fmt, ...);
void sha256_hex(const unsigned char *data, size_t len, char out[65]);
void check_module_id(const char *id);
int parse_image_prefix(const unsigned char *data, size_t len,
                       const char *expected, int want_app, Dependency *deps,
                       int *ndeps);
unsigned char *read_file(const char *path, size_t *len_out);
void atomic_write(const char *path, const unsigned char *data, size_t len);
void manifest_load(const char *path, Manifest *m);
ModuleCfg *manifest_module(Manifest *m, const char *id);
void percent_encode(const char *text, char *out, size_t cap);
void registry_auth(const char *registry, char *header, size_t cap);
char *http_get_text(const char *registry, const char *auth, const char *path);
void http_get_file(const char *registry, const char *auth, const char *path,
                   const char *dest);
void http_put_file(const char *registry, const char *auth, const char *path,
                   const char *file);
const char *json_skip_space(const char *p);
const char *json_skip_value(const char *p);
int json_object_string(const char *object, const char *key, char *out,
                       size_t cap);
ImageInfo *resolver_find(Resolver *r, const char *id);
void resolve_image(Resolver *r, const char *identity, int kind);
void resolver_add_root(Manifest *m, const char *id, const char *source);
void write_graph(Resolver *r, const char *root, const char *out);
void resolver_setup(Resolver *r, Manifest *m);
int publish_manifest(Manifest *m, const char *version);
void stage_assets(Resolver *r, const char *root, const char *out);
#endif
