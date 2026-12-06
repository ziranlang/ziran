#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "css.h"

typedef unsigned int u32;

#define CSS_MAX_RULES 512
#define CSS_MAX_VARS 64
#define CSS_MAX_FILE (64 * 1024)
#define CSS_MAX_SELECTOR 512
#define CSS_MAX_DECLS 4096
#define CSS_MAX_MATCH 512
#define CSS_MAX_COMPOUND 32
#define CSS_MAX_POOL (256 * 1024)

typedef struct {
    const char *path;
    const char *s;
    int i;
    int line;
} CP;

typedef struct {
    char selector[CSS_MAX_SELECTOR];
    char decls[CSS_MAX_DECLS];
    int decl_len;
    int order;
} Rule;

typedef struct {
    char name[64];
    char value[512];
} Var;

typedef struct {
    char text[96];
    int child;
} Compound;

static Rule rules[CSS_MAX_RULES];
static int nrules;
static Var vars[CSS_MAX_VARS];
static int nvars;
static int vars_ready;

static void css_die(CP *p, const char *fmt, ...) {
    va_list ap;

    fprintf(stderr, "%s:%d: ", p ? p->path : "css", p ? p->line : 1);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static void apply_decls(const char *decls, Style *style, const char *source);

static void copy_selector(CP *p, char *to, const char *from) {
    size_t n = strlen(from);
    if (n >= CSS_MAX_SELECTOR) css_die(p, "selector too long");
    memcpy(to, from, n + 1);
}

static char *trim(char *s) {
    char *e;

    while (isspace((unsigned char)*s)) s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) e--;
    *e = 0;
    return s;
}

static void cadv(CP *p) {
    if (p->s[p->i] == '\n') p->line++;
    p->i++;
}

static void cskip(CP *p) {
    for (;;) {
        char c = p->s[p->i];
        if (!c) return;
        if (isspace((unsigned char)c)) {
            cadv(p);
            continue;
        }
        if (c == '/' && p->s[p->i + 1] == '*') {
            cadv(p);
            cadv(p);
            while (p->s[p->i] && !(p->s[p->i] == '*' && p->s[p->i + 1] == '/'))
                cadv(p);
            if (p->s[p->i]) {
                cadv(p);
                cadv(p);
            }
            continue;
        }
        return;
    }
}

static int read_chunk(CP *p, char *buf, int cap, int *kind) {
    int n = 0;
    int depth = 0;

    cskip(p);
    for (;;) {
        char c = p->s[p->i];
        if (!c) {
            *kind = 0;
            buf[n] = 0;
            return n;
        }
        if (c == '/' && p->s[p->i + 1] == '*') {
            cskip(p);
            continue;
        }
        if (depth == 0 && (c == ';' || c == '{' || c == '}')) {
            *kind = c;
            cadv(p);
            buf[n] = 0;
            return n;
        }
        if (c == '"' || c == '\'') {
            char q = c;
            if (n >= cap - 1) css_die(p, "declaration too long");
            buf[n++] = c;
            cadv(p);
            while (p->s[p->i] && p->s[p->i] != q) {
                if (n >= cap - 1) css_die(p, "declaration too long");
                buf[n++] = p->s[p->i];
                if (p->s[p->i] == '\\' && p->s[p->i + 1]) {
                    cadv(p);
                    if (n >= cap - 1) css_die(p, "declaration too long");
                    buf[n++] = p->s[p->i];
                }
                cadv(p);
            }
            if (!p->s[p->i]) css_die(p, "unterminated string");
            if (n >= cap - 1) css_die(p, "declaration too long");
            buf[n++] = q;
            cadv(p);
            continue;
        }
        if (c == '(') depth++;
        else if (c == ')' && depth > 0) depth--;
        if (n >= cap - 1) css_die(p, "declaration too long");
        buf[n++] = c;
        cadv(p);
    }
}

