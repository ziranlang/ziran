#define _GNU_SOURCE

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cli.h"

/* ---- manifest (ziran.toml) ---- */

static void toml_copy_quoted(char *out, size_t cap, const char *from, const char *to) {
  if ((size_t)(to - from) >= cap) {
    bundle_fatal("manifest value is too long");
  }
  memcpy(out, from, (size_t)(to - from));
  out[to - from] = 0;
}

static void toml_decode(char *out, size_t cap, const char *from, const char *to) {
  size_t used = 0;
  for (const char *p = from; p < to && used + 1 < cap; p++) {
    if (*p != '\\') {
      out[used++] = *p;
      continue;
    }
    if (++p >= to) {
      bundle_fatal("manifest has an unfinished escape");
    }
    switch (*p) {
    case 'n':
      out[used++] = '\n';
      break;
    case 't':
      out[used++] = '\t';
      break;
    case 'r':
      out[used++] = '\r';
      break;
    case '"':
      out[used++] = '"';
      break;
    case '\\':
      out[used++] = '\\';
      break;
    default:
      out[used++] = *p;
      break;
    }
  }
  out[used] = 0;
}

static void toml_parse(char *text, Manifest *m) {
  char section[256] = {0};
  char *line = text;
  while (line && *line) {
    char *end = strchr(line, '\n');
    if (end) {
      *end = 0;
    }
    char *hash = strchr(line, '#');
    if (hash && (hash == line || hash[-1] != '\\')) {
      /* strip trailing comments; quoted strings never contain # in practice */
      char *q = line;
      int quoted = 0;
      for (; hash > q && q < hash; q++) {
        if (*q == '"') {
          quoted = !quoted;
        }
      }
      if (!quoted) {
        *hash = 0;
      }
    }
    trim_whitespace(line);
    if (*line == '[') {
      char *close = strchr(line, ']');
      if (!close) {
        bundle_fatal("manifest has an unterminated table header");
      }
      *close = 0;
      char *p = line + 1;
      section[0] = 0;
      while (*p) {
        char segment[192];
        if (*p == '"') {
          char *close_quote = strchr(p + 1, '"');
          if (!close_quote) {
            bundle_fatal("manifest table header is unterminated");
          }
          toml_copy_quoted(segment, sizeof segment, p + 1, close_quote);
          p = close_quote + 1;
        } else {
          char *dot = strchr(p, '.');
          if (!dot) {
            dot = p + strlen(p);
          }
          toml_copy_quoted(segment, sizeof segment, p, dot);
          p = dot;
        }
        if (section[0]) {
          strncat(section, ".", sizeof section - strlen(section) - 1);
        }
        strncat(section, segment, sizeof section - strlen(section) - 1);
        if (*p == '.') {
          p++;
        } else {
          break;
        }
      }
    } else if (*line) {
      char *eq = strchr(line, '=');
      if (!eq) {
        bundle_fatal("manifest line is not a table, key or comment: %s", line);
      }
      *eq = 0;
      char key[64];
      toml_copy_quoted(key, sizeof key, line, eq);
      trim_whitespace(key);
      char *value = eq + 1;
      trim_whitespace(value);
      if (*value == '[') {
        if (strncmp(section, "modules.", 8) || strcmp(key, "files")) {
          bundle_fatal("unsupported manifest array: %s", key);
        }
        ModuleCfg *mod = manifest_module(m, section + 8);
        if (!mod) {
          if (m->nmodules >= MAX_MODULES) {
            bundle_fatal("manifest declares too many modules");
          }
          mod = &m->modules[m->nmodules++];
          snprintf(mod->id, sizeof mod->id, "%s", section + 8);
          snprintf(mod->kind, sizeof mod->kind, "app");
          check_module_id(mod->id);
        }
        char *item = value + 1;
        while (isspace((unsigned char)*item)) {
          item++;
        }
        while (*item != ']') {
          if (*item != '"') {
            bundle_fatal("manifest files need quoted paths");
          }
          char *close = item + 1;
          while (*close && *close != '"') {
            if (*close == '\\' && close[1]) {
              close++;
            }
            close++;
          }
          if (!*close) {
            bundle_fatal("manifest array is unterminated: %s", key);
          }
          char entry[4096];
          toml_decode(entry, sizeof entry, item + 1, close);
          char **files = realloc(mod->files, ((size_t)mod->nfiles + 1) * sizeof *files);
          if (!files) {
            bundle_fatal("out of memory");
          }
          mod->files = files;
          mod->files[mod->nfiles] = strdup(entry);
          if (!mod->files[mod->nfiles++]) {
            bundle_fatal("out of memory");
          }
          item = close + 1;
          while (isspace((unsigned char)*item)) {
            item++;
          }
          if (*item == ']') {
            break;
          }
          if (*item++ != ',') {
            bundle_fatal("manifest files need commas");
          }
          while (isspace((unsigned char)*item)) {
            item++;
          }
        }
        item++;
        while (isspace((unsigned char)*item)) {
          item++;
        }
        if (*item) {
          bundle_fatal("unexpected text after manifest files");
        }
        line = end ? end + 1 : NULL;
        continue;
      }
      char raw[1024];
      if (*value == '"') {
        char *close_quote = strrchr(value + 1, '"');
        if (!close_quote) {
          bundle_fatal("manifest value is unterminated: %s", key);
        }
        toml_decode(raw, sizeof raw, value + 1, close_quote);
      } else {
        toml_copy_quoted(raw, sizeof raw, value, value + strlen(value));
      }
      if (!strcmp(section, "app")) {
        if (!strcmp(key, "id")) {
          snprintf(m->app_id, sizeof m->app_id, "%s", raw);
        } else if (!strcmp(key, "source")) {
          snprintf(m->app_source, sizeof m->app_source, "%s", raw);
        }
      } else if (!strcmp(section, "registry")) {
        if (!strcmp(key, "url")) {
          snprintf(m->registry, sizeof m->registry, "%s", raw);
        }
      } else if (!strncmp(section, "modules.", 8)) {
        ModuleCfg *mod = NULL;
        const char *id = section + 8;
        for (int i = 0; i < m->nmodules; i++) {
          if (!strcmp(m->modules[i].id, id)) {
            mod = &m->modules[i];
          }
        }
        if (!mod) {
          if (m->nmodules >= MAX_MODULES) {
            bundle_fatal("manifest declares too many modules");
          }
          mod = &m->modules[m->nmodules++];
          snprintf(mod->id, sizeof mod->id, "%s", id);
          snprintf(mod->kind, sizeof mod->kind, "app");
        }
        check_module_id(mod->id);
        if (!strcmp(key, "source")) {
          snprintf(mod->source, sizeof mod->source, "%s", raw);
          mod->has_source = 1;
        } else if (!strcmp(key, "kind")) {
          snprintf(mod->kind, sizeof mod->kind, "%s", raw);
        } else if (!strcmp(key, "version")) {
          snprintf(mod->version, sizeof mod->version, "%s", raw);
        } else if (!strcmp(key, "file")) {
          snprintf(mod->file, sizeof mod->file, "%s", raw);
        }
      }
    }
    line = end ? end + 1 : NULL;
  }
}

void manifest_load(const char *path, Manifest *m) {
  memset(m, 0, sizeof *m);
  snprintf(m->registry, sizeof m->registry, "https://git.waozi.xyz");
  size_t len;
  unsigned char *data = read_file(path, &len);
  char *text = malloc(len + 1);
  if (!text) {
    bundle_fatal("out of memory");
  }
  memcpy(text, data, len);
  text[len] = 0;
  free(data);
  toml_parse(text, m);
  free(text);
}

ModuleCfg *manifest_module(Manifest *m, const char *id) {
  for (int i = 0; i < m->nmodules; i++) {
    if (!strcmp(m->modules[i].id, id)) {
      return &m->modules[i];
    }
  }
  return NULL;
}

/* ---- registry access over the curl CLI ---- */
