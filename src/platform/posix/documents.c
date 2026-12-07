/* Atomic UTF-8 documents shared by Linux and Android hosts. */
#include "../../zx/runtime.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int filename(const char *name) {
  if (!*name || !strcmp(name,".") || !strcmp(name,"..")) return 0;
  for (const unsigned char *p = (const unsigned char *)name; *p; p++)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
      (*p >= '0' && *p <= '9') || *p == '.' || *p == '-' || *p == '_')) return 0;
  return 1;
}
static char *path(const char *ns, const char *name) {
  if (!filename(ns) || !filename(name)) return NULL;
  const char *base = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
  if ((!base || !*base) && (!home || !*home)) return NULL;
  size_t length = strlen(base && *base ? base : home)+strlen(ns)+strlen(name)+40;
  char *result = malloc(length);
  if (!result) return NULL;
  snprintf(result,length,base && *base ? "%s/ziran/%s/%s" : "%s/.local/share/ziran/%s/%s",base && *base ? base : home,ns,name);
  return result;
}
static ZxValue read_document(ZxRuntime *r, const char *ns, const char *name) {
  char *file = path(ns,name), *text = NULL;
  size_t used = 0;
  int ok = 0, missing = 0;
  if (file) {
    FILE *stream = fopen(file,"rb");
    if (!stream) { missing = errno == ENOENT; ok = missing; }
    else {
      size_t capacity = 4096;
      text = malloc(capacity);
      if (text) {
        for (;;) {
          size_t count = fread(text+used,1,capacity-used-1,stream);
          used += count;
          if (ferror(stream)) break;
          if (feof(stream)) { text[used] = 0; ok = 1; break; }
          if (capacity > SIZE_MAX/2) break;
          capacity *= 2;
          char *grown = realloc(text,capacity);
          if (!grown) break;
          text = grown;
        }
      }
      if (fclose(stream)) ok = 0;
    }
  }
  ZxValue keys[] = {zx_utf8(r,"ok"),zx_utf8(r,"missing"),zx_utf8(r,"text")};
  ZxValue value = zx_utf8_bytes(r,ok && text ? text : "",ok && text ? used : 0);
  // Invalid bytes must not silently change a persisted document on the next write.
  if (ok && text) {
    size_t length;char *encoded = zx_to_utf8_bytes(r,value,&length);
    if (length != used || memcmp(encoded,text,used)) {ok = 0;value = zx_utf8(r,"");}
    free(encoded);
  }
  ZxValue values[] = {zx_boolean(ok),zx_boolean(missing),value};
  ZxValue result = zx_object(r,keys,values,3);
  free(file); free(text);
  return result;
}
static int write_document(ZxRuntime *r, const char *ns, const char *name, const char *text, size_t length) {
  (void)r;
  char *file = path(ns,name);
  if (!file) return 0;
  int ok = 0, fd = -1;
  char *temporary = malloc(strlen(file)+12);
  if (!temporary) goto done;
  *temporary = 0;
  for (char *p = file+1; *p; p++) {
    if (*p != '/') continue;
    *p = 0;
    int bad = mkdir(file,0700) && errno != EEXIST;
    *p = '/';
    if (bad) goto done;
  }
  sprintf(temporary,"%s.XXXXXX",file);
  fd = mkstemp(temporary);
  if (fd < 0) goto done;
  size_t used = 0;
  while (used < length) {
    ssize_t count = write(fd,text+used,length-used);
    if (count < 0 && errno == EINTR) continue;
    if (count <= 0) goto done;
    used += (size_t)count;
  }
  if (fsync(fd)) goto done;
  if (close(fd)) { fd = -1; goto done; }
  fd = -1;
  if (rename(temporary,file)) goto done;
  char *slash = strrchr(file,'/');
  *slash = 0;
  int directory = open(file,O_RDONLY | O_DIRECTORY);
  *slash = '/';
  if (directory < 0) goto done;
  ok = fsync(directory) == 0;
  close(directory);
done:
  if (fd >= 0) close(fd);
  if (temporary) { if (*temporary) unlink(temporary); free(temporary); }
  free(file);
  return ok;
}
void zx_documents_prepare(ZxRuntime *r) {
  r->read_document = read_document;
  r->write_document = write_document;
}