static Rule *add_rule(CP *p, const char *selector) {
    Rule *r;
    char buf[CSS_MAX_SELECTOR];

    copy_selector(p, buf, selector);
    {
        char *s = trim(buf);
        if (!*s) css_die(p, "empty selector");
        if (strchr(s, '@')) css_die(p, "unsupported at-rule in selector");
        for (const char *q = s; *q; q++) {
            if (*q == ':') {
                if (strncmp(q, ":root", 5) != 0)
                    css_die(p, "unsupported pseudo-class in '%s'", s);
            }
        }
    }
    if (nrules >= CSS_MAX_RULES) css_die(p, "too many CSS rules");
    r = &rules[nrules];
    memset(r, 0, sizeof *r);
    r->order = nrules++;
    copy_selector(p, r->selector, trim(buf));
    return r;
}

static void append_decl(CP *p, Rule *r, const char *decl) {
    char buf[CSS_MAX_DECLS];
    char *s;

    snprintf(buf, sizeof buf, "%s", decl);
    s = trim(buf);
    if (!*s) return;
    if (*s == '@') css_die(p, "unsupported at-rule");
    if (r->decl_len && r->decl_len < CSS_MAX_DECLS - 1)
        r->decls[r->decl_len++] = ';';
    if (r->decl_len + (int)strlen(s) >= CSS_MAX_DECLS)
        css_die(p, "rule too large");
    strcpy(r->decls + r->decl_len, s);
    r->decl_len += (int)strlen(s);
}

static void combine_selector(CP *p, const char *parent, const char *child,
                             char *out, int cap) {
    char ps[CSS_MAX_SELECTOR];
    char cs[CSS_MAX_SELECTOR];
    char *parents[16];
    char *children[16];
    int np = 0, nc = 0;
    char *save;
    size_t used = 0;

    copy_selector(p, ps, parent);
    copy_selector(p, cs, child);
    for (char *t = strtok_r(ps, ",", &save); t && np < 16; t = strtok_r(NULL, ",", &save))
        parents[np++] = trim(t);
    save = NULL;
    for (char *t = strtok_r(cs, ",", &save); t && nc < 16; t = strtok_r(NULL, ",", &save))
        children[nc++] = trim(t);
    if (!np) css_die(p, "empty parent selector");
    if (!nc) css_die(p, "empty nested selector");

    out[0] = 0;
    for (int i = 0; i < np; i++) {
        for (int j = 0; j < nc; j++) {
            char part[CSS_MAX_SELECTOR];
            const char *c = children[j];
            if (strchr(c, '&')) {
                size_t k = 0;
                for (const char *q = c; *q; q++) {
                    if (*q == '&') {
                        size_t n = strlen(parents[i]);
                        if (k + n >= sizeof part) css_die(p, "selector too long");
                        memcpy(part + k, parents[i], n);
                        k += n;
                    } else {
                        if (k + 1 >= sizeof part) css_die(p, "selector too long");
                        part[k++] = *q;
                    }
                }
                part[k] = 0;
            } else {
                size_t a = strlen(parents[i]), b = strlen(c);
                if (a + b + 2 > sizeof part) css_die(p, "selector too long");
                memcpy(part, parents[i], a);
                part[a] = ' ';
                memcpy(part + a + 1, c, b + 1);
            }
            if (used) {
                if (used + 2 >= (size_t)cap) css_die(p, "selector too long");
                out[used++] = ',';
                out[used++] = ' ';
            }
            if (used + strlen(part) >= (size_t)cap) css_die(p, "selector too long");
            strcpy(out + used, part);
            used += strlen(part);
        }
    }
}

static void parse_block(CP *p, const char *selector);

static void parse_sheet(CP *p) {
    for (;;) {
        char sel[CSS_MAX_SELECTOR];
        int kind;
        char *s;

        read_chunk(p, sel, sizeof sel, &kind);

        if (kind == 0) return;
        s = trim(sel);
        if (!*s) {
            if (kind == ';') continue;
            css_die(p, "unexpected '%c'", kind);
        }
        if (kind != '{') css_die(p, "expected '{' after selector");
        if (*s == '@') css_die(p, "media/import at-rules are not supported");
        parse_block(p, s);
    }
}

