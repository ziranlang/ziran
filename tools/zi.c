#define _GNU_SOURCE

/* Module graph builder, Gitea registry resolver and publisher.
 * Commands: build, run, web, android-assets, publish, fetch. */

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "pkg.h"

#define IMAGE_LIMIT (16u * 1024u * 1024u)
#define MAX_MODULES 64
#define MAX_DEPS 64

void bundle_fatal(const char *fmt, ...) {
    va_list ap;
    fputs("zi: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

/* ---- growing text buffer ---- */

typedef struct {
    char *data;
    size_t len, cap;
} Buf;

static void buf_grow(Buf *b, size_t extra) {
    if (b->len + extra + 1 <= b->cap) return;
    while (b->cap < b->len + extra + 1) b->cap = b->cap ? b->cap * 2 : 4096;
    b->data = realloc(b->data, b->cap);
    if (!b->data) bundle_fatal("out of memory");
}

static void buf_add(Buf *b, const char *text, size_t len) {
    buf_grow(b, len);
    memcpy(b->data + b->len, text, len);
    b->len += len;
    b->data[b->len] = 0;
}

static void buf_puts(Buf *b, const char *text) { buf_add(b, text, strlen(text)); }

static void buf_printf(Buf *b, const char *fmt, ...) {
    va_list ap;
    char stack[1024];
    va_start(ap, fmt);
    int n = vsnprintf(stack, sizeof stack, fmt, ap);
    va_end(ap);
    if (n < 0) bundle_fatal("format error");
    if ((size_t)n < sizeof stack) {
        buf_add(b, stack, (size_t)n);
        return;
    }
    char *heap = malloc((size_t)n + 1);
    if (!heap) bundle_fatal("out of memory");
    va_start(ap, fmt);
    vsnprintf(heap, (size_t)n + 1, fmt, ap);
    va_end(ap);
    buf_add(b, heap, (size_t)n);
    free(heap);
}

/* ---- SHA-256 (cache identity) ---- */

typedef struct {
    uint32_t state[8];
    unsigned long long bits;
    unsigned char block[64];
    size_t used;
} Sha256;

static uint32_t sha_ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha_compress(Sha256 *s, const unsigned char *p) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1,
        0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
        0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
        0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
        0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
        0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((unsigned long)p[i * 4] << 24) | (p[i * 4 + 1] << 16) |
               (p[i * 4 + 2] << 8) | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        unsigned long s0 = sha_ror(w[i - 15], 7) ^ sha_ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        unsigned long s1 = sha_ror(w[i - 2], 17) ^ sha_ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = s->state[0], b = s->state[1], c = s->state[2], d = s->state[3];
    uint32_t e = s->state[4], f = s->state[5], g = s->state[6], h = s->state[7];
    for (int i = 0; i < 64; i++) {
        unsigned long s1 = sha_ror(e, 6) ^ sha_ror(e, 11) ^ sha_ror(e, 25);
        unsigned long ch = (e & f) ^ (~e & g);
        unsigned long t1 = h + s1 + ch + k[i] + w[i];
        unsigned long s0 = sha_ror(a, 2) ^ sha_ror(a, 13) ^ sha_ror(a, 22);
        unsigned long maj = (a & b) ^ (a & c) ^ (b & c);
        unsigned long t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    s->state[0] += a; s->state[1] += b; s->state[2] += c; s->state[3] += d;
    s->state[4] += e; s->state[5] += f; s->state[6] += g; s->state[7] += h;
}

static void sha256_init(Sha256 *s) {
    static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->state, iv, sizeof iv);
    s->bits = 0;
    s->used = 0;
}

static void sha256_update(Sha256 *s, const unsigned char *data, size_t len) {
    s->bits += (unsigned long long)len * 8;
    while (len) {
        size_t take = 64 - s->used;
        if (take > len) take = len;
        memcpy(s->block + s->used, data, take);
        s->used += take;
        data += take;
        len -= take;
        if (s->used == 64) {
            sha_compress(s, s->block);
            s->used = 0;
        }
    }
}

static void sha256_final(Sha256 *s, unsigned char out[32]) {
    unsigned long long bits = s->bits;
    unsigned char pad = 0x80;
    sha256_update(s, &pad, 1);
    s->bits = bits;
    unsigned char zero = 0;
    while (s->used != 56) sha256_update(s, &zero, 1);
    unsigned char tail[8];
    for (int i = 0; i < 8; i++) tail[i] = (unsigned char)(bits >> (56 - i * 8));
    sha256_update(s, tail, 8);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (unsigned char)(s->state[i] >> 24);
        out[i * 4 + 1] = (unsigned char)(s->state[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(s->state[i] >> 8);
        out[i * 4 + 3] = (unsigned char)s->state[i];
    }
}

static void sha256_hex(const unsigned char *data, size_t len, char out[65]) {
    Sha256 s;
    sha256_init(&s);
    sha256_update(&s, data, len);
    unsigned char digest[32];
    sha256_final(&s, digest);
    for (int i = 0; i < 32; i++) sprintf(out + i * 2, "%02x", digest[i]);
}

/* ---- module IDs and shared image prefixes ---- */

static void check_module_id(const char *id) {
    const char *segment = id;
    int chars = 0;
    for (const char *p = id;; p++) {
        if (*p == '/' || !*p) {
            if (!chars || (chars == 1 && segment[0] == '.') ||
                (chars == 2 && segment[0] == '.' && segment[1] == '.'))
                bundle_fatal("invalid module ID: %s", id);
            if (!*p) break;
            segment = p + 1;
            chars = 0;
            continue;
        }
        if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '.' || *p == '-'))
            bundle_fatal("invalid module ID: %s", id);
        chars++;
    }
}

