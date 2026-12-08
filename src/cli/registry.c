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

static const char *const USER_AGENT = "User-Agent: git/2.47.3 Ziran";

void percent_encode(const char *text, char *out, size_t cap) {
  size_t used = 0;
  for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
    if (used + 4 >= cap) {
      bundle_fatal("registry path is too long");
    }
    if (isalnum(*p) || *p == '_' || *p == '.' || *p == '-' || *p == '~') {
      out[used++] = (char)*p;
    } else {
      sprintf(out + used, "%%%02X", *p);
      used += 3;
    }
  }
  out[used] = 0;
}

static void base64_encode(const char *text, char *out, size_t cap) {
  static const char table[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t n = strlen(text), used = 0;
  for (size_t i = 0; i < n; i += 3) {
    unsigned v = (unsigned char)text[i] << 16;
    if (i + 1 < n) {
      v |= (unsigned char)text[i + 1] << 8;
    }
    if (i + 2 < n) {
      v |= (unsigned char)text[i + 2];
    }
    if (used + 5 >= cap) {
      bundle_fatal("credential is too long");
    }
    out[used++] = table[(v >> 18) & 63];
    out[used++] = table[(v >> 12) & 63];
    out[used++] = i + 1 < n ? table[(v >> 6) & 63] : '=';
    out[used++] = i + 2 < n ? table[v & 63] : '=';
  }
  out[used] = 0;
}

/* Token from the environment or config; never logged. */
static int registry_token(char *token, size_t cap) {
  const char *env = getenv("ZIRAN_GITEA_TOKEN");
  if (env && *env) {
    snprintf(token, cap, "%s", env);
    return 1;
  }
  const char *config = getenv("XDG_CONFIG_HOME");
  char path[4096];
  if (config && *config) {
    snprintf(path, sizeof path, "%s/ziran/registry-token", config);
  } else {
    const char *home = getenv("HOME");
    if (!home || !*home) {
      return 0;
    }
    snprintf(path, sizeof path, "%s/.config/ziran/registry-token", home);
  }
  FILE *file = fopen(path, "r");
  if (!file) {
    return 0;
  }
  char stored[512] = {0};
  size_t n = fread(stored, 1, sizeof stored - 1, file);
  fclose(file);
  stored[n] = 0;
  trim_whitespace(stored);
  if (!stored[0]) {
    return 0;
  }
  snprintf(token, cap, "%s", stored);
  return 1;
}

static void host_of(const char *registry, char *out, size_t cap) {
  const char *p = strstr(registry, "://");
  if (!p) {
    bundle_fatal("unsupported registry: %s", registry);
  }
  p += 3;
  const char *slash = strchr(p, '/');
  snprintf(out, cap, "%.*s", slash ? (int)(slash - p) : (int)strlen(p), p);
}

static char *run_capture_input(char *const argv[], const char *input) {
  int in[2], out[2];
  if (pipe(in) || pipe(out)) {
    bundle_fatal("pipe: %s", strerror(errno));
  }
  pid_t pid = fork();
  if (pid < 0) {
    bundle_fatal("cannot fork: %s", strerror(errno));
  }
  if (!pid) {
    dup2(in[0], 0);
    dup2(out[1], 1);
    close(in[0]);
    close(in[1]);
    close(out[0]);
    close(out[1]);
    execvp(argv[0], argv);
    _exit(127);
  }
  close(in[0]);
  close(out[1]);
  size_t len = strlen(input);
  const char *p = input;
  while (len) {
    ssize_t n = write(in[1], p, len);
    if (n < 0) {
      bundle_fatal("cannot feed credential helper: %s", strerror(errno));
    }
    p += n;
    len -= (size_t)n;
  }
  close(in[1]);
  size_t cap = 4096, used = 0;
  char *result = malloc(cap);
  if (!result) {
    bundle_fatal("out of memory");
  }
  for (;;) {
    if (used + 1 >= cap) {
      cap *= 2;
      result = realloc(result, cap);
      if (!result) {
        bundle_fatal("out of memory");
      }
    }
    ssize_t n = read(out[0], result + used, cap - used - 1);
    if (n < 0) {
      bundle_fatal("read: %s", strerror(errno));
    }
    if (!n) {
      break;
    }
    used += (size_t)n;
  }
  close(out[0]);
  result[used] = 0;
  int status;
  waitpid(pid, &status, 0);
  if (!WIFEXITED(status) || WEXITSTATUS(status)) {
    bundle_fatal("credential helper failed");
  }
  return result;
}

/* Token or stored Git credentials; never logged. */
void registry_auth(const char *registry, char *header, size_t cap) {
  char token[512];
  if (registry_token(token, sizeof token)) {
    snprintf(header, cap, "Authorization: token %s", token);
    return;
  }
  char host[256];
  host_of(registry, host, sizeof host);
  char input[256];
  snprintf(input, sizeof input, "protocol=https\nhost=%s\nusername=waozi\n\n", host);
  char *argv[] = {"git", "credential", "fill", NULL};
  char *filled = run_capture_input(argv, input);
  char username[256] = "waozi", password[512] = {0};
  char *line = filled;
  while (line && *line) {
    char *end = strchr(line, '\n');
    if (end) {
      *end = 0;
    }
    char *eq = strchr(line, '=');
    if (eq) {
      *eq = 0;
      if (!strcmp(line, "username")) {
        snprintf(username, sizeof username, "%s", eq + 1);
      }
      if (!strcmp(line, "password")) {
        snprintf(password, sizeof password, "%s", eq + 1);
      }
    }
    line = end ? end + 1 : NULL;
  }
  free(filled);
  if (!password[0]) {
    bundle_fatal("no stored Git credentials for %s: set ZIRAN_GITEA_TOKEN", host);
  }
  char secret[1100];
  snprintf(secret, sizeof secret, "%s:%s", username, password);
  char encoded[1500];
  base64_encode(secret, encoded, sizeof encoded);
  snprintf(header, cap, "Authorization: Basic %s", encoded);
}

char *http_get_text(const char *registry, const char *auth, const char *path) {
  char url[4096];
  snprintf(url, sizeof url, "%s%s", registry, path);
  char *argv[16];
  int n = 0;
  argv[n++] = (char *)"curl";
  argv[n++] = (char *)"-fsS";
  argv[n++] = (char *)"-L";
  argv[n++] = (char *)"--max-time";
  argv[n++] = (char *)"30";
  argv[n++] = (char *)"-H";
  argv[n++] = (char *)USER_AGENT;
  if (auth[0]) {
    argv[n++] = (char *)"-H";
    argv[n++] = (char *)auth;
  }
  argv[n++] = (char *)url;
  argv[n] = NULL;
  int status;
  char *body = pkg_capture(argv, &status, 1);
  if (status) {
    bundle_fatal("registry request failed: %s", path);
  }
  return body;
}

void http_get_file(const char *registry, const char *auth, const char *path,
                   const char *dest) {
  char url[4096];
  snprintf(url, sizeof url, "%s%s", registry, path);
  char *argv[18];
  int n = 0;
  argv[n++] = (char *)"curl";
  argv[n++] = (char *)"-fsS";
  argv[n++] = (char *)"-L";
  argv[n++] = (char *)"--max-time";
  argv[n++] = (char *)"60";
  argv[n++] = (char *)"-o";
  argv[n++] = (char *)dest;
  argv[n++] = (char *)"-H";
  argv[n++] = (char *)USER_AGENT;
  if (auth[0]) {
    argv[n++] = (char *)"-H";
    argv[n++] = (char *)auth;
  }
  argv[n++] = (char *)url;
  argv[n] = NULL;
  if (pkg_run(argv, environ)) {
    bundle_fatal("registry download failed: %s", path);
  }
}

void http_put_file(const char *registry, const char *auth, const char *path,
                   const char *file) {
  char url[4096];
  char at_file[4200];
  snprintf(url, sizeof url, "%s%s", registry, path);
  snprintf(at_file, sizeof at_file, "@%s", file);
  char *argv[20];
  int n = 0;
  argv[n++] = (char *)"curl";
  argv[n++] = (char *)"-fsS";
  argv[n++] = (char *)"-L";
  argv[n++] = (char *)"--max-time";
  argv[n++] = (char *)"60";
  argv[n++] = (char *)"-X";
  argv[n++] = (char *)"PUT";
  argv[n++] = (char *)"--data-binary";
  argv[n++] = (char *)at_file;
  argv[n++] = (char *)"-H";
  argv[n++] = (char *)USER_AGENT;
  argv[n++] = (char *)"-H";
  argv[n++] = (char *)"Content-Type: application/octet-stream";
  if (auth[0]) {
    argv[n++] = (char *)"-H";
    argv[n++] = (char *)auth;
  }
  argv[n++] = (char *)url;
  argv[n] = NULL;
  if (pkg_run(argv, environ)) {
    bundle_fatal("registry upload failed: %s", path);
  }
}

/* ---- minimal JSON helpers for the two Gitea responses we consume ---- */

const char *json_skip_space(const char *p) {
  while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
    p++;
  }
  return p;
}