static void parse_block(CP *p, const char *selector) {
    Rule *r = add_rule(p, selector);

    for (;;) {
        char chunk[CSS_MAX_DECLS];
        int kind;

        read_chunk(p, chunk, sizeof chunk, &kind);

        if (kind == 0) css_die(p, "unterminated rule");
        if (kind == ';' || kind == '}') {
            append_decl(p, r, chunk);
            if (kind == '}') return;
            continue;
        }
        {
            char combined[CSS_MAX_SELECTOR * 2];
            combine_selector(p, selector, chunk, combined, sizeof combined);
            parse_block(p, combined);
        }
    }
}

void css_reset(void) {
    nrules = nvars = vars_ready = 0;
}

void css_add_text(const char *text) {
    CP p = {"embedded stylesheet", text, 0, 1};
    parse_sheet(&p);
}

void css_add_file(const char *path) {
    FILE *f = fopen(path, "rb");
    char *buf;
    CP p;

    if (!f) {
        perror(path);
        exit(1);
    }
    buf = malloc(CSS_MAX_FILE + 1);
    if (!buf) {
        fprintf(stderr, "%s: out of memory\n", path);
        exit(1);
    }
    {
        size_t n = fread(buf, 1, CSS_MAX_FILE, f);
        if (ferror(f) || n == CSS_MAX_FILE) {
            fprintf(stderr, "%s: CSS file too large\n", path);
            fclose(f);
            free(buf);
            exit(1);
        }
        fclose(f);
        buf[n] = 0;
    }
    memset(&p, 0, sizeof p);
    p.path = path;
    p.s = buf;
    p.line = 1;
    parse_sheet(&p);
    free(buf);
}

static int has_class(const char *classes, const char *want) {
    const char *s = classes;

    if (!s) return 0;
    while (*s) {
        const char *a;
        size_t n;
        while (isspace((unsigned char)*s)) s++;
        a = s;
        while (*s && !isspace((unsigned char)*s)) s++;
        n = (size_t)(s - a);
        if (strlen(want) == n && strncmp(a, want, n) == 0) return 1;
    }
    return 0;
}

static int match_compound(const CssNode *node, const Compound *c, int *spec) {
    const char *q = c->text;
    int s = 0;

    if (*q == '*') q++;
    if (*q && *q != '.' && *q != '#') {
        const char *a = q;
        size_t n;
        while (*q && *q != '.' && *q != '#') q++;
        n = (size_t)(q - a);
        if (!node->tag || strlen(node->tag) != n ||
            strncasecmp(node->tag, a, n) != 0)
            return 0;
        s += 1;
    }
    while (*q) {
        if (*q == '.') {
            const char *a;
            size_t n;
            char buf[96];
            q++;
            a = q;
            while (*q && *q != '.' && *q != '#') q++;
            n = (size_t)(q - a);
            if (n >= sizeof buf) return 0;
            memcpy(buf, a, n);
            buf[n] = 0;
            if (!has_class(node->classes, buf)) return 0;
            s += 10;
        } else if (*q == '#') {
            const char *a;
            size_t n;
            q++;
            a = q;
            while (*q && *q != '.' && *q != '#') q++;
            n = (size_t)(q - a);
            if (!node->id || strlen(node->id) != n ||
                strncmp(node->id, a, n) != 0)
                return 0;
            s += 100;
        } else {
            return 0;
        }
    }
    if (spec) *spec = s;
    return 1;
}

static int parse_selector(const char *s, Compound *c, int *count) {
    int nc = 0;
    int child = 0;

    while (*s) {
        const char *a;
        size_t n;
        while (isspace((unsigned char)*s)) s++;
        if (!*s) break;
        a = s;
        while (*s && !isspace((unsigned char)*s) && *s != '>') s++;
        n = (size_t)(s - a);
        if (!n) {
            if (*s == '>') {
                child = 1;
                s++;
                continue;
            }
            return 0;
        }
        if (nc >= CSS_MAX_COMPOUND) return 0;
        if (n >= sizeof c[nc].text) return 0;
        memcpy(c[nc].text, a, n);
        c[nc].text[n] = 0;
        c[nc].child = nc ? child : 0;
        child = 0;
        nc++;
        while (isspace((unsigned char)*s)) s++;
        if (*s == '>') {
            child = 1;
            s++;
        }
    }
    *count = nc;
    return nc > 0;
}