typedef struct {
    char id[BUNDLE_MAX_APP_ID];
    int app;
} Dependency;

static const unsigned char *take_bytes(const unsigned char **at, const unsigned char *end,
                                       size_t count, const char *expected) {
    if ((size_t)(end - *at) < count) bundle_fatal("%s: truncated image", expected);
    const unsigned char *value = *at;
    *at += count;
    return value;
}

static void take_string(const unsigned char **at, const unsigned char *end, const char *expected,
                        char *out, size_t cap) {
    const unsigned char *len = take_bytes(at, end, 2, expected);
    size_t n = (size_t)len[0] | ((size_t)len[1] << 8);
    const unsigned char *raw = take_bytes(at, end, n, expected);
    if (n >= cap) bundle_fatal("%s: image string is too long", expected);
    memcpy(out, raw, n);
    out[n] = 0;
    check_module_id(out);
}

/* Read only the shared image metadata prefix; native hosts decode views. */
static int parse_image_prefix(const unsigned char *data, size_t len, const char *expected,
                              int want_app, Dependency *deps, int *ndeps) {
    const unsigned char header_app[8] = {'Z', 'I', 'R', '1', 3, 0, 0, 0};
    const unsigned char header_lib[8] = {'A', 'O', '0', '1', 1, 0, 0, 0};
    if (len > IMAGE_LIMIT) bundle_fatal("%s: image exceeds the 16 MiB registry limit", expected);
    if (len < 8 || memcmp(data, want_app ? header_app : header_lib, 8))
        bundle_fatal("%s: unsupported %s image", expected, want_app ? "app" : "library");
    const unsigned char *at = data + 8, *end = data + len;
    if (*take_bytes(&at, end, 1, expected) != 0x0b) bundle_fatal("%s: image identity mismatch", expected);
    char identity[BUNDLE_MAX_APP_ID];
    take_string(&at, end, expected, identity, sizeof identity);
    if (strcmp(identity, expected)) bundle_fatal("%s: image identity mismatch", expected);
    *ndeps = 0;
    while (at < end && (*at == 0x0c || *at == 0x0d)) {
        int tag = *take_bytes(&at, end, 1, expected);
        if (tag == 0x0c) {
            int app = *take_bytes(&at, end, 1, expected);
            char alias[BUNDLE_MAX_APP_ID], ref[BUNDLE_MAX_APP_ID];
            take_string(&at, end, expected, alias, sizeof alias);
            take_string(&at, end, expected, ref, sizeof ref);
            /* `ziran` is the runtime-provided built-in namespace. */
            if (!strcmp(ref, "ziran")) continue;
            if (app != 0 && app != 1 && app != 2) bundle_fatal("%s: invalid import", expected);
            for (int i = 0; i < *ndeps; i++)
                if (!strcmp(deps[i].id, alias)) bundle_fatal("%s: invalid import", expected);
            if (*ndeps >= MAX_DEPS) bundle_fatal("%s: too many imports", expected);
            snprintf(deps[*ndeps].id, sizeof deps[*ndeps].id, "%s", ref);
            deps[*ndeps].app = app;
            (*ndeps)++;
        } else {
            char name[BUNDLE_MAX_APP_ID];
            take_string(&at, end, expected, name, sizeof name);
            int kind = *take_bytes(&at, end, 1, expected);
            if (kind != 0 && kind != 1) bundle_fatal("%s: invalid export", expected);
            int nargs = *take_bytes(&at, end, 1, expected);
            (void)nargs;
            const unsigned char *len = take_bytes(&at, end, 2, expected);
            size_t code = (size_t)len[0] | ((size_t)len[1] << 8);
            take_bytes(&at, end, code, expected);
        }
    }
    if (at >= end) bundle_fatal("%s: invalid image body", expected);
    if (!want_app && !(end - at == 1 && at[0] == 0xff)) bundle_fatal("%s: invalid image body", expected);
    return 0;
}

static unsigned char *read_file(const char *path, size_t *len_out) {
    FILE *file = fopen(path, "rb");
    if (!file) bundle_fatal("%s: %s", path, strerror(errno));
    size_t cap = 1 << 20, len = 0;
    unsigned char *data = malloc(cap);
    if (!data) bundle_fatal("out of memory");
    for (;;) {
        if (len == cap) {
            cap *= 2;
            data = realloc(data, cap);
            if (!data) bundle_fatal("out of memory");
        }
        size_t got = fread(data + len, 1, cap - len, file);
        len += got;
        if (got == 0) break;
    }
    int bad = ferror(file);
    fclose(file);
    if (bad) bundle_fatal("%s: read error", path);
    if (len > IMAGE_LIMIT) bundle_fatal("%s: image exceeds the 16 MiB registry limit", path);
    *len_out = len;
    return data;
}

static void atomic_write(const char *path, const unsigned char *data, size_t len) {
    char dir[4096], base[4096];
    const char *slash = strrchr(path, '/');
    if (!slash) {
        snprintf(dir, sizeof dir, ".");
        snprintf(base, sizeof base, "%s", path);
    } else {
        snprintf(dir, sizeof dir, "%.*s", (int)(slash - path), path);
        snprintf(base, sizeof base, "%s", slash + 1);
    }
    pkg_mkdir_p(dir);
    char pattern[4200];
    snprintf(pattern, sizeof pattern, "%s/.%s.tmpXXXXXX", dir, base);
    int fd = mkstemp(pattern);
    if (fd < 0) bundle_fatal("cannot create %s: %s", path, strerror(errno));
    size_t written = 0;
    while (written < len) {
        ssize_t n = write(fd, data + written, len - written);
        if (n < 0) bundle_fatal("cannot write %s: %s", path, strerror(errno));
        written += (size_t)n;
    }
    close(fd);
    if (rename(pattern, path)) bundle_fatal("cannot finalize %s: %s", path, strerror(errno));
}