static const char *json_skip_string(const char *p) {
  p++;
  while (*p && *p != '"') {
    if (*p == '\\' && p[1]) {
      p++;
    }
    p++;
  }
  return *p == '"' ? p + 1 : p;
}

const char *json_skip_value(const char *p) {
  p = json_skip_space(p);
  if (*p == '"') {
    return json_skip_string(p);
  }
  if (*p == '{' || *p == '[') {
    int depth = 0;
    while (*p) {
      p = json_skip_space(p);
      if (*p == '"') {
        p = json_skip_string(p);
        continue;
      }
      if (*p == '{' || *p == '[') {
        depth++;
      } else if (*p == '}' || *p == ']') {
        depth--;
        if (depth == 0) {
          return p + 1;
        }
      }
      p++;
    }
    return p;
  }
  while (*p && *p != ',' && *p != '}' && *p != ']') {
    p++;
  }
  return p;
}

static const char *json_decode(char *out, size_t cap, const char *p, const char *end) {
  size_t used = 0;
  while (p < end && used + 1 < cap) {
    if (*p == '\\' && p + 1 < end) {
      p++;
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
      case 'b':
        out[used++] = '\b';
        break;
      case 'f':
        out[used++] = '\f';
        break;
      case 'u': {
        if (end - p >= 5) {
          unsigned cp = 0;
          for (int i = 1; i <= 4; i++) {
            char c = p[i];
            cp = cp * 16 + (unsigned)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
          }
          if (cp < 0x80) {
            out[used++] = (char)cp;
          } else if (cp < 0x800) {
            out[used++] = (char)(0xc0 | (cp >> 6));
            out[used++] = (char)(0x80 | (cp & 63));
          } else {
            out[used++] = (char)(0xe0 | (cp >> 12));
            out[used++] = (char)(0x80 | ((cp >> 6) & 63));
            out[used++] = (char)(0x80 | (cp & 63));
          }
          p += 4;
        }
        break;
      }
      default:
        out[used++] = *p;
        break;
      }
      p++;
    } else {
      out[used++] = *p++;
    }
  }
  out[used] = 0;
  return p;
}

/* First depth-1 string member of an object. */
int json_object_string(const char *object, const char *key, char *out, size_t cap) {
  const char *p = json_skip_space(object);
  if (*p != '{') {
    return 0;
  }
  p++;
  for (;;) {
    p = json_skip_space(p);
    if (*p == '"') {
      const char *key_end = json_skip_string(p);
      char name[64];
      json_decode(name, sizeof name, p + 1, key_end - 1);
      p = json_skip_space(key_end);
      if (*p != ':') {
        return 0;
      }
      p = json_skip_space(p + 1);
      const char *value_end = json_skip_value(p);
      if (!strcmp(name, key)) {
        if (*p != '"') {
          return 0;
        }
        json_decode(out, cap, p + 1, value_end - 1);
        return 1;
      }
      p = value_end;
    } else if (*p == ',') {
      p++;
    } else if (*p == '}' || !*p) {
      return 0;
    } else {
      p++;
    }
  }
}