static int match_at(const CssNode *node, const Compound *c, int i, int *spec) {
    int own = 0;

    if (!match_compound(node, &c[i], &own)) return 0;
    if (i == 0) {
        if (spec) *spec += own;
        return 1;
    }
    if (c[i].child) {
        if (node->parent && match_at(node->parent, c, i - 1, spec)) {
            if (spec) *spec += own;
            return 1;
        }
        return 0;
    }
    for (const CssNode *p = node->parent; p; p = p->parent) {
        int trial = spec ? *spec : 0;
        if (match_at(p, c, i - 1, &trial)) {
            if (spec) *spec = trial + own;
            return 1;
        }
    }
    return 0;
}

static int match_selector_list(const char *selector, const CssNode *node,
                               int *best_spec) {
    char buf[CSS_MAX_SELECTOR];
    char *save;
    int matched = 0;
    int best = 0;

    copy_selector(NULL, buf, selector);
    save = NULL;
    for (char *part = strtok_r(buf, ",", &save); part; part = strtok_r(NULL, ",", &save)) {
        Compound c[CSS_MAX_COMPOUND];
        int nc = 0;
        int spec = 0;
        part = trim(part);
        if (strstr(part, ":root")) continue;
        if (!parse_selector(part, c, &nc)) continue;
        if (match_at(node, c, nc - 1, &spec)) {
            matched = 1;
            if (spec > best) best = spec;
        }
    }
    if (matched && best_spec) *best_spec = best;
    return matched;
}

static int find_var(const char *name) {
    for (int i = nvars - 1; i >= 0; i--)
        if (strcmp(vars[i].name, name) == 0) return i;
    return -1;
}

static void resolve_vars(const char *value, char *out, int cap, int depth);

static void resolve_vars(const char *value, char *out, int cap, int depth) {
    int o = 0;

    if (depth > 8) {
        fprintf(stderr, "css: variable expansion too deep\n");
        exit(1);
    }
    while (*value) {
        if (strncmp(value, "var(", 4) == 0) {
            const char *start = value + 4;
            const char *end = start;
            int par = 1;
            char name[64];
            char fallback[256];
            char *comma = NULL;
            int vi;
            const char *use;
            char expanded[512];

            while (*end && par) {
                if (*end == '(') par++;
                else if (*end == ')') par--;
                if (par) end++;
            }
            if (par) {
                fprintf(stderr, "css: unterminated var()\n");
                exit(1);
            }
            for (const char *q = start; q < end; q++)
                if (*q == ',') {
                    comma = (char *)q;
                    break;
                }
            {
                size_t n = comma ? (size_t)(comma - start) : (size_t)(end - start);
                while (n && isspace((unsigned char)*start)) {
                    start++;
                    n--;
                }
                while (n && isspace((unsigned char)start[n - 1])) n--;
                if (n >= sizeof name) {
                    fprintf(stderr, "css: variable name too long\n");
                    exit(1);
                }
                memcpy(name, start, n);
                name[n] = 0;
            }
            vi = find_var(name);
            if (vi >= 0)
                use = vars[vi].value;
            else if (comma) {
                size_t n = (size_t)(end - comma - 1);
                while (n && isspace((unsigned char)comma[1])) {
                    comma++;
                    n--;
                }
                while (n && isspace((unsigned char)comma[n])) n--;
                if (n >= sizeof fallback) n = sizeof fallback - 1;
                memcpy(fallback, comma + 1, n);
                fallback[n] = 0;
                use = fallback;
            } else {
                fprintf(stderr, "css: undefined variable %s\n", name);
                exit(1);
            }
            resolve_vars(use, expanded, sizeof expanded, depth + 1);
            for (const char *q = expanded; *q; q++) {
                if (o >= cap - 1) {
                    fprintf(stderr, "css: value too long\n");
                    exit(1);
                }
                out[o++] = *q;
            }
            value = end + 1;
        } else {
            if (o >= cap - 1) {
                fprintf(stderr, "css: value too long\n");
                exit(1);
            }
            out[o++] = *value++;
        }
    }
    out[o] = 0;
}