/* ---- manifest (ziran.toml) ---- */

typedef struct {
    char id[BUNDLE_MAX_APP_ID];
    char source[4096];
    char kind[16];
    char version[64];
    char file[256];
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

static void toml_trim(char *text) {
    size_t n = strlen(text);
    while (n && (text[n - 1] == ' ' || text[n - 1] == '\t' || text[n - 1] == '\r' ||
                 text[n - 1] == '\n'))
        text[--n] = 0;
    char *start = text;
    while (*start == ' ' || *start == '\t') start++;
    if (start != text) memmove(text, start, strlen(start) + 1);
}

static void toml_copy_quoted(char *out, size_t cap, const char *from, const char *to) {
    if ((size_t)(to - from) >= cap) bundle_fatal("manifest value is too long");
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
        if (++p >= to) bundle_fatal("manifest has an unfinished escape");
        switch (*p) {
        case 'n': out[used++] = '\n'; break;
        case 't': out[used++] = '\t'; break;
        case 'r': out[used++] = '\r'; break;
        case '"': out[used++] = '"'; break;
        case '\\': out[used++] = '\\'; break;
        default: out[used++] = *p; break;
        }
    }
    out[used] = 0;
}

static void toml_parse(char *text, Manifest *m) {
    char section[256] = {0};
    char *line = text;
    while (line && *line) {
        char *end = strchr(line, '\n');
        if (end) *end = 0;
        char *hash = strchr(line, '#');
        if (hash && (hash == line || hash[-1] != '\\')) {
            /* strip trailing comments; quoted strings never contain # in practice */
            char *q = line;
            int quoted = 0;
            for (; hash > q && q < hash; q++)
                if (*q == '"') quoted = !quoted;
            if (!quoted) *hash = 0;
        }
        toml_trim(line);
        if (*line == '[') {
            char *close = strchr(line, ']');
            if (!close) bundle_fatal("manifest has an unterminated table header");
            *close = 0;
            char *p = line + 1;
            section[0] = 0;
            while (*p) {
                char segment[192];
                if (*p == '"') {
                    char *close_quote = strchr(p + 1, '"');
                    if (!close_quote) bundle_fatal("manifest table header is unterminated");
                    toml_copy_quoted(segment, sizeof segment, p + 1, close_quote);
                    p = close_quote + 1;
                } else {
                    char *dot = strchr(p, '.');
                    if (!dot) dot = p + strlen(p);
                    toml_copy_quoted(segment, sizeof segment, p, dot);
                    p = dot;
                }
                if (section[0]) strncat(section, ".", sizeof section - strlen(section) - 1);
                strncat(section, segment, sizeof section - strlen(section) - 1);
                if (*p == '.') p++;
                else break;
            }
        } else if (*line) {
            char *eq = strchr(line, '=');
            if (!eq) bundle_fatal("manifest line is not a table, key or comment: %s", line);
            *eq = 0;
            char key[64];
            toml_copy_quoted(key, sizeof key, line, eq);
            toml_trim(key);
            char *value = eq + 1;
            toml_trim(value);
            char raw[1024];
            if (*value == '"') {
                char *close_quote = strrchr(value + 1, '"');
                if (!close_quote) bundle_fatal("manifest value is unterminated: %s", key);
                toml_decode(raw, sizeof raw, value + 1, close_quote);
            } else {
                toml_copy_quoted(raw, sizeof raw, value, value + strlen(value));
            }
            if (!strcmp(section, "app")) {
                if (!strcmp(key, "id")) snprintf(m->app_id, sizeof m->app_id, "%s", raw);
                else if (!strcmp(key, "source")) snprintf(m->app_source, sizeof m->app_source, "%s", raw);
            } else if (!strcmp(section, "registry")) {
                if (!strcmp(key, "url")) snprintf(m->registry, sizeof m->registry, "%s", raw);
            } else if (!strncmp(section, "modules.", 8)) {
                ModuleCfg *mod = NULL;
                const char *id = section + 8;
                for (int i = 0; i < m->nmodules; i++)
                    if (!strcmp(m->modules[i].id, id)) mod = &m->modules[i];
                if (!mod) {
                    if (m->nmodules >= MAX_MODULES) bundle_fatal("manifest declares too many modules");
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

static void manifest_load(const char *path, Manifest *m) {
    memset(m, 0, sizeof *m);
    snprintf(m->registry, sizeof m->registry, "https://git.waozi.xyz");
    size_t len;
    unsigned char *data = read_file(path, &len);
    char *text = malloc(len + 1);
    if (!text) bundle_fatal("out of memory");
    memcpy(text, data, len);
    text[len] = 0;
    free(data);
    toml_parse(text, m);
    free(text);
}

static ModuleCfg *manifest_module(Manifest *m, const char *id) {
    for (int i = 0; i < m->nmodules; i++)
        if (!strcmp(m->modules[i].id, id)) return &m->modules[i];
    return NULL;
}

/* ---- registry access over the curl CLI ---- */

static const char *const USER_AGENT = "User-Agent: git/2.47.3 Ziran";

static void percent_encode(const char *text, char *out, size_t cap) {
    size_t used = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (used + 4 >= cap) bundle_fatal("registry path is too long");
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
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t n = strlen(text), used = 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned char)text[i] << 16;
        if (i + 1 < n) v |= (unsigned char)text[i + 1] << 8;
        if (i + 2 < n) v |= (unsigned char)text[i + 2];
        if (used + 5 >= cap) bundle_fatal("credential is too long");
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
    if (config && *config) snprintf(path, sizeof path, "%s/ziran/registry-token", config);
    else {
        const char *home = getenv("HOME");
        if (!home || !*home) return 0;
        snprintf(path, sizeof path, "%s/.config/ziran/registry-token", home);
    }
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    char stored[512] = {0};
    size_t n = fread(stored, 1, sizeof stored - 1, file);
    fclose(file);
    stored[n] = 0;
    toml_trim(stored);
    if (!stored[0]) return 0;
    snprintf(token, cap, "%s", stored);
    return 1;
}

static void host_of(const char *registry, char *out, size_t cap) {
    const char *p = strstr(registry, "://");
    if (!p) bundle_fatal("unsupported registry: %s", registry);
    p += 3;
    const char *slash = strchr(p, '/');
    snprintf(out, cap, "%.*s", slash ? (int)(slash - p) : (int)strlen(p), p);
}

static char *run_capture_input(char *const argv[], const char *input) {
    int in[2], out[2];
    if (pipe(in) || pipe(out)) bundle_fatal("pipe: %s", strerror(errno));
    pid_t pid = fork();
    if (pid < 0) bundle_fatal("cannot fork: %s", strerror(errno));
    if (!pid) {
        dup2(in[0], 0);
        dup2(out[1], 1);
        close(in[0]); close(in[1]); close(out[0]); close(out[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    size_t len = strlen(input);
    const char *p = input;
    while (len) {
        ssize_t n = write(in[1], p, len);
        if (n < 0) bundle_fatal("cannot feed credential helper: %s", strerror(errno));
        p += n;
        len -= (size_t)n;
    }
    close(in[1]);
    size_t cap = 4096, used = 0;
    char *result = malloc(cap);
    if (!result) bundle_fatal("out of memory");
    for (;;) {
        if (used + 1 >= cap) {
            cap *= 2;
            result = realloc(result, cap);
            if (!result) bundle_fatal("out of memory");
        }
        ssize_t n = read(out[0], result + used, cap - used - 1);
        if (n < 0) bundle_fatal("read: %s", strerror(errno));
        if (!n) break;
        used += (size_t)n;
    }
    close(out[0]);
    result[used] = 0;
    int status;
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status))
        bundle_fatal("credential helper failed");
    return result;
}

/* Token or stored Git credentials; never logged. */
static void registry_auth(const char *registry, char *header, size_t cap) {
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
        if (end) *end = 0;
        char *eq = strchr(line, '=');
        if (eq) {
            *eq = 0;
            if (!strcmp(line, "username")) snprintf(username, sizeof username, "%s", eq + 1);
            if (!strcmp(line, "password")) snprintf(password, sizeof password, "%s", eq + 1);
        }
        line = end ? end + 1 : NULL;
    }
    free(filled);
    if (!password[0])
        bundle_fatal("no stored Git credentials for %s: set ZIRAN_GITEA_TOKEN", host);
    char secret[1100];
    snprintf(secret, sizeof secret, "%s:%s", username, password);
    char encoded[1500];
    base64_encode(secret, encoded, sizeof encoded);
    snprintf(header, cap, "Authorization: Basic %s", encoded);
}

static char *http_get_text(const char *registry, const char *auth, const char *path) {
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
    if (status) bundle_fatal("registry request failed: %s", path);
    return body;
}

static void http_get_file(const char *registry, const char *auth, const char *path,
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
    if (pkg_run(argv, environ)) bundle_fatal("registry download failed: %s", path);
}

static void http_put_file(const char *registry, const char *auth, const char *path,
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
    if (pkg_run(argv, environ)) bundle_fatal("registry upload failed: %s", path);
}

/* ---- minimal JSON helpers for the two Gitea responses we consume ---- */

static const char *json_skip_space(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

static const char *json_skip_string(const char *p) {
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p++;
        p++;
    }
    return *p == '"' ? p + 1 : p;
}

static const char *json_skip_value(const char *p) {
    p = json_skip_space(p);
    if (*p == '"') return json_skip_string(p);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        while (*p) {
            p = json_skip_space(p);
            if (*p == '"') {
                p = json_skip_string(p);
                continue;
            }
            if (*p == '{' || *p == '[') depth++;
            else if (*p == '}' || *p == ']') {
                depth--;
                if (depth == 0) return p + 1;
            }
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

static const char *json_decode(char *out, size_t cap, const char *p, const char *end) {
    size_t used = 0;
    while (p < end && used + 1 < cap) {
        if (*p == '\\' && p + 1 < end) {
            p++;
            switch (*p) {
            case 'n': out[used++] = '\n'; break;
            case 't': out[used++] = '\t'; break;
            case 'r': out[used++] = '\r'; break;
            case 'b': out[used++] = '\b'; break;
            case 'f': out[used++] = '\f'; break;
            case 'u': {
                if (end - p >= 5) {
                    unsigned cp = 0;
                    for (int i = 1; i <= 4; i++) {
                        char c = p[i];
                        cp = cp * 16 + (unsigned)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
                    }
                    if (cp < 0x80) out[used++] = (char)cp;
                    else if (cp < 0x800) {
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
            default: out[used++] = *p; break;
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
static int json_object_string(const char *object, const char *key, char *out, size_t cap) {
    const char *p = json_skip_space(object);
    if (*p != '{') return 0;
    p++;
    for (;;) {
        p = json_skip_space(p);
        if (*p == '"') {
            const char *key_end = json_skip_string(p);
            char name[64];
            json_decode(name, sizeof name, p + 1, key_end - 1);
            p = json_skip_space(key_end);
            if (*p != ':') return 0;
            p = json_skip_space(p + 1);
            const char *value_end = json_skip_value(p);
            if (!strcmp(name, key)) {
                if (*p != '"') return 0;
                json_decode(out, cap, p + 1, value_end - 1);
                return 1;
            }
            p = value_end;
        } else if (*p == ',') p++;
        else if (*p == '}' || !*p) return 0;
        else p++;
    }
}

/* ---- resolver ---- */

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
} Resolver;

static ImageInfo *resolver_find(Resolver *r, const char *id) {
    for (int i = 0; i < r->nimages; i++)
        if (!strcmp(r->images[i].id, id)) return &r->images[i];
    return NULL;
}

static void cache_path(Resolver *r, const char *digest, int app, char *out, size_t cap) {
    (void)app;
    snprintf(out, cap, "%s/%s.zx", r->cache, digest);
}

static void pack_image(const char *base, const ModuleCfg *mod, const char *identity, int kind,
                       const char *dest) {
    char source[4096];
    if (mod->source[0] == '/') snprintf(source, sizeof source, "%s", mod->source);
    else snprintf(source, sizeof source, "%s/%s", base, mod->source);
    char source_abs[4096];
    if (!realpath(source, source_abs))
        bundle_fatal("%s: cannot resolve source %s: %s", identity, source, strerror(errno));
    char argv[8][4096];
    char *run[12];
    int n = 0;
    snprintf(argv[n++], sizeof argv[0], "build/pack");
    snprintf(argv[n++], sizeof argv[0], "%s", source_abs);
    snprintf(argv[n++], sizeof argv[0], "--id");
    snprintf(argv[n++], sizeof argv[0], "%s", identity);
    snprintf(argv[n++], sizeof argv[0], "-o");
    snprintf(argv[n++], sizeof argv[0], "%s", dest);
    if (!kind) snprintf(argv[n++], sizeof argv[0], "--library");
    for (int i = 0; i < n; i++) run[i] = argv[i];
    run[n] = NULL;
    int status = pkg_run(run, environ);
    if (status) bundle_fatal("%s: pack failed with status %d", identity, status);
}

/* Validate, hash and cache an image; returns its dependency list. */
static void store_image(Resolver *r, const char *identity, int kind, unsigned char *data,
                        size_t len, const char *version, Dependency *deps, int *ndeps) {
    parse_image_prefix(data, len, identity, kind, deps, ndeps);
    char digest[65];
    sha256_hex(data, len, digest);
    char path[4096];
    cache_path(r, digest, kind, path, sizeof path);
    struct stat st;
    if (stat(path, &st)) {
        atomic_write(path, data, len);
    } else {
        size_t have = 0;
        unsigned char *existing = read_file(path, &have);
        char existing_hex[65];
        sha256_hex(existing, have, existing_hex);
        free(existing);
        if (strcmp(existing_hex, digest)) bundle_fatal("corrupt shared image: %s", path);
    }
    if (r->nimages >= MAX_MODULES) bundle_fatal("too many images in one graph");
    ImageInfo *item = &r->images[r->nimages++];
    snprintf(item->id, sizeof item->id, "%s", identity);
    snprintf(item->kind, sizeof item->kind, "%s", kind ? "app" : "library");
    snprintf(item->path, sizeof item->path, "%s", path);
    snprintf(item->sha256, sizeof item->sha256, "%s", digest);
    snprintf(item->version, sizeof item->version, "%s", version);
}

static void resolve_image(Resolver *r, const char *identity, int kind);

static void resolve_local(Resolver *r, ModuleCfg *mod, const char *identity, int kind) {
    char *stage = pkg_temp_dir("ziran-pack-");
    char output[4096];
    pkg_path(output, sizeof output, stage, "image");
    pack_image(r->manifest->directory, mod, identity, kind, output);
    size_t len;
    unsigned char *data = read_file(output, &len);
    Dependency deps[MAX_DEPS];
    int ndeps;
    store_image(r, identity, kind, data, len, "local", deps, &ndeps);
    free(data);
    pkg_remove_tree(stage);
    free(stage);
    for (int i = 0; i < ndeps; i++) resolve_image(r, deps[i].id, deps[i].app);
}

/* Return 1 when exactly one registry file entry matches filename. */
static int find_file_digest(const char *files, const char *filename, char *digest, size_t cap) {
    const char *p = json_skip_space(files);
    int matches = 0;

    digest[0] = 0;
    if (*p == '[') {
        p++;
        while (*p && *p != ']') {
            p = json_skip_space(p);
            if (*p != '{') break;
            const char *object_end = json_skip_value(p);
            char entry_name[256], entry_sha[128];
            int has_name = json_object_string(p, "name", entry_name, sizeof entry_name);
            int has_sha = json_object_string(p, "sha256", entry_sha, sizeof entry_sha);
            if (has_name && !strcmp(entry_name, filename)) {
                matches++;
                if (has_sha) snprintf(digest, cap, "%s", entry_sha);
            }
            p = json_skip_space(object_end);
            if (*p == ',') p++;
        }
    }
    return matches == 1;
}

static void resolve_registry(Resolver *r, ModuleCfg *mod, const char *identity, int kind) {
    struct stat st;
    const char *slash = strchr(identity, '/');
    if (!slash || strchr(slash + 1, '/'))
        bundle_fatal("%s: provide a local source or use a Gitea owner/package ID", identity);
    char owner[128], package[128], owner_enc[256], package_enc[256], version_enc[128];
    snprintf(owner, sizeof owner, "%.*s", (int)(slash - identity), identity);
    snprintf(package, sizeof package, "%s", slash + 1);
    percent_encode(owner, owner_enc, sizeof owner_enc);
    percent_encode(package, package_enc, sizeof package_enc);
    char base[512];
    snprintf(base, sizeof base, "/api/v1/packages/%s/generic/%s", owner_enc, package_enc);
    const char *wanted = mod->version[0] ? mod->version : "latest";
    char path[768];
    if (!strcmp(wanted, "latest")) {
        snprintf(path, sizeof path, "%s/-/latest", base);
    } else {
        percent_encode(wanted, version_enc, sizeof version_enc);
        snprintf(path, sizeof path, "%s/%s", base, version_enc);
    }
    char *record = http_get_text(r->registry, r->auth, path);
    char version[128], name[128], type[64];
    if (!json_object_string(record, "version", version, sizeof version))
        bundle_fatal("%s: registry returned no version", identity);
    if (!json_object_string(record, "name", name, sizeof name) ||
        !json_object_string(record, "type", type, sizeof type))
        bundle_fatal("%s: malformed registry record", identity);
    if (strcmp(name, package) || strcmp(type, "generic"))
        bundle_fatal("%s: registry returned another package", identity);

    percent_encode(version, version_enc, sizeof version_enc);
    snprintf(path, sizeof path, "%s/%s/files", base, version_enc);
    char *files = http_get_text(r->registry, r->auth, path);

    char digest[65] = {0};
    char filename[256] = {0};
    int found = 0;
    if (mod->file[0]) {
        snprintf(filename, sizeof filename, "%s", mod->file);
        found = find_file_digest(files, filename, digest, sizeof digest);
    } else {
        static const char *const app_order[1] = {".zx"};
        static const char *const lib_order[2] = {".ao", ".zx"};
        static const char *const any_order[2] = {".zx", ".ao"};
        const char *const *order = kind == 1 ? app_order : kind == 0 ? lib_order : any_order;
        int norder = kind == 2 ? 2 : 1;
        for (int i = 0; i < norder && !found; i++) {
            snprintf(filename, sizeof filename, "%s%s", package, order[i]);
            if (find_file_digest(files, filename, digest, sizeof digest)) found = 1;
        }
    }
    if (!found) bundle_fatal("%s@%s: expected exactly one %s", identity, version, filename);
    if (strlen(digest) != 64) bundle_fatal("%s: missing SHA-256", identity);
    for (const char *q = digest; *q; q++)
        if (!isxdigit((unsigned char)*q)) bundle_fatal("%s: missing SHA-256", identity);

    char cache[4096];
    cache_path(r, digest, kind, cache, sizeof cache);
    unsigned char *data;
    size_t len;
    if (!stat(cache, &st)) {
        data = read_file(cache, &len);
    } else {
        snprintf(path, sizeof path, "/api/packages/%s/generic/%s/%s", owner_enc, package_enc,
                 version_enc);
        char filename_enc[512], file_path[1024];
        percent_encode(filename, filename_enc, sizeof filename_enc);
        snprintf(file_path, sizeof file_path, "%s/%s", path, filename_enc);
        char *stage = pkg_temp_dir("ziran-fetch-");
        char download[4096];
        pkg_path(download, sizeof download, stage, "image");
        http_get_file(r->registry, r->auth, file_path, download);
        data = read_file(download, &len);
        pkg_remove_tree(stage);
        free(stage);
    }
    char actual[65];
    sha256_hex(data, len, actual);
    if (strcmp(actual, digest)) bundle_fatal("%s@%s: SHA-256 mismatch", identity, version);
    if (kind == 2) {
        /* The .zx container does not encode its kind in the name; read it. */
        if (len >= 8 && !memcmp(data, "ZIR1", 4)) kind = 1;
        else if (len >= 8 && !memcmp(data, "AO01", 4)) kind = 0;
        else bundle_fatal("%s: not a ziran image", identity);
    }
    Dependency deps[MAX_DEPS];
    int ndeps;
    store_image(r, identity, kind, data, len, version, deps, &ndeps);
    free(data);
    for (int i = 0; i < ndeps; i++) resolve_image(r, deps[i].id, deps[i].app);
}

/* Register the immutable image before following dependencies: shared imports
 * and recursive library calls resolve to the same image. */
static void resolve_image(Resolver *r, const char *identity, int kind) {
    check_module_id(identity);
    ImageInfo *known = resolver_find(r, identity);
    if (known) {
        if (kind == 2) return;
        if ((known->kind[0] == 'a') != kind) bundle_fatal("conflicting image kinds: %s", identity);
        return;
    }
    ModuleCfg *mod = manifest_module(r->manifest, identity);
    if (!mod) {
        if (r->manifest->nmodules >= MAX_MODULES) bundle_fatal("too many modules in one graph");
        mod = &r->manifest->modules[r->manifest->nmodules++];
        snprintf(mod->id, sizeof mod->id, "%s", identity);
        snprintf(mod->kind, sizeof mod->kind, "%s", kind == 2 ? "" : kind ? "app" : "library");
    }
    if (kind == 2) {
        if (!strcmp(mod->kind, "library")) kind = 0;
        else if (!strcmp(mod->kind, "app")) kind = 1;
    } else if ((mod->kind[0] == 'a') != kind)
        bundle_fatal("%s: manifest kind conflicts with import", identity);
    if (mod->has_source) resolve_local(r, mod, identity, kind);
    else resolve_registry(r, mod, identity, kind);
}

/* ---- graph output and commands ---- */

static void json_escape(Buf *b, const char *text) {
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == '"' || *p == '\\') buf_printf(b, "\\%c", *p);
        else if (*p < 32) buf_printf(b, "\\u%04x", *p);
        else buf_add(b, (const char *)p, 1);
    }
}

static void resolver_add_root(Manifest *m, const char *id, const char *source) {
    check_module_id(id);
    if (manifest_module(m, id)) bundle_fatal("root app must not also be declared in modules");
    if (m->nmodules >= MAX_MODULES) bundle_fatal("manifest declares too many modules");
    ModuleCfg *mod = &m->modules[m->nmodules++];
    snprintf(mod->id, sizeof mod->id, "%s", id);
    snprintf(mod->source, sizeof mod->source, "%s", source);
    mod->has_source = 1;
    snprintf(mod->kind, sizeof mod->kind, "app");
}

static void write_graph(Resolver *r, const char *root, const char *out) {
    Buf b = {0};
    buf_printf(&b, "{\n  \"format\": 1,\n  \"root\": \"");
    json_escape(&b, root);
    buf_puts(&b, "\",\n  \"images\": {");
    for (int i = 0; i < r->nimages; i++) {
        ImageInfo *item = &r->images[i];
        buf_puts(&b, i ? ",\n" : "\n");
        buf_puts(&b, "    \"");
        json_escape(&b, item->id);
        buf_puts(&b, "\": {\n      \"kind\": \"");
        json_escape(&b, item->kind);
        buf_puts(&b, "\",\n      \"path\": \"");
        json_escape(&b, item->path);
        buf_puts(&b, "\",\n      \"sha256\": \"");
        json_escape(&b, item->sha256);
        buf_puts(&b, "\",\n      \"version\": \"");
        json_escape(&b, item->version);
        buf_puts(&b, "\"\n    }");
    }
    buf_puts(&b, r->nimages ? "\n  }\n}\n" : "}\n");
    char path[4096];
    pkg_path(path, sizeof path, out, "graph.json");
    atomic_write(path, (const unsigned char *)b.data, b.len);
    free(b.data);
}

static void resolver_setup(Resolver *r, Manifest *m) {
    memset(r, 0, sizeof *r);
    snprintf(r->registry, sizeof r->registry, "%s", m->registry);
    r->manifest = m;
    size_t n = strlen(r->registry);
    while (n && r->registry[n - 1] == '/') r->registry[--n] = 0;
    const char *cache_base = getenv("XDG_CACHE_HOME");
    if (cache_base && *cache_base) snprintf(r->cache, sizeof r->cache, "%s/ziran/images", cache_base);
    else {
        const char *home = getenv("HOME");
        if (!home || !*home) home = "/root";
        snprintf(r->cache, sizeof r->cache, "%s/.cache/ziran/images", home);
    }
    registry_auth(r->registry, r->auth, sizeof r->auth);
}

static int publish_manifest(Manifest *m, const char *version) {
    char auth[1600];
    char registry[512];
    snprintf(registry, sizeof registry, "%s", m->registry);
    size_t n = strlen(registry);
    while (n && registry[n - 1] == '/') registry[--n] = 0;
    registry_auth(registry, auth, sizeof auth);
    int published = 0;
    for (int i = 0; i < m->nmodules; i++) {
        ModuleCfg *mod = &m->modules[i];
        if (!mod->has_source) continue;
        int kind = strcmp(mod->kind, "library") != 0;
        if (strcmp(mod->kind, "app") && strcmp(mod->kind, "library"))
            bundle_fatal("%s: unknown module kind: %s", mod->id, mod->kind);
        const char *slash = strchr(mod->id, '/');
        if (!slash || strchr(slash + 1, '/'))
            bundle_fatal("%s: publishable module IDs are owner/package", mod->id);
        char owner[128], package[128], owner_enc[256], package_enc[256], version_enc[128];
        snprintf(owner, sizeof owner, "%.*s", (int)(slash - mod->id), mod->id);
        snprintf(package, sizeof package, "%s", slash + 1);
        percent_encode(owner, owner_enc, sizeof owner_enc);
        percent_encode(package, package_enc, sizeof package_enc);
        percent_encode(version, version_enc, sizeof version_enc);
        char *stage = pkg_temp_dir("ziran-publish-");
        char output[4096], filename[300], path[1024];
        pkg_path(output, sizeof output, stage, "image");
        pack_image(m->directory, mod, mod->id, kind, output);
        size_t len;
        unsigned char *data = read_file(output, &len);
        Dependency deps[MAX_DEPS];
        int ndeps;
        parse_image_prefix(data, len, mod->id, kind, deps, &ndeps);
        snprintf(filename, sizeof filename, "%s.zx", package);
        char filename_enc[512];
        percent_encode(filename, filename_enc, sizeof filename_enc);
        snprintf(path, sizeof path, "/api/packages/%s/generic/%s/%s/%s", owner_enc, package_enc,
                 version_enc, filename_enc);
        http_put_file(registry, auth, path, output);
        published++;
        printf("published %s@%s (%zu bytes)\n", mod->id, version, len);
        free(data);
        pkg_remove_tree(stage);
        free(stage);
    }
    if (!published) bundle_fatal("manifest has no local modules to publish");
    return 0;
}

static void stage_assets(Resolver *r, const char *root, const char *out) {
    char assets[4096], modules_dir[4096], path[4096];
    pkg_path(assets, sizeof assets, out, "assets");
    pkg_path(modules_dir, sizeof modules_dir, assets, "modules");
    pkg_mkdir_p(modules_dir);
    ImageInfo *item = resolver_find(r, root);
    if (!item) bundle_fatal("%s: missing root image", root);
    size_t len;
    unsigned char *data = read_file(item->path, &len);
    pkg_path(path, sizeof path, assets, "app.zx");
    pkg_write(path, data, len, 0644);
    free(data);
    int extra = 0;
    for (int i = 0; i < r->nimages; i++) {
        item = &r->images[i];
        if (!strcmp(item->id, root)) continue;
        char name[BUNDLE_MAX_APP_ID + 8];
        snprintf(name, sizeof name, "%s", item->id);
        for (char *q = name; *q; q++)
            if (*q == '/') *q = '+';
        strcat(name, ".zx");
        pkg_path(path, sizeof path, modules_dir, name);
        data = read_file(item->path, &len);
        pkg_write(path, data, len, 0644);
        free(data);
        extra++;
    }
    printf("app.zx + %d module assets\n", extra);
}


int main(int argc, char **argv) {
    const char *command = NULL, *input = NULL, *output = NULL, *version = NULL, *data_root = NULL;
    const char *kind_name = "app";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--kind") && i + 1 < argc) {
            kind_name = argv[++i];
        } else if (!strcmp(argv[i], "--version") && i + 1 < argc) {
            version = argv[++i];
        } else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
            output = argv[++i];
        } else if (!strcmp(argv[i], "--data-root") && i + 1 < argc) {
            data_root = argv[++i];
        } else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            puts("usage: zi build|run|web|android-assets|publish|fetch INPUT [-o DIR] "
                 "[--kind app|library] [--version V] [--data-root DIR]");
            return 0;
        } else if (argv[i][0] != '-' && !command) {
            command = argv[i];
        } else if (argv[i][0] != '-' && !input) {
            input = argv[i];
        } else {
            bundle_fatal("usage: zi build|run|web|android-assets|publish|fetch INPUT "
                         "[-o DIR] [--kind app|library] [--version V] [--data-root DIR]");
        }
    }
    if (!command || !input) bundle_fatal("usage: zi build|run|web|android-assets|publish|fetch INPUT");
    int build_like = !strcmp(command, "build") || !strcmp(command, "run") ||
                     !strcmp(command, "web") || !strcmp(command, "android-assets");
    if (!strcmp(command, "publish") && !(version && *version))
        bundle_fatal("publish requires an explicit --version");
    if (!build_like && strcmp(command, "publish") && strcmp(command, "fetch"))
        bundle_fatal("unknown command: %s", command);
    if (strcmp(kind_name, "app") && strcmp(kind_name, "library"))
        bundle_fatal("--kind must be app or library");

    Manifest m;
    char directory[4096];
    const char *root = NULL;
    if (!strcmp(command, "fetch")) {
        memset(&m, 0, sizeof m);
        snprintf(m.registry, sizeof m.registry, "https://git.waozi.xyz");
        root = input;
        char cwd[4096];
        if (!getcwd(cwd, sizeof cwd)) snprintf(cwd, sizeof cwd, ".");
        snprintf(directory, sizeof directory, "%s", cwd);
    } else {
        char manifest_abs[4096];
        if (!realpath(input, manifest_abs))
            bundle_fatal("%s: %s", input, strerror(errno));
        manifest_load(manifest_abs, &m);
        char *slash = strrchr(manifest_abs, '/');
        snprintf(m.directory, sizeof m.directory, "%.*s", slash ? (int)(slash - manifest_abs) : 1,
                 manifest_abs);
        snprintf(directory, sizeof directory, "%s", m.directory);
        if (!strcmp(command, "publish")) {
            char version_full[128];
            snprintf(version_full, sizeof version_full, "%s", version);
            return publish_manifest(&m, version_full);
        }
        check_module_id(m.app_id);
        if (!m.app_id[0] || !m.app_source[0])
            bundle_fatal("manifest is missing the [app] id and source");
        resolver_add_root(&m, m.app_id, m.app_source);
        root = m.app_id;
    }

    Resolver r;
    resolver_setup(&r, &m);
    resolve_image(&r, root, !strcmp(kind_name, "app"));
    char out[4096];
    if (output) pkg_resolve_output(output, out, sizeof out);
    else pkg_path(out, sizeof out, directory, "build");
    pkg_mkdir_p(out);
    write_graph(&r, root, out);
    ImageInfo *item = resolver_find(&r, root);
    printf("%s: %s\n", root, item->path);

    if (!strcmp(command, "android-assets")) {
        stage_assets(&r, root, out);
        return 0;
    }
    if (!strcmp(command, "build")) return 0;
    if (strcmp(command, "run") && strcmp(command, "web")) return 0;
    int total = 3 + r.nimages * 2;
    if (total > 254) bundle_fatal("too many module images for one command line");
    char argv_new[256][4096];
    char *run[256];
    int n = 0;
    if (!strcmp(command, "run")) {
        snprintf(argv_new[n++], sizeof argv_new[0], "build/app-x11");
    } else {
        char web_out[4096];
        pkg_path(web_out, sizeof web_out, out, "web");
        snprintf(argv_new[n++], sizeof argv_new[0], "build/zi2web");
        snprintf(argv_new[n], sizeof argv_new[0], "%s", item->path);
        run[n] = argv_new[n];
        n++;
        snprintf(argv_new[n++], sizeof argv_new[0], "-o");
        snprintf(argv_new[n++], sizeof argv_new[0], "%s", web_out);
    }
    if (!strcmp(command, "run")) {
        snprintf(argv_new[n], sizeof argv_new[0], "%s", item->path);
        run[n] = argv_new[n];
        n++;
        for (int i = 0; i < r.nimages; i++) {
            snprintf(argv_new[n++], sizeof argv_new[0], "--module");
            snprintf(argv_new[n], sizeof argv_new[0], "%s=%s", r.images[i].id, r.images[i].path);
            run[n] = argv_new[n];
            n++;
        }
        if (data_root) {
            char data_abs[4096];
            if (!realpath(data_root, data_abs))
                bundle_fatal("%s: %s", data_root, strerror(errno));
            snprintf(argv_new[n++], sizeof argv_new[0], "--data-root");
            snprintf(argv_new[n], sizeof argv_new[0], "%s", data_abs);
            run[n] = argv_new[n - 1];
        }
    }
    for (int i = 0; i < n; i++) run[i] = argv_new[i];
    run[n] = NULL;
    return pkg_run(run, environ);
}