static void collect_vars(void) {
    if (vars_ready) return;
    vars_ready = 1;
    for (int i = 0; i < nrules; i++) {
        char decls[CSS_MAX_DECLS];
        char *save1;

        snprintf(decls, sizeof decls, "%s", rules[i].decls);
        save1 = NULL;
        for (char *decl = strtok_r(decls, ";", &save1); decl;
             decl = strtok_r(NULL, ";", &save1)) {
            char *colon = strchr(decl, ':');
            char name[64];
            char value[512];
            size_t n;
            if (!colon) continue;
            *colon = 0;
            n = strlen(trim(decl));
            if (n == 0 || n >= sizeof name) continue;
            if (decl[0] != '-' || decl[1] != '-') continue;
            snprintf(name, sizeof name, "%s", trim(decl));
            snprintf(value, sizeof value, "%s", trim(colon + 1));
            if (nvars >= CSS_MAX_VARS) {
                fprintf(stderr, "css: too many variables\n");
                exit(1);
            }
            snprintf(vars[nvars].name, sizeof vars[nvars].name, "%s", name);
            snprintf(vars[nvars].value, sizeof vars[nvars].value, "%s", value);
            nvars++;
        }
    }
}

static u32 named_color(const char *s) {
    static const struct {
        const char *name;
        u32 rgb;
    } colors[] = {
        {"black", 0x000000}, {"white", 0xFFFFFF}, {"red", 0xFF0000},
        {"green", 0x008000}, {"blue", 0x0000FF}, {"gray", 0x808080},
        {"grey", 0x808080}, {"transparent", 0x000000},
    };
    for (size_t i = 0; i < sizeof colors / sizeof colors[0]; i++)
        if (strcasecmp(s, colors[i].name) == 0) return colors[i].rgb;
    return 0xFFFFFFFF;
}

static int parse_color_value(const char *s, u32 *out) {
    char buf[128];
    const char *q;
    u32 named;

    snprintf(buf, sizeof buf, "%s", s);
    q = trim(buf);
    if (*q == '#') {
        size_t len = strlen(q + 1);
        unsigned long c;
        if (len != 3 && len != 6) return 0;
        for (const char *x = q + 1; *x; x++)
            if (!isxdigit((unsigned char)*x)) return 0;
        c = strtoul(q + 1, NULL, 16);
        if (len == 3) {
            unsigned long r = (c >> 8) & 0xF;
            unsigned long g = (c >> 4) & 0xF;
            unsigned long b = c & 0xF;
            c = (r * 0x11) << 16 | (g * 0x11) << 8 | (b * 0x11);
        }
        *out = (u32)c;
        return 1;
    }
    if (strncasecmp(q, "rgb(", 4) == 0) {
        int vals[3];
        const char *x = q + 4;
        for (int i = 0; i < 3; i++) {
            char *end;
            long v;
            while (*x == ' ' || *x == ',') x++;
            v = strtol(x, &end, 10);
            if (end == x) return 0;
            if (*end == '%') {
                if (v < 0 || v > 100) return 0;
                v = (v * 255 + 50) / 100;
                end++;
            }
            if (v < 0 || v > 255) return 0;
            vals[i] = (int)v;
            x = end;
        }
        while (*x == ' ') x++;
        if (*x != ')') return 0;
        *out = ((u32)vals[0] << 16) | ((u32)vals[1] << 8) | (u32)vals[2];
        return 1;
    }
    named = named_color(q);
    if (named != 0xFFFFFFFF) {
        *out = named;
        return 1;
    }
    return 0;
}

static int parse_length(const char *s, int *mode, int *value, int allow_auto,
                        int allow_percent) {
    char buf[128];
    char *q;
    char *end;
    double v;
    int unit = 0;

    snprintf(buf, sizeof buf, "%s", s);
    q = trim(buf);
    if (strcasecmp(q, "auto") == 0) {
        if (!allow_auto) return 0;
        *mode = STYLE_AUTO;
        *value = 0;
        return 1;
    }
    v = strtod(q, &end);
    if (end == q) return 0;
    while (isspace((unsigned char)*end)) end++;
    if (*end == '%') {
        if (!allow_percent) return 0;
        unit = 1;
        end++;
    } else if (strcasecmp(end, "px") == 0) {
        end += 2;
    } else if (strcasecmp(end, "rem") == 0) {
        v *= 16.0;
        end += 3;
    } else if (*end) {
        return 0;
    }
    while (isspace((unsigned char)*end)) end++;
    if (*end) return 0;
    if (unit) *mode = STYLE_PERCENT;
    else *mode = STYLE_PX;
    if (v < -32768 || v > 32767) return 0;
    *value = (int)(v < 0 ? v - 0.5 : v + 0.5);
    return 1;
}

static int split_box(const char *value, int out[4]) {
    char buf[256];
    char *tok[5];
    int n = 0;
    char *save = NULL;

    snprintf(buf, sizeof buf, "%s", value);
    for (char *t = strtok_r(buf, " \t\r\n", &save); t && n < 5; t = strtok_r(NULL, " \t\r\n", &save))
        tok[n++] = t;
    if (n < 1 || n > 4) return 0;
    {
        int vals[4];
        for (int i = 0; i < n; i++) {
            int mode, v;
            if (!parse_length(tok[i], &mode, &v, 0, 0) || mode != STYLE_PX)
                return 0;
            vals[i] = v;
        }
        if (n == 1) out[0] = out[1] = out[2] = out[3] = vals[0];
        else if (n == 2) { out[0] = out[2] = vals[0]; out[1] = out[3] = vals[1]; }
        else if (n == 3) { out[0] = vals[0]; out[1] = out[3] = vals[1]; out[2] = vals[2]; }
        else for (int i = 0; i < 4; i++) out[i] = vals[i];
    }
    return 1;
}

static void apply_prop(const char *prop, const char *value, Style *style,
                       const char *source) {
    char pbuf[64];
    char vbuf[512];
    char *p;
    char *v;

    snprintf(pbuf, sizeof pbuf, "%s", prop);
    p = trim(pbuf);
    resolve_vars(value, vbuf, sizeof vbuf, 0);
    v = trim(vbuf);

    if (p[0] == '-' && p[1] == '-') return;
    if (strcasecmp(p, "margin") == 0) {
        int vals[4];
        if (!split_box(v, vals)) goto bad;
        for (int i = 0; i < 4; i++) style->margin[i] = (short)vals[i];
        style->flags |= STYLE_MARGIN;
    } else if (strcasecmp(p, "padding") == 0) {
        int vals[4];
        if (!split_box(v, vals)) goto bad;
        for (int i = 0; i < 4; i++) style->padding[i] = (short)vals[i];
        style->flags |= STYLE_PADDING;
    } else if (strcasecmp(p, "margin-top") == 0 ||
               strcasecmp(p, "margin-right") == 0 ||
               strcasecmp(p, "margin-bottom") == 0 ||
               strcasecmp(p, "margin-left") == 0) {
        int mode, n;
        int idx = p[7] == 't' ? 0 : p[7] == 'r' ? 1 : p[7] == 'b' ? 2 : 3;
        if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) goto bad;
        style->margin[idx] = (short)n;
        style->flags |= STYLE_MARGIN;
    } else if (strcasecmp(p, "padding-top") == 0 ||
               strcasecmp(p, "padding-right") == 0 ||
               strcasecmp(p, "padding-bottom") == 0 ||
               strcasecmp(p, "padding-left") == 0) {
        int mode, n;
        int idx = p[8] == 't' ? 0 : p[8] == 'r' ? 1 : p[8] == 'b' ? 2 : 3;
        if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) goto bad;
        style->padding[idx] = (short)n;
        style->flags |= STYLE_PADDING;
    } else if (strcasecmp(p, "width") == 0 || strcasecmp(p, "height") == 0) {
        int mode, n;
        if (!parse_length(v, &mode, &n, 1, 1)) goto bad;
        if (p[0] == 'w') {
            style->width_mode = (unsigned char)mode;
            style->width = (short)n;
            style->flags |= STYLE_WIDTH;
        } else {
            style->height_mode = (unsigned char)mode;
            style->height = (short)n;
            style->flags |= STYLE_HEIGHT;
        }
    } else if (strcasecmp(p, "background") == 0 ||
               strcasecmp(p, "background-color") == 0) {
        u32 c;
        if (strcasecmp(v, "none") == 0 || strcasecmp(v, "transparent") == 0) {
            style->bg = 0;
            style->flags |= STYLE_BG;
        } else {
            if (!parse_color_value(v, &c)) goto bad;
            style->bg = c;
            style->flags |= STYLE_BG;
        }
    } else if (strcasecmp(p, "color") == 0) {
        u32 c;
        if (!parse_color_value(v, &c)) goto bad;
        style->color = c;
        style->flags |= STYLE_COLOR;
    } else if (strcasecmp(p, "font-size") == 0) {
        int mode, n;
        if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 1 || n > 255)
            goto bad;
        style->size = (unsigned char)n;
        style->flags |= STYLE_SIZE;
    } else if (strcasecmp(p, "font-family") == 0) {
        css_font_family(style, v);
    } else if (strcasecmp(p, "font-weight") == 0) {
        if (strcmp(v, "bold") == 0) {
            style->weight = 1;
            style->flags |= STYLE_WEIGHT;
        } else if (strcmp(v, "normal") == 0) {
            style->weight = 0;
            style->flags |= STYLE_WEIGHT;
        } else {
            int n = atoi(v);
            if (n < 100 || n > 900) goto bad;
            style->weight = n >= 600 ? 1 : 0;
            style->flags |= STYLE_WEIGHT;
        }
    } else if (strcasecmp(p, "font-style") == 0) {
        if (strcmp(v, "italic") == 0 || strcmp(v, "oblique") == 0) {
            style->italic = 1;
            style->flags |= STYLE_ITALIC;
        } else if (strcmp(v, "normal") == 0) {
            style->italic = 0;
            style->flags |= STYLE_ITALIC;
        } else {
            goto bad;
        }
    } else if (strcasecmp(p, "display") == 0) {
        if (strcasecmp(v, "block") == 0) style->display = STYLE_DISPLAY_BLOCK;
        else if (strcasecmp(v, "flex") == 0) style->display = STYLE_DISPLAY_FLEX;
        else if (strcasecmp(v, "none") == 0) style->display = STYLE_DISPLAY_NONE;
        else goto bad;
        style->flags |= STYLE_DISPLAY;
    } else if (strcasecmp(p, "flex-direction") == 0) {
        if (strcasecmp(v, "row") == 0) style->direction = FLEX_ROW;
        else if (strcasecmp(v, "column") == 0) style->direction = FLEX_COLUMN;
        else goto bad;
        style->flags |= STYLE_DIRECTION;
    } else if (strcasecmp(p, "justify-content") == 0) {
        if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0) style->justify = JUSTIFY_START;
        else if (strcasecmp(v, "center") == 0) style->justify = JUSTIFY_CENTER;
        else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) style->justify = JUSTIFY_END;
        else if (strcasecmp(v, "space-between") == 0) style->justify = JUSTIFY_SPACE_BETWEEN;
        else if (strcasecmp(v, "space-around") == 0) style->justify = JUSTIFY_SPACE_AROUND;
        else goto bad;
        style->flags |= STYLE_JUSTIFY;
    } else if (strcasecmp(p, "align-items") == 0) {
        if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0) style->align = ALIGN_START;
        else if (strcasecmp(v, "center") == 0) style->align = ALIGN_CENTER;
        else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) style->align = ALIGN_END;
        else if (strcasecmp(v, "stretch") == 0) style->align = ALIGN_STRETCH;
        else goto bad;
        style->flags |= STYLE_ALIGN;
    } else if (strcasecmp(p, "gap") == 0) {
        int mode, n;
        if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) goto bad;
        style->gap = (short)n;
        style->flags |= STYLE_GAP;
    } else if (strcasecmp(p, "flex-grow") == 0) {
        char *end;
        long n = strtol(v, &end, 10);
        while (isspace((unsigned char)*end)) end++;
        if (*end || n < 0 || n > 255) goto bad;
        style->grow = (unsigned char)n;
        style->flags |= STYLE_GROW;
    } else if (strcasecmp(p, "flex") == 0) {
        if (strcasecmp(v, "none") == 0) style->grow = 0;
        else {
            char *end;
            long n = strtol(v, &end, 10);
            while (isspace((unsigned char)*end)) end++;
            if (*end || n < 0 || n > 255) goto bad;
            style->grow = (unsigned char)n;
        }
        style->flags |= STYLE_GROW;
    } else if (strcasecmp(p, "border-radius") == 0) {
        int mode, n;
        if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0 || n > 255)
            goto bad;
        style->radius = (unsigned char)n;
        style->flags |= STYLE_RADIUS;
    } else if (strcasecmp(p, "border-width") == 0) {
        int mode, n;
        if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0 || n > 255)
            goto bad;
        style->border = (unsigned char)n;
        style->flags |= STYLE_BORDER;
    } else if (strcasecmp(p, "border-color") == 0) {
        u32 c;
        if (!parse_color_value(v, &c)) goto bad;
        style->border_color = c;
        style->flags |= STYLE_BORDER_COLOR;
    } else if (strcasecmp(p, "border") == 0) {
        char bbuf[512];
        char *tok[8];
        int n = 0;
        char *save = NULL;
        if (strcasecmp(v, "none") == 0) {
            style->border = 0;
            style->flags |= STYLE_BORDER;
            return;
        }
        snprintf(bbuf, sizeof bbuf, "%s", v);
        for (char *t = strtok_r(bbuf, " \t", &save); t && n < 8; t = strtok_r(NULL, " \t", &save))
            tok[n++] = t;
        for (int i = 0; i < n; i++) {
            int mode, w;
            u32 c;
            if (strcasecmp(tok[i], "solid") == 0) continue;
            if (parse_length(tok[i], &mode, &w, 0, 0) && mode == STYLE_PX) {
                if (w < 0 || w > 255) goto bad;
                style->border = (unsigned char)w;
                style->flags |= STYLE_BORDER;
            } else if (parse_color_value(tok[i], &c)) {
                style->border_color = c;
                style->flags |= STYLE_BORDER_COLOR;
            } else {
                goto bad;
            }
        }
    } else if (strcasecmp(p, "box-sizing") == 0) {
        if (strcasecmp(v, "border-box") != 0) goto bad;
    } else {
        fprintf(stderr, "%s: unsupported CSS property '%s'\n", source, p);
        exit(1);
    }
    return;
bad:
    fprintf(stderr, "%s: bad value '%s' for %s\n", source, v, p);
    exit(1);
}

static void apply_decls(const char *decls, Style *style, const char *source) {
    char buf[CSS_MAX_DECLS];
    char *save;

    snprintf(buf, sizeof buf, "%s", decls);
    save = NULL;
    for (char *decl = strtok_r(buf, ";", &save); decl; decl = strtok_r(NULL, ";", &save)) {
        char *colon;
        char *p;
        char *v;
        colon = strchr(decl, ':');
        if (!colon) continue;
        *colon = 0;
        p = trim(decl);
        v = trim(colon + 1);
        if (!*p || !*v) continue;
        apply_prop(p, v, style, source);
    }
}

typedef struct {
    int rule;
    int spec;
    int order;
} Match;

void css_compute(const CssNode *node, Style *style) {
    Match matches[CSS_MAX_MATCH];
    int nm = 0;

    collect_vars();
    memset(style, 0, sizeof *style);
    for (int i = 0; i < nrules; i++) {
        int spec = 0;
        if (!match_selector_list(rules[i].selector, node, &spec)) continue;
        if (nm >= CSS_MAX_MATCH) {
            fprintf(stderr, "css: too many matching rules\n");
            exit(1);
        }
        matches[nm].rule = i;
        matches[nm].spec = spec;
        matches[nm].order = rules[i].order;
        nm++;
    }
    for (int i = 1; i < nm; i++) {
        Match m = matches[i];
        int j = i - 1;
        while (j >= 0 && (matches[j].spec > m.spec ||
                          (matches[j].spec == m.spec && matches[j].order > m.order))) {
            matches[j + 1] = matches[j];
            j--;
        }
        matches[j + 1] = m;
    }
    for (int i = 0; i < nm; i++)
        apply_decls(rules[matches[i].rule].decls, style, rules[matches[i].rule].selector);
}

void css_apply_inline(const char *text, Style *style) {
    collect_vars();
    apply_decls(text, style, "inline style");
}
