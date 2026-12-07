#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "bundle_format.h"
#include "ui/css/css.h"
#include "dump.h"
#include "elements.h"
#include <errno.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define MAX_SRC (256 * 1024)
#define MAX_POOL (1024 * 1024)
#define MAX_EXPR 2048
#define MAX_NODE 4096
#define MAX_COMP 32
#define MAX_PROPS 16
#define MAX_STATE BUNDLE_MAX_STATE
#define MAX_HANDLERS BUNDLE_MAX_HANDLERS
#define MAX_STMT 32
#define MAX_ATTR 32
#define MAX_KIDS 64
#define MAX_OUT (512 * 1024)

static const char *path;
static char src[MAX_SRC];
static int slen;

typedef struct {
    const char *s;
    int i;
    int line;
} P;

static P p;
static char pool[MAX_POOL];
static size_t pool_used;

static _Noreturn void die(const char *fmt, ...) {
    va_list ap;

    fprintf(stderr, "%s:%d: ", path, p.line);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static char *intern(const char *s, int n) {
    char *r;

    if (pool_used + (size_t)n + 1 > sizeof pool) die("string pool exhausted");
    r = pool + pool_used;
    memcpy(r, s, (size_t)n);
    r[n] = 0;
    pool_used += (size_t)n + 1;
    return r;
}

static int wordchar(int c) {
    return isalnum((unsigned char)c) || c == '_' || c == '$';
}

static void adv(P *p) {
    if (p->s[p->i] == '\n') p->line++;
    p->i++;
}

static void skip(P *p) {
    for (;;) {
        char c = p->s[p->i];
        if (c == 0) return;
        if (isspace((unsigned char)c)) {
            adv(p);
            continue;
        }
        if (c == '/' && p->s[p->i + 1] == '/') {
            while (p->s[p->i] && p->s[p->i] != '\n') adv(p);
            continue;
        }
        if (c == '/' && p->s[p->i + 1] == '*') {
            adv(p);
            adv(p);
            while (p->s[p->i] && !(p->s[p->i] == '*' && p->s[p->i + 1] == '/')) adv(p);
            if (p->s[p->i]) {
                adv(p);
                adv(p);
            }
            continue;
        }
        return;
    }
}

static int at(P *p, const char *s) {
    return strncmp(p->s + p->i, s, strlen(s)) == 0;
}

static int accept(P *p, const char *s) {
    skip(p);
    if (at(p, s)) {
        for (const char *q = s; *q; q++) adv(p);
        return 1;
    }
    return 0;
}

static void expect(P *p, const char *s) {
    if (!accept(p, s)) die("expected %s near '%.30s'", s, p->s + p->i);
}

static int accept_word(P *p, const char *w) {
    size_t n = strlen(w);

    skip(p);
    if (strncmp(p->s + p->i, w, n) == 0 && !wordchar((unsigned char)p->s[p->i + (int)n])) {
        for (size_t k = 0; k < n; k++) adv(p);
        return 1;
    }
    return 0;
}

static char *ident(P *p) {
    int start;
    int n;

    skip(p);
    start = p->i;
    if (!(isalpha((unsigned char)p->s[p->i]) || p->s[p->i] == '_' || p->s[p->i] == '$'))
        die("expected identifier");
    while (wordchar((unsigned char)p->s[p->i])) adv(p);
    n = p->i - start;
    return intern(p->s + start, n);
}

static char *attr_name(P *p) {
    int start;
    int n;

    skip(p);
    start = p->i;
    if (!(isalpha((unsigned char)p->s[p->i]) || p->s[p->i] == '_' || p->s[p->i] == '$'))
        die("expected attribute name");
    while (wordchar((unsigned char)p->s[p->i]) || p->s[p->i] == '-') adv(p);
    n = p->i - start;
    return intern(p->s + start, n);
}

static char *string_lit(P *p) {
    char q;
    char buf[1024];
    int n = 0;

    skip(p);
    q = p->s[p->i];
    if (q != '"' && q != '\'') die("expected string");
    adv(p);
    while (p->s[p->i] && p->s[p->i] != q) {
        char c = p->s[p->i];
        if (c == '\\') {
            adv(p);
            c = p->s[p->i];
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            else if (c == 'r') c = '\r';
        }
        if (n < (int)sizeof buf - 1) buf[n++] = c;
        adv(p);
    }
    if (p->s[p->i] != q) die("unterminated string");
    adv(p);
    return intern(buf, n);
}

static long number_lit(P *p) {
    long v = 0;

    skip(p);
    if (!isdigit((unsigned char)p->s[p->i])) die("expected number");
    while (isdigit((unsigned char)p->s[p->i])) {
        v = v * 10 + (p->s[p->i] - '0');
        adv(p);
    }
    if (p->s[p->i] == 'n') adv(p);
    return v;
}

static void skip_balanced(P *p, char open, char close) {
    int depth = 0;

    skip(p);
    if (p->s[p->i] != open) die("expected '%c'", open);
    do {
        if (p->s[p->i] == open) depth++;
        else if (p->s[p->i] == close) depth--;
        adv(p);
    } while (p->s[p->i] && depth > 0);
    if (depth != 0) die("unbalanced '%c'", open);
}

static void skip_to(P *p, char c) {
    while (p->s[p->i] && p->s[p->i] != c) adv(p);
    if (p->s[p->i] == c) adv(p);
}

static void skip_type(P *p, const char *stops) {
    int depth = 0;

    while (p->s[p->i]) {
        char c = p->s[p->i];
        if (depth == 0 && strchr(stops, c)) return;
        if (c == '(' || c == '[' || c == '{' || c == '<') depth++;
        else if ((c == ')' || c == ']' || c == '}' || c == '>') && depth > 0) depth--;
        adv(p);
    }
}

static int peek_string_type(P *p) {
    int save = p->i;
    int ok;

    skip(p);
    ok = accept_word(p, "string");
    if (ok) {
        skip(p);
        if (wordchar((unsigned char)p->s[p->i])) ok = 0;
    }
    p->i = save;
    return ok;
}

static void skip_interface(P *p) {
    skip(p);
    if (wordchar((unsigned char)p->s[p->i])) ident(p);
    skip(p);
    if (p->s[p->i] == '<') skip_balanced(p, '<', '>');
    skip(p);
    if (p->s[p->i] == '{') skip_balanced(p, '{', '}');
}

enum { EX_NUM, EX_STR, EX_ID, EX_INDEX, EX_MEMBER, EX_CALL, EX_BIN, EX_UNARY,
       EX_INC };

/* Binary operators wider than a char (two-char tokens). */
enum { BIN_AND = 256, BIN_OR, BIN_EQ, BIN_NE, BIN_LE, BIN_GE };

typedef struct Expr Expr;
struct Expr {
    int kind;
    long num;
    const char *str;
    Expr *a;
    Expr *b;
    Expr *args[16];
    int nargs;
    int op;
    int optional;
    int delta;
};

static Expr expool[MAX_EXPR];
static int nexpr;

static Expr *new_expr(int kind) {
    Expr *e;

    if (nexpr >= MAX_EXPR) die("expression pool exhausted");
    e = &expool[nexpr++];
    memset(e, 0, sizeof *e);
    e->kind = kind;
    return e;
}

static Expr *ex_num(long v) {
    Expr *e = new_expr(EX_NUM);
    e->num = v;
    return e;
}

static Expr *ex_str(const char *s) {
    Expr *e = new_expr(EX_STR);
    e->str = s;
    return e;
}

static Expr *ex_id(const char *s) {
    Expr *e = new_expr(EX_ID);
    e->str = s;
    return e;
}

static Expr *ex_bin(int op, Expr *a, Expr *b) {
    Expr *e = new_expr(EX_BIN);
    e->op = op;
    e->a = a;
    e->b = b;
    return e;
}

static Expr *ex_call(Expr *fn, int optional) {
    Expr *e = new_expr(EX_CALL);
    e->a = fn;
    e->optional = optional;
    return e;
}

static Expr *ex_inc(const char *name, int delta) {
    Expr *e = new_expr(EX_INC);
    e->str = name;
    e->delta = delta;
    return e;
}

static Expr *parse_expr(P *p);

static Expr *parse_call(P *p, Expr *fn, int optional) {
    Expr *e = ex_call(fn, optional);

    expect(p, "(");
    skip(p);
    while (p->s[p->i] && p->s[p->i] != ')') {
        if (e->nargs >= 16) die("too many call arguments");
        e->args[e->nargs++] = parse_expr(p);
        skip(p);
        if (p->s[p->i] == ',') {
            adv(p);
            continue;
        }
        break;
    }
    expect(p, ")");
    return e;
}

static const char *catalog_path;

/* Read a whole file into an interned bundle string. */
static char *embed_file(const char *full) {
    FILE *f = fopen(full, "rb");
    if (!f) die("cannot embed %s: %s", full, strerror(errno));
    size_t cap = 8192;
    size_t n = 0;
    char *buf = malloc(cap);
    if (!buf) die("out of memory");
    for (;;) {
        if (n + 4096 > cap) {
            cap *= 2;
            char *grown = realloc(buf, cap);
            if (!grown) die("out of memory");
            buf = grown;
        }
        size_t got = fread(buf + n, 1, 4096, f);
        n += got;
        if (n > 65535) die("embedded resource %s exceeds 65535 bytes", full);
        if (got == 0) break;
    }
    if (ferror(f)) die("cannot read embedded resource %s", full);
    fclose(f);
    if (memchr(buf, 0, n)) die("embed %s contains NUL bytes", full);
    char *r = intern(buf, (int)n);
    free(buf);
    return r;
}

/* @"data.txt" embeds a file next to the source; @catalog embeds the
 * catalog the app injected for this module (--catalog). */
static char *embed_text(const char *rel) {
    char dir[4096];
    char full[4096];

    if (rel[0] == '/') {
        snprintf(full, sizeof full, "%s", rel);
    } else {
        snprintf(dir, sizeof dir, "%s", path);
        char *slash = strrchr(dir, '/');
        if (slash) *slash = '\0';
        else snprintf(dir, sizeof dir, ".");
        if (snprintf(full, sizeof full, "%s/%s", dir, rel) >= (int)sizeof full)
            die("embedded resource path is too long");
    }
    return embed_file(full);
}

static char *catalog_text(void) {
    static char *cached;

    if (cached) return cached;
    if (!catalog_path) die("@catalog requires --catalog");
    cached = embed_file(catalog_path);
    return cached;
}

static Expr *parse_primary(P *p) {
    char c;

    skip(p);
    c = p->s[p->i];
    if (c == '(') {
        Expr *e;
        adv(p);
        e = parse_expr(p);
        skip(p);
        expect(p, ")");
        return e;
    }
    if (c == '@') {
        adv(p);
        skip(p);
        if (p->s[p->i] != '"' && p->s[p->i] != '\'') {
            char *name = ident(p);
            if (strcmp(name, "catalog") == 0) return ex_str(catalog_text());
            die("unknown @%s", name);
        }
        return ex_str(embed_text(string_lit(p)));
    }
    if (c == '"' || c == '\'') return ex_str(string_lit(p));
    if (isdigit((unsigned char)c)) return ex_num(number_lit(p));
    if (isalpha((unsigned char)c) || c == '_' || c == '$') return ex_id(ident(p));
    die("bad expression");
    return NULL;
}

static Expr *parse_postfix(P *p) {
    Expr *e = parse_primary(p);

    for (;;) {
        skip(p);
        if (at(p, "?.")) {
            adv(p);
            adv(p);
            skip(p);
            if (p->s[p->i] == '(') {
                e = parse_call(p, e, 1);
            } else {
                Expr *m = new_expr(EX_MEMBER);
                m->a = e;
                m->str = ident(p);
                m->optional = 1;
                e = m;
            }
            continue;
        }
        if (p->s[p->i] == '.') {
            Expr *m;
            adv(p);
            m = new_expr(EX_MEMBER);
            m->a = e;
            m->str = ident(p);
            e = m;
            continue;
        }
        if (p->s[p->i] == '(') {
            e = parse_call(p, e, 0);
            continue;
        }
        if (p->s[p->i] == '[') {
            Expr *m;
            adv(p);
            m = new_expr(EX_INDEX);
            m->a = e;
            m->b = parse_expr(p);
            expect(p, "]");
            e = m;
            continue;
        }
        if (at(p, "++")) {
            adv(p);
            adv(p);
            if (e->kind == EX_ID) e = ex_inc(e->str, 1);
            continue;
        }
        if (at(p, "--")) {
            adv(p);
            adv(p);
            if (e->kind == EX_ID) e = ex_inc(e->str, -1);
            continue;
        }
        break;
    }
    return e;
}

static Expr *parse_unary(P *p) {
    skip(p);
    if (p->s[p->i] == '!') {
        Expr *e;
        adv(p);
        e = new_expr(EX_UNARY);
        e->op = '!';
        e->a = parse_unary(p);
        return e;
    }
    if (p->s[p->i] == '-') {
        Expr *e;
        adv(p);
        e = new_expr(EX_UNARY);
        e->op = '-';
        e->a = parse_unary(p);
        return e;
    }
    return parse_postfix(p);
}

static Expr *parse_binary(P *p, int minprec) {
    Expr *left = parse_unary(p);

    for (;;) {
        int op = 0;
        int prec = 0;
        int ntok = 1;

        skip(p);
        if (at(p, "&&")) { op = BIN_AND; prec = 1; ntok = 2; }
        else if (at(p, "||")) { op = BIN_OR; prec = 1; ntok = 2; }
        else if (at(p, "==")) { op = BIN_EQ; prec = 2; ntok = 2; }
        else if (at(p, "!=")) { op = BIN_NE; prec = 2; ntok = 2; }
        else if (at(p, "<=")) { op = BIN_LE; prec = 3; ntok = 2; }
        else if (at(p, ">=")) { op = BIN_GE; prec = 3; ntok = 2; }
        else if (p->s[p->i] == '<') { op = '<'; prec = 3; }
        else if (p->s[p->i] == '>') { op = '>'; prec = 3; }
        else if (p->s[p->i] == '+' || p->s[p->i] == '-') { op = p->s[p->i]; prec = 4; }
        else if (p->s[p->i] == '*' || p->s[p->i] == '/' || p->s[p->i] == '%') {
            op = p->s[p->i];
            prec = 5;
        }
        if (!op || prec <= minprec) break;
        for (int k = 0; k < ntok; k++) adv(p);
        left = ex_bin(op, left, parse_binary(p, prec));
    }
    return left;
}

static Expr *parse_expr(P *p) {
    return parse_binary(p, 0);
}

enum { ND_ELEM, ND_FRAG, ND_TEXT, ND_EXPR };

typedef struct {
    const char *name;
    Expr *val;
} Attr;

typedef struct {
    unsigned char key;
    unsigned char type;
    const char *str;
    int code_off;
    int code_len;
    int int_value;
} PackSem;

typedef struct Node Node;
struct Node {
    int kind;
    int out_kind;
    const char *name;
    Attr attrs[MAX_ATTR];
    int nattrs;
    Node *kids[MAX_KIDS];
    int nkids;
    const char *text;
    Expr *expr;
    PackSem sem[BUNDLE_MAX_SEM];
    int nsem;
    int slots[BUNDLE_MAX_SLOTS];
    unsigned char slotflags[BUNDLE_MAX_SLOTS];
    unsigned int slotcode_off[BUNDLE_MAX_SLOTS];
    unsigned short slotcode_len[BUNDLE_MAX_SLOTS];
    int nslots;
    const char *embed;
};

static Node nodepool[MAX_NODE];
static int nnode;

static Node *new_node(int kind) {
    Node *n;

    if (nnode >= MAX_NODE) die("node pool exhausted");
    n = &nodepool[nnode++];
    memset(n, 0, sizeof *n);
    n->kind = kind;
    return n;
}

static void add_kid(Node *n, Node *kid) {
    if (n->nkids >= MAX_KIDS) die("too many children");
    n->kids[n->nkids++] = kid;
}

static const char *intern_text(const char *s, int n) {
    int i;
    int allws = 1;
    int hasnl = 0;
    char buf[1024];
    int m = 0;

    for (i = 0; i < n; i++) {
        if (!isspace((unsigned char)s[i])) allws = 0;
        if (s[i] == '\n') hasnl = 1;
    }
    if (allws) return NULL;
    if (!hasnl) return intern(s, n);
    for (i = 0; i < n; i++) {
        if (isspace((unsigned char)s[i])) {
            if (m > 0 && buf[m - 1] != ' ' && m < (int)sizeof buf - 1) buf[m++] = ' ';
        } else if (m < (int)sizeof buf - 1) {
            buf[m++] = s[i];
        }
    }
    while (m > 0 && buf[m - 1] == ' ') m--;
    if (m == 0) return NULL;
    return intern(buf, m);
}

static void parse_children(P *p, const char *closing, Node *parent);

static int jsx_depth;

static Node *parse_jsx_inner(P *p) {
    Node *el;
    char *name;

    expect(p, "<");
    skip(p);
    if (p->s[p->i] == '>') {
        adv(p);
        el = new_node(ND_FRAG);
        parse_children(p, NULL, el);
        return el;
    }
    name = ident(p);
    el = new_node(ND_ELEM);
    el->name = name;
    for (;;) {
        skip(p);
        if (accept(p, "/>")) return el;
        if (accept(p, ">")) {
            parse_children(p, name, el);
            return el;
        }
        {
            char *an = attr_name(p);
            Expr *av = NULL;
            skip(p);
            if (accept(p, "=")) {
                skip(p);
                if (p->s[p->i] == '"' || p->s[p->i] == 0x27) {
                    av = ex_str(string_lit(p));
                } else if (accept(p, "{")) {
                    av = parse_expr(p);
                    skip(p);
                    expect(p, "}");
                } else {
                    av = parse_expr(p);
                }
            } else {
                av = ex_str("true");
            }
            if (el->nattrs >= MAX_ATTR) die("too many attributes");
            el->attrs[el->nattrs].name = an;
            el->attrs[el->nattrs].val = av;
            el->nattrs++;
        }
    }
}

static Node *parse_jsx(P *p) {
    Node *n;

    if (++jsx_depth > BUNDLE_MAX_DEPTH) die("JSX nesting too deep");
    n = parse_jsx_inner(p);
    jsx_depth--;
    return n;
}

static void parse_children(P *p, const char *closing, Node *parent) {
    for (;;) {
        int start = p->i;
        while (p->s[p->i] && p->s[p->i] != '<' && p->s[p->i] != '{') adv(p);
        if (p->i > start) {
            const char *t = intern_text(p->s + start, p->i - start);
            if (t) {
                Node *n = new_node(ND_TEXT);
                n->text = t;
                add_kid(parent, n);
            }
        }
        if (!p->s[p->i]) die("unterminated JSX");
        if (p->s[p->i] == '{') {
            Node *n;
            Expr *e;
            adv(p);
            e = parse_expr(p);
            skip(p);
            expect(p, "}");
            n = new_node(ND_EXPR);
            n->expr = e;
            add_kid(parent, n);
            continue;
        }
        if (at(p, "</")) {
            adv(p);
            adv(p);
            skip(p);
            if (!closing) {
                expect(p, ">");
                return;
            }
            {
                char *n = ident(p);
                if (strcmp(n, closing) != 0) die("mismatched closing tag %s", n);
                skip(p);
                expect(p, ">");
                return;
            }
        }
        add_kid(parent, parse_jsx(p));
    }
}

enum { ST_CONST, ST_EXPR, ST_ASSIGN, ST_IF, ST_RETURN, ST_LET, ST_WHILE };

typedef struct Handler Handler;

typedef struct {
    int kind;
    const char *name;
    Expr *ex;
    Expr *tgt;
    Handler *body1;
    Handler *body2;
} Stmt;

struct Handler {
    Stmt st[MAX_STMT];
    int n;
    const char *params[4];
    unsigned char paramstr[4];
    int nparams;
};

typedef struct {
    const char *name;
    Expr *def;
} Prop;

typedef struct {
    const char *name;
    Prop props[MAX_PROPS];
    int nprops;
    const char *svar[MAX_STATE];
    const char *setter[MAX_STATE];
    Expr *sinit[MAX_STATE];
    const char *dkey[MAX_STATE];
    int asize[MAX_STATE];
    unsigned char skind[MAX_STATE];
    const char *sprefix[MAX_STATE];
    int nstate;
    const char *hname[MAX_HANDLERS];
    Handler *handlers[MAX_HANDLERS];
    int nhandlers;
    Node *ret;
    Handler *body;
    int is_default;
} Component;

typedef struct {
    const char *alias;
    const char *id;
} Import;

static Import imports[MAX_COMP];
static int nimport;
static const char *app_id;
static int library_mode;
static int library_emit;
static int probe_mode;

static int import_index(const char *alias) {
    for (int i = 0; i < nimport; i++)
        if (strcmp(imports[i].alias, alias) == 0) return i;
    return -1;
}

typedef struct {
    const char *mid;
    const char *name;
    unsigned char retstr;
    unsigned char parammask;
    unsigned char arity;
} ExportSig;

static ExportSig export_sigs[256];
static int nexport_sig;

static const ExportSig *export_sig(int imp) {
    if (imp < 0) return NULL;
    for (int i = 0; i < nexport_sig; i++)
        if (strcmp(export_sigs[i].mid, imports[imp].id) == 0 &&
            strcmp(export_sigs[i].name, imports[imp].alias) == 0)
            return &export_sigs[i];
    if (!probe_mode) die("missing export signature for %s from %s; use --module-images",
                         imports[imp].alias, imports[imp].id);
    return NULL;
}

static void add_import(const char *alias, const char *ref) {
    char id[256];
    size_t n = strlen(ref);
    if (n >= 3 && (strcmp(ref + n - 3, ".zx") == 0 ||
        strcmp(ref + n - 3, ".ao") == 0))
        n -= 3;
    if (!n || n >= sizeof id) die("bad module reference %s", ref);
    memcpy(id, ref, n);
    id[n] = 0;
    if (nimport >= (int)(sizeof imports / sizeof imports[0]))
        die("too many module imports");
    imports[nimport].alias = intern(alias, (int)strlen(alias));
    imports[nimport].id = intern(id, (int)strlen(id));
    nimport++;
}

static unsigned int rd16_img(const unsigned char *d, size_t *p, size_t len,
                             const char *path) {
    if (*p + 2 > len) die("%s: truncated module image", path);
    unsigned int v = d[*p] | ((unsigned int)d[*p + 1] << 8);
    *p += 2;
    return v;
}

static const char *rdstr_img(const unsigned char *d, size_t *p, size_t len,
                             const char *path) {
    unsigned int n = rd16_img(d, p, len, path);
    if (*p + n > len) die("%s: truncated module image", path);
    const char *s = intern((const char *)d + *p, (int)n);
    *p += n;
    return s;
}

/* Load export signatures from packed library images so module calls
 * compile with exact argument and return kinds. */
static void load_module_image(const char *id, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) die("cannot read module image %s: %s", path, strerror(errno));
    size_t cap = 65536;
    size_t len = 0;
    unsigned char *d = malloc(cap);
    if (!d) die("out of memory");
    for (;;) {
        if (len + 4096 > cap) {
            cap *= 2;
            unsigned char *grown = realloc(d, cap);
            if (!grown) die("out of memory");
            d = grown;
        }
        size_t got = fread(d + len, 1, 4096, f);
        len += got;
        if (got == 0) break;
    }
    if (ferror(f)) die("cannot read module image %s", path);
    fclose(f);
    if (len < 8 || memcmp(d, ZX_LIBRARY_MAGIC, 4) ||
        d[4] != ZX_LIBRARY_VERSION)
        die("%s: not a version %d library image", path,
            (int)ZX_LIBRARY_VERSION);
    size_t p = 8;
    while (p < len) {
        unsigned char tag = d[p++];
        if (tag == REC_END) break;
        if (tag == REC_APP_ID) {
            if (strcmp(rdstr_img(d, &p, len, path), id))
                die("%s: module identity does not match %s", path, id);
        } else if (tag == REC_IMPORT) {
            rdstr_img(d, &p, len, path);
            rdstr_img(d, &p, len, path);
        } else if (tag == REC_EXPORT) {
            const char *name = rdstr_img(d, &p, len, path);
            if (p + 3 > len) die("%s: truncated export", path);
            unsigned char pub = d[p++];
            unsigned char mask = d[p++];
            unsigned char arity = d[p++];
            unsigned int codelen = rd16_img(d, &p, len, path);
            if (pub > 2) die("%s: invalid export kind for %s", path, name);
            if (arity > 4 || (mask >> arity))
                die("%s: invalid export signature for %s", path, name);
            if (p + codelen > len) die("%s: truncated export code", path);
            p += codelen;
            if (nexport_sig >= (int)(sizeof export_sigs / sizeof export_sigs[0]))
                die("too many module exports");
            for (int i = 0; i < nexport_sig; i++)
                if (strcmp(export_sigs[i].mid, id) == 0 &&
                    strcmp(export_sigs[i].name, name) == 0)
                    die("%s: duplicate export %s", path, name);
            ExportSig *s = &export_sigs[nexport_sig++];
            s->mid = intern(id, (int)strlen(id));
            s->name = name;
            s->retstr = pub == 2;
            s->parammask = mask;
            s->arity = arity;
        } else if (tag == REC_STRPOOL) {
            unsigned int count = rd16_img(d, &p, len, path);
            for (unsigned int i = 0; i < count; i++)
                rdstr_img(d, &p, len, path);
        } else {
            die("%s: unexpected library record 0x%02x", path, (int)tag);
        }
    }
    free(d);
}

static Component comps[MAX_COMP];
static int ncomp;
static Handler handler_pool[MAX_HANDLERS * 4];
static int nhandler_pool;
static Node *root;
static const char *default_name;

static int ends_with(const char *s, const char *suffix) {
    size_t n = strlen(s);
    size_t m = strlen(suffix);

    return n >= m && strcmp(s + n - m, suffix) == 0;
}

static void load_css_import(const char *ref) {
    char full[4096];
    const char *slash = strrchr(path, '/');

    if (ref[0] == '/') {
        snprintf(full, sizeof full, "%s", ref);
    } else if (slash) {
        int dir = (int)(slash - path + 1);
        snprintf(full, sizeof full, "%.*s%s", dir, path, ref);
    } else {
        snprintf(full, sizeof full, "%s", ref);
    }
    css_add_file(full);
}

static Handler *new_handler(void) {
    Handler *h;

    if (nhandler_pool >= (int)(sizeof handler_pool / sizeof handler_pool[0]))
        die("handler pool exhausted");
    h = &handler_pool[nhandler_pool++];
    memset(h, 0, sizeof *h);
    return h;
}

static void parse_stmt(P *p, Handler *h);

static Handler *parse_single_stmt(P *p) {
    Handler *h = new_handler();

    parse_stmt(p, h);
    return h;
}

static Handler *parse_block(P *p) {
    Handler *h = new_handler();

    expect(p, "{");
    for (;;) {
        skip(p);
        if (p->s[p->i] == '}') {
            adv(p);
            return h;
        }
        parse_stmt(p, h);
    }
}

static void parse_stmt(P *p, Handler *h) {
    skip(p);
    if (p->s[p->i] == ';') {
        adv(p);
        return;
    }
    if (accept_word(p, "const")) {
        char *name = ident(p);
        Expr *e;
        skip(p);
        expect(p, "=");
        e = parse_expr(p);
        skip(p);
        accept(p, ";");
        if (h->n >= MAX_STMT) die("too many handler statements");
        h->st[h->n].kind = ST_CONST;
        h->st[h->n].name = name;
        h->st[h->n].ex = e;
        h->n++;
        return;
    }
    if (accept_word(p, "let")) {
        char *name = ident(p);
        Expr *e = NULL;
        skip(p);
        if (p->s[p->i] == '=') {
            adv(p);
            e = parse_expr(p);
            skip(p);
        }
        accept(p, ";");
        if (h->n >= MAX_STMT) die("too many handler statements");
        h->st[h->n].kind = ST_LET;
        h->st[h->n].name = name;
        h->st[h->n].ex = e;
        h->n++;
        return;
    }
    if (accept_word(p, "return")) {
        Expr *e;
        skip(p);
        e = p->s[p->i] == ';' ? NULL : parse_expr(p);
        skip(p);
        accept(p, ";");
        if (h->n >= MAX_STMT) die("too many handler statements");
        h->st[h->n].kind = ST_RETURN;
        h->st[h->n].ex = e;
        h->n++;
        return;
    }
    if (accept_word(p, "if")) {
        Stmt *st;
        Expr *cond;

        expect(p, "(");
        cond = parse_expr(p);
        expect(p, ")");
        if (h->n >= MAX_STMT) die("too many handler statements");
        st = &h->st[h->n++];
        st->kind = ST_IF;
        st->ex = cond;
        skip(p);
        st->body1 = p->s[p->i] == '{' ? parse_block(p) : parse_single_stmt(p);
        skip(p);
        if (accept_word(p, "else")) {
            skip(p);
            if (accept_word(p, "if")) {
                /* else-if chains nest each level in its own handler */
                Handler *outer = NULL;
                Stmt *cur = NULL;
                for (;;) {
                    Handler *eh = new_handler();
                    if (cur) cur->body2 = eh;
                    else outer = eh;
                    if (eh->n >= MAX_STMT) die("too many handler statements");
                    Stmt *eif = &eh->st[eh->n++];
                    eif->kind = ST_IF;
                    expect(p, "(");
                    eif->ex = parse_expr(p);
                    expect(p, ")");
                    skip(p);
                    eif->body1 = p->s[p->i] == '{' ? parse_block(p) : parse_single_stmt(p);
                    skip(p);
                    cur = eif;
                    if (!accept_word(p, "else")) break;
                    skip(p);
                    if (!accept_word(p, "if")) {
                        cur->body2 = p->s[p->i] == '{' ? parse_block(p) : parse_single_stmt(p);
                        break;
                    }
                }
                st->body2 = outer;
            } else if (p->s[p->i] != '{') {
                st->body2 = parse_single_stmt(p);
            } else {
                st->body2 = parse_block(p);
            }
        }
        return;
    }
    if (accept_word(p, "while")) {
        Stmt *st;
        Expr *cond;

        expect(p, "(");
        cond = parse_expr(p);
        expect(p, ")");
        if (h->n >= MAX_STMT) die("too many handler statements");
        st = &h->st[h->n++];
        st->kind = ST_WHILE;
        st->ex = cond;
        skip(p);
        st->body1 = p->s[p->i] == '{' ? parse_block(p) : parse_single_stmt(p);
        return;
    }
    {
        Expr *e = parse_expr(p);
        skip(p);
        if (accept(p, "=")) {
            Expr *rhs = parse_expr(p);
            skip(p);
            accept(p, ";");
            if (e->kind != EX_ID && e->kind != EX_INDEX)
                die("assignment target must be a variable");
            if (h->n >= MAX_STMT) die("too many handler statements");
            h->st[h->n].kind = ST_ASSIGN;
            h->st[h->n].tgt = e;
            h->st[h->n].ex = rhs;
            h->n++;
            return;
        }
        accept(p, ";");
        if (h->n >= MAX_STMT) die("too many handler statements");
        h->st[h->n].kind = ST_EXPR;
        h->st[h->n].ex = e;
        h->n++;
    }
}

static void parse_handler_body(P *p, Handler *h) {
    expect(p, "{");
    for (;;) {
        skip(p);
        if (p->s[p->i] == '}') {
            adv(p);
            return;
        }
        parse_stmt(p, h);
    }
}

static Component *parse_component(P *p) {
    Component *c;

    if (ncomp >= MAX_COMP) die("too many components");
    c = &comps[ncomp++];
    memset(c, 0, sizeof *c);
    c->body = new_handler();
    c->name = ident(p);
    skip(p);
    expect(p, "(");
    skip(p);
    if (p->s[p->i] == '{') {
        adv(p);
        for (;;) {
            char *pn;
            Expr *def = NULL;
            skip(p);
            if (p->s[p->i] == '}') {
                adv(p);
                break;
            }
            pn = ident(p);
            skip(p);
            if (p->s[p->i] == '?') {
                adv(p);
                skip(p);
            }
            if (p->s[p->i] == ':') {
                adv(p);
                skip_type(p, ",}");
                skip(p);
            }
            if (p->s[p->i] == '=') {
                adv(p);
                def = parse_expr(p);
                skip(p);
            }
            if (c->nprops >= MAX_PROPS) die("too many props");
            c->props[c->nprops].name = pn;
            c->props[c->nprops].def = def;
            c->nprops++;
            if (p->s[p->i] == ',') {
                adv(p);
                continue;
            }
            if (p->s[p->i] == '}') {
                adv(p);
                break;
            }
            die("bad props pattern");
        }
    } else {
        while (p->s[p->i] && p->s[p->i] != ')') {
            if (c->body->nparams >= 4) die("too many parameters");
            char *pn = ident(p);
            skip(p);
            if (p->s[p->i] == ':') {
                adv(p);
                c->body->paramstr[c->body->nparams] =
                    (unsigned char)peek_string_type(p);
                skip_type(p, ",)");
            } else {
                c->body->paramstr[c->body->nparams] = 0;
            }
            if (c->nprops >= MAX_PROPS) die("too many props");
            c->props[c->nprops].name = pn;
            c->props[c->nprops].def = NULL;
            c->nprops++;
            c->body->params[c->body->nparams++] = pn;
            skip(p);
            if (p->s[p->i] == ',') {
                adv(p);
                skip(p);
            }
        }
    }
    skip(p);
    if (p->s[p->i] == ':') {
        adv(p);
        skip_type(p, ")");
    }
    skip(p);
    expect(p, ")");
    skip(p);
    if (p->s[p->i] == ':') {
        adv(p);
        skip_type(p, "{");
    }
    skip(p);
    expect(p, "{");
    for (;;) {
        skip(p);
        if (p->s[p->i] == '}') {
            adv(p);
            return c;
        }
        if (accept_word(p, "const")) {
            skip(p);
            if (p->s[p->i] == '[') {
                char *var;
                char *setter;
                Expr *init;
                adv(p);
                var = ident(p);
                skip(p);
                expect(p, ",");
                setter = ident(p);
                skip(p);
                expect(p, "]");
                expect(p, "=");
                skip(p);
                const char *dkey = NULL;
                if (accept_word(p, "useData")) {
                    expect(p, "(");
                    dkey = string_lit(p);
                    skip(p);
                    expect(p, ",");
                    skip(p);
                    init = parse_expr(p);
                    skip(p);
                    expect(p, ")");
                } else {
                    expect(p, "useState");
                    expect(p, "(");
                    init = parse_expr(p);
                    skip(p);
                    expect(p, ")");
                }
                skip(p);
                accept(p, ";");
                if (c->nstate >= MAX_STATE) die("too many state variables");
                c->svar[c->nstate] = var;
                c->setter[c->nstate] = setter;
                c->sinit[c->nstate] = init;
                c->dkey[c->nstate] = dkey;
                c->skind[c->nstate] = init && init->kind == EX_STR ? 1 : 0;
                c->nstate++;
                continue;
            }
            {
                char *name = ident(p);
                skip(p);
                expect(p, "=");
                skip(p);
                if (accept_word(p, "useStateStrings")) {
                    long n;
                    const char *prefix, *init_s;
                    Expr *se;

                    skip(p);
                    expect(p, "(");
                    n = number_lit(p);
                    skip(p);
                    expect(p, ",");
                    skip(p);
                    prefix = string_lit(p);
                    skip(p);
                    expect(p, ",");
                    skip(p);
                    init_s = string_lit(p);
                    skip(p);
                    expect(p, ")");
                    skip(p);
                    accept(p, ";");
                    if (n < 1 || n > MAX_STATE)
                        die("useStateStrings size out of range");
                    if (c->nstate >= MAX_STATE) die("too many state variables");
                    se = ex_str(init_s);
                    c->svar[c->nstate] = name;
                    c->setter[c->nstate] = NULL;
                    c->sinit[c->nstate] = se;
                    c->asize[c->nstate] = (int)n;
                    c->skind[c->nstate] = 1;
                    c->sprefix[c->nstate] = prefix;
                    c->nstate++;
                    continue;
                }
                if (accept_word(p, "useStateArray")) {
                    long n;

                    skip(p);
                    expect(p, "(");
                    n = number_lit(p);
                    skip(p);
                    expect(p, ")");
                    skip(p);
                    accept(p, ";");
                    if (n < 1 || n > MAX_STATE)
                        die("useStateArray size out of range");
                    if (c->nstate >= MAX_STATE) die("too many state variables");
                    c->svar[c->nstate] = name;
                    c->setter[c->nstate] = NULL;
                    c->sinit[c->nstate] = NULL;
                    c->asize[c->nstate] = (int)n;
                    c->nstate++;
                    continue;
                }
                if (p->s[p->i] == '(') {
                    Handler *h;
                    adv(p);
                    h = new_handler();
                    for (;;) {
                        skip(p);
                        if (p->s[p->i] == ')') {
                            adv(p);
                            break;
                        }
                        if (h->nparams >= 4) die("too many handler parameters");
                        h->params[h->nparams] = ident(p);
                        h->paramstr[h->nparams] = 0;
                        skip(p);
                        if (p->s[p->i] == ':') {
                            adv(p);
                            h->paramstr[h->nparams] =
                                (unsigned char)peek_string_type(p);
                            skip_type(p, ",)");
                        }
                        h->nparams++;
                        skip(p);
                        if (p->s[p->i] == ',') {
                            adv(p);
                            continue;
                        }
                        expect(p, ")");
                        break;
                    }
                    skip(p);
                    expect(p, "=>");
                    skip(p);
                    if (p->s[p->i] == '{') {
                        parse_handler_body(p, h);
                    } else {
                        Expr *e = parse_expr(p);
                        h->st[0].kind = ST_EXPR;
                        h->st[0].ex = e;
                        h->n = 1;
                        skip(p);
                        accept(p, ";");
                    }
                    if (c->nhandlers >= MAX_HANDLERS) die("too many handlers");
                    c->hname[c->nhandlers] = name;
                    c->handlers[c->nhandlers] = h;
                    c->nhandlers++;
                } else {
                    Expr *e = parse_expr(p);
                    if (c->body->n >= MAX_STMT) die("too many statements");
                    c->body->st[c->body->n].kind = ST_CONST;
                    c->body->st[c->body->n].name = name;
                    c->body->st[c->body->n].ex = e;
                    c->body->n++;
                    skip(p);
                    accept(p, ";");
                }
                continue;
            }
        }
        if (accept_word(p, "return")) {
            int paren = 0;
            skip(p);
            if (p->s[p->i] == '(') {
                adv(p);
                paren = 1;
                skip(p);
            }
            if (p->s[p->i] == '<') {
                c->ret = parse_jsx(p);
                skip(p);
                if (paren) expect(p, ")");
                skip(p);
                accept(p, ";");
                continue;
            }
            {
                Expr *e = parse_expr(p);
                skip(p);
                if (paren) expect(p, ")");
                skip(p);
                accept(p, ";");
                if (c->body->n >= MAX_STMT) die("too many statements");
                c->body->st[c->body->n].kind = ST_RETURN;
                c->body->st[c->body->n].ex = e;
                c->body->n++;
                continue;
            }
        }
        parse_stmt(p, c->body);
    }
    return c;
}

static char metadata_keys[BUNDLE_MAX_META][BUNDLE_MAX_META_KEY];
static char metadata_values[BUNDLE_MAX_META][BUNDLE_MAX_META_VALUE];
static int metadata_count;
static const char *metadata_id;
typedef struct {
    int id;
    int format;
    int len;
    unsigned char data[BUNDLE_MAX_ASSET];
} PackedAsset;
static PackedAsset packed_assets[2];
static int packed_asset_count;

static int metadata_known(const char *key) {
    for (int i = 0; i < metadata_count; i++)
        if (!strcmp(metadata_keys[i], key)) return 1;
    return 0;
}

static void metadata_add(const char *key, const char *value) {
    int n;

    if (metadata_count >= BUNDLE_MAX_META) die("too many metadata values");
    n = snprintf(metadata_keys[metadata_count], BUNDLE_MAX_META_KEY, "%s", key);
    if (n < 0 || n >= BUNDLE_MAX_META_KEY) die("metadata key is too long: %s", key);
    if (metadata_known(key)) die("duplicate metadata key: %s", key);
    n = snprintf(metadata_values[metadata_count], BUNDLE_MAX_META_VALUE, "%s", value);
    if (n < 0 || n >= BUNDLE_MAX_META_VALUE) die("metadata value is too long: %s", key);
    metadata_count++;
}

static void load_ziran_asset(int id, const char *ref) {
    char full[4096];
    const char *slash = strrchr(path, '/');
    PackedAsset *a;
    FILE *f;
    size_t n;

    if (id != ASSET_ICON && id != ASSET_SOCIAL_IMAGE) die("bad asset kind");
    for (int i = 0; i < packed_asset_count; i++)
        if (packed_assets[i].id == id) die("duplicate asset");
    if (packed_asset_count >= 2) die("too many embedded images");
    if (ref[0] == '/') {
        snprintf(full, sizeof full, "%s", ref);
    } else if (slash) {
        int dir = (int)(slash - path + 1);
        snprintf(full, sizeof full, "%.*s%s", dir, path, ref);
    } else {
        snprintf(full, sizeof full, "%s", ref);
    }
    f = fopen(full, "rb");
    if (!f) die("cannot open asset %s", full);
    a = &packed_assets[packed_asset_count];
    n = fread(a->data, 1, BUNDLE_MAX_ASSET + 1, f);
    if (ferror(f) || n > BUNDLE_MAX_ASSET || fgetc(f) != EOF) {
        fclose(f); die("asset is too large: %s", ref);
    }
    fclose(f);
    a->id = id;
    a->len = (int)n;
    a->format = 0;
    if (n >= 8 && !memcmp(a->data, "\x89PNG\x0d\x0a\x1a\x0a", 8)) a->format = IMAGE_PNG;
    else if (n >= 3 && !memcmp(a->data, "\xff\xd8\xff", 3)) a->format = IMAGE_JPEG;
    else if (n >= 12 && !memcmp(a->data, "RIFF", 4) && !memcmp(a->data + 8, "WEBP", 4)) a->format = IMAGE_WEBP;
    if (!a->format) die("icon must be PNG, JPEG or WebP: %s", ref);
    packed_asset_count++;
}

static void parse_ziran_list(P *p, const char *key) {
    char item[BUNDLE_MAX_META_KEY + 8];
    int n = 0;

    expect(p, "[");
    skip(p);
    while (p->s[p->i] != ']') {
        const char *value = string_lit(p);
        if (n >= 64) die("too many metadata list values");
        snprintf(item, sizeof item, "%s.%d", key, n++);
        metadata_add(item, value);
        skip(p);
        if (p->s[p->i] == ',') {
            adv(p); skip(p);
            if (p->s[p->i] == ']') break;
            continue;
        }
        break;
    }
    expect(p, "]");
    if (!n) die("metadata list cannot be empty: %s", key);
}

static void parse_ziran_object(P *p, const char *prefix) {
    char key[BUNDLE_MAX_META_KEY];

    expect(p, "{");
    skip(p);
    if (p->s[p->i] == '}') { adv(p); return; }
    for (;;) {
        char *name = ident(p);
        int n;
        skip(p);
        expect(p, ":");
        if (prefix && *prefix) n = snprintf(key, sizeof key, "%s.%s", prefix, name);
        else n = snprintf(key, sizeof key, "%s", name);
        if (n < 0 || n >= (int)sizeof key) die("metadata key is too long");
        skip(p);
        if (p->s[p->i] == '{') parse_ziran_object(p, key);
        else if (p->s[p->i] == '[') parse_ziran_list(p, key);
        else if (p->s[p->i] == 0x22 || p->s[p->i] == 0x27) {
            const char *value = string_lit(p);
            metadata_add(key, value);
            if (!strcmp(key, "icon")) load_ziran_asset(ASSET_ICON, value);
            else if (!strcmp(key, "social.og.image")) load_ziran_asset(ASSET_SOCIAL_IMAGE, value);
            else if (!strcmp(key, "id")) metadata_id = value;
        }
        else if (isdigit((unsigned char)p->s[p->i])) {
            char value[32];
            snprintf(value, sizeof value, "%ld", number_lit(p));
            metadata_add(key, value);
        } else if (accept_word(p, "true")) metadata_add(key, "true");
        else if (accept_word(p, "false")) metadata_add(key, "false");
        else die("metadata values must be constants");
        skip(p);
        if (p->s[p->i] == ',') {
            adv(p); skip(p);
            if (p->s[p->i] == '}') { adv(p); break; }
            continue;
        }
        if (p->s[p->i] == '}') { adv(p); break; }
        die("bad metadata object");
    }
}

static int valid_image_id(const char *id) {
    int chars = 0;
    const char *segment = id;

    for (; *id; id++) {
        if (*id == '/') {
            int dot_only = chars > 0;
            for (const char *q = segment; dot_only && q < id; q++) if (*q != '.') dot_only = 0;
            if (!chars || dot_only) return 0;
            segment = id + 1;
            chars = 0;
            continue;
        }
        if (!(isalnum((unsigned char)*id) || *id == '_' || *id == '.' || *id == '-')) return 0;
        chars++;
    }
    if (!chars || strcmp(segment, ".") == 0 || strcmp(segment, "..") == 0) return 0;
    return 1;
}

static void skip_type_atom(P *p) {
    skip(p);
    if (accept_word(p, "typeof")) {
        skip_type_atom(p);
        return;
    }
    if (p->s[p->i] == '"' || p->s[p->i] == '\'') {
        string_lit(p);
        skip(p);
        return;
    }
    if (isdigit((unsigned char)p->s[p->i])) {
        while (wordchar((unsigned char)p->s[p->i])) adv(p);
        skip(p);
        return;
    }
    ident(p);
    skip(p);
    while (accept(p, ".")) {
        ident(p);
        skip(p);
    }
    if (accept(p, "<")) {
        int depth = 1;
        while (depth) {
            skip(p);
            char c = p->s[p->i];
            if (!c) die("unterminated type parameter list");
            if (c == '<') {
                adv(p);
                depth++;
            } else if (c == '>') {
                adv(p);
                depth--;
            } else if (c == '"' || c == '\'') {
                string_lit(p);
            } else {
                adv(p);
            }
        }
        skip(p);
    }
    while (accept(p, "[")) {
        expect(p, "]");
        skip(p);
    }
}

/* `export const ziran: SomeType = ...` — type annotations carry no bundle data. */
static void skip_type_reference(P *p) {
    for (;;) {
        skip_type_atom(p);
        skip(p);
        if (!accept(p, "|")) return;
    }
}

static void parse_metadata(P *p) {
    skip(p);
    if (accept(p, ":")) skip_type_reference(p);
    expect(p, "=");
    parse_ziran_object(p, "");
    if (metadata_id && !valid_image_id(metadata_id)) die("invalid metadata id: %s", metadata_id);
    skip(p);
    accept(p, ";");
}
static void parse_program(P *p) {
    for (;;) {
        skip(p);
        if (!p->s[p->i]) return;
        if (accept_word(p, "import")) {
            skip(p);
            if (p->s[p->i] == '{') {
                char *names[16];
                int nnames = 0;
                adv(p);
                for (;;) {
                    skip(p);
                    if (p->s[p->i] == '}') { adv(p); break; }
                    if (nnames >= 16) die("too many imported names");
                    names[nnames++] = ident(p);
                    skip(p);
                    if (p->s[p->i] == ',') { adv(p); continue; }
                    if (p->s[p->i] == '}') { adv(p); break; }
                    die("bad import list");
                }
                skip(p);
                if (accept_word(p, "from")) {
                    skip(p);
                    char *ref = string_lit(p);
                    for (int i = 0; i < nnames; i++) {
                        if (strcmp(ref, "ziran") && !ends_with(ref, ".css"))
                            add_import(names[i], ref);
                    }
                    if (ends_with(ref, ".css")) load_css_import(ref);
                }
            } else if (isalpha((unsigned char)p->s[p->i]) ||
                       p->s[p->i] == '_' || p->s[p->i] == '$') {
                char *name = ident(p);
                skip(p);
                if (accept_word(p, "from")) {
                    skip(p);
                    char *ref = string_lit(p);
                    if (ends_with(ref, ".css")) load_css_import(ref);
                    else add_import(name, ref);
                }
            } else if (p->s[p->i] == 0x22 || p->s[p->i] == 0x27) {
                char *ref = string_lit(p);
                if (ends_with(ref, ".css")) load_css_import(ref);
            }
            skip_to(p, ';');
            continue;
        }
        if (accept_word(p, "export")) {
            skip(p);
            if (accept_word(p, "const")) {
                char *name = ident(p);
                if (!strcmp(name, "ziran")) {
                    skip(p);
                    parse_metadata(p);
                    continue;
                }
                die("unsupported exported constant: %s", name);
            }
            if (accept_word(p, "interface")) {
                skip_interface(p);
                continue;
            }
            if (accept_word(p, "function")) {
                parse_component(p);
                continue;
            }
            if (accept_word(p, "default")) {
                skip(p);
                if (accept_word(p, "function")) {
                    parse_component(p)->is_default = 1;
                    continue;
                }
                if (isalpha((unsigned char)p->s[p->i]) || p->s[p->i] == '_' ||
                    p->s[p->i] == '$') {
                    default_name = ident(p);
                    skip(p);
                    accept(p, ";");
                    continue;
                }
                int paren = 0;
                if (p->s[p->i] == '(') {
                    adv(p);
                    paren = 1;
                }
                root = parse_jsx(p);
                skip(p);
                if (paren) expect(p, ")");
                skip(p);
                accept(p, ";");
                continue;
            }
            die("unsupported export");
        }
        if (accept_word(p, "interface")) {
            skip_interface(p);
            continue;
        }
        if (accept_word(p, "function")) {
            parse_component(p);
            continue;
        }
        skip_to(p, ';');
    }
}

static Expr *attr(Node *n, const char *name) {
    if (!n) return NULL;
    for (int i = 0; i < n->nattrs; i++)
        if (strcmp(n->attrs[i].name, name) == 0) return n->attrs[i].val;
    return NULL;
}

static Component *find_component(const char *name) {
    for (int i = 0; i < ncomp; i++)
        if (strcmp(comps[i].name, name) == 0) return &comps[i];
    return NULL;
}

typedef struct {
    Component *comp;
    Expr *props[MAX_PROPS];
    int slots[MAX_STATE];
    const char *eachvar;
} Scope;

static int eval_const(Expr *e, Scope *sc, long *out) {
    long a, b;

    if (!e) return 0;
    switch (e->kind) {
    case EX_NUM:
        *out = e->num;
        return 1;
    case EX_UNARY:
        if (eval_const(e->a, sc, &a)) {
            if (e->op == '-') { *out = -a; return 1; }
            if (e->op == '!') { *out = !a; return 1; }
        }
        return 0;
    case EX_BIN:
        if (eval_const(e->a, sc, &a) && eval_const(e->b, sc, &b)) {
            switch (e->op) {
            case '+': *out = a + b; return 1;
            case '-': *out = a - b; return 1;
            case '*': *out = a * b; return 1;
            case '/':
                if (!b) die("division by zero in constant expression");
                *out = a / b;
                return 1;
            case '%':
                if (!b) die("division by zero in constant expression");
                *out = a % b;
                return 1;
            case '<': *out = a < b; return 1;
            case '>': *out = a > b; return 1;
            case BIN_LE: *out = a <= b; return 1;
            case BIN_GE: *out = a >= b; return 1;
            case BIN_EQ: *out = a == b; return 1;
            case BIN_NE: *out = a != b; return 1;
            case BIN_AND: *out = a && b; return 1;
            case BIN_OR: *out = a || b; return 1;
            }
            return 0;
        }
        return 0;
    case EX_ID:
        if (!strcmp(e->str, "true")) { *out = 1; return 1; }
        if (!strcmp(e->str, "false")) { *out = 0; return 1; }
        if (sc) {
            for (int i = 0; i < sc->comp->nprops; i++)
                if (strcmp(sc->comp->props[i].name, e->str) == 0)
                    return eval_const(sc->props[i], sc, out);
        }
        return 0;
    default:
        return 0;
    }
}

static long num_attr(Node *n, const char *name, long dflt, Scope *sc) {
    Expr *e = attr(n, name);
    long v;

    if (!e) return dflt;
    if (!eval_const(e, sc, &v)) die("attribute %s is not constant", name);
    return v;
}

static const char *str_attr(Node *n, const char *name, const char *dflt) {
    Expr *e = attr(n, name);

    if (!e) return dflt;
    if (e->kind != EX_STR) die("attribute %s is not a string", name);
    return e->str;
}

static u32 parse_color(const char *s) {
    if (s[0] == '#') {
        size_t len = strlen(s + 1);
        unsigned long c;
        if (len != 3 && len != 6) die("bad color %s", s);
        for (const char *q = s + 1; *q; q++)
            if (!isxdigit((unsigned char)*q)) die("bad color %s", s);
        c = strtoul(s + 1, NULL, 16);
        if (len == 3) {
            unsigned long r = (c >> 8) & 0xF;
            unsigned long g = (c >> 4) & 0xF;
            unsigned long b = c & 0xF;
            c = (r * 0x11) << 16 | (g * 0x11) << 8 | (b * 0x11);
        }
        return (u32)c;
    }
    if (strncasecmp(s, "rgb(", 4) == 0) {
        int vals[3];
        const char *q = s + 4;
        for (int i = 0; i < 3; i++) {
            char *end;
            long v;
            while (*q == ' ' || *q == ',') q++;
            v = strtol(q, &end, 10);
            if (end == q) die("bad color %s", s);
            if (*end == '%') {
                if (v < 0 || v > 100) die("bad color %s", s);
                v = (v * 255 + 50) / 100;
                end++;
            }
            if (v < 0 || v > 255) die("bad color %s", s);
            vals[i] = (int)v;
            q = end;
        }
        while (*q == ' ') q++;
        if (*q != ')') die("bad color %s", s);
        return ((u32)vals[0] << 16) | ((u32)vals[1] << 8) | (u32)vals[2];
    }
    die("bad color %s", s);
    return 0;
}

static u32 color_attr(Node *n, const char *name, u32 dflt) {
    Expr *e = attr(n, name);

    if (!e) return dflt;
    if (e->kind != EX_STR) die("attribute %s is not a color string", name);
    return parse_color(e->str);
}

static u8 out[MAX_OUT];
static size_t outlen;
static u8 sout[MAX_OUT];
static size_t soutlen;
static u8 hout[MAX_OUT];
static size_t houtlen;
static int next_slot;
static int scratch_slot = BUNDLE_MAX_STATE - 1;
static int next_event;
static int emitted_nodes;
static int emit_depth;

static int checked_i16(int v, const char *what) {
    if (v < -32768 || v > 32767) die("%s out of range", what);
    return v;
}

static void sput8(int v) {
    if (soutlen >= sizeof sout) die("bundle too large");
    sout[soutlen++] = (u8)v;
}

static void sput32(u32 v) {
    sput8(v & 0xFF);
    sput8((v >> 8) & 0xFF);
    sput8((v >> 16) & 0xFF);
    sput8((v >> 24) & 0xFF);
}

static void sput16(int v) {
    sput8(v & 0xFF);
    sput8((v >> 8) & 0xFF);
}

static void hput8(int v) {
    if (houtlen >= sizeof hout) die("bundle too large");
    hout[houtlen++] = (u8)v;
}

static void hput16(int v) {
    hput8(v & 0xFF);
    hput8((v >> 8) & 0xFF);
}

static void put8(int v) {
    if (outlen >= sizeof out) die("bundle too large");
    out[outlen++] = (u8)v;
}

static void put16(int v) {
    put8(v & 0xFF);
    put8((v >> 8) & 0xFF);
}

static void put32(u32 v) {
    put8(v & 0xFF);
    put8((v >> 8) & 0xFF);
    put8((v >> 16) & 0xFF);
    put8((v >> 24) & 0xFF);
}

static void puti16(int v) {
    put16((u16)(short)v);
}

static void putstr(const char *s) {
    size_t n = strlen(s);
    if (n > 0xFFFF) die("string too long");
    put16((int)n);
    for (size_t i = 0; i < n; i++) put8(s[i]);
}

static void emit_metadata(void) {
    if (metadata_count) {
        put8(REC_META);
        put8(metadata_count);
        for (int i = 0; i < metadata_count; i++) {
            size_t key = strlen(metadata_keys[i]);
            size_t value = strlen(metadata_values[i]);
            if (key > BUNDLE_MAX_META_KEY || value > BUNDLE_MAX_META_VALUE)
                die("metadata exceeds bundle limits");
            put8((int)key);
            for (size_t j = 0; j < key; j++) put8(metadata_keys[i][j]);
            put8((int)value);
            for (size_t j = 0; j < value; j++) put8(metadata_values[i][j]);
        }
    }
    for (int i = 0; i < packed_asset_count; i++) {
        put8(REC_ASSET);
        put8(packed_assets[i].id);
        put8(packed_assets[i].format);
        put32((u32)packed_assets[i].len);
        for (int j = 0; j < packed_assets[i].len; j++) put8(packed_assets[i].data[j]);
    }
}

static Style style_table[BUNDLE_MAX_STYLE];
static int nstyles;

/* CSS font-family stacks. Stack 0 stays reserved as the empty stack:
 * the runtime falls back through it to the system default font. */
#define MAX_FONTSTACKS 64
#define MAX_FONTFAM 8
static char fontstacks[MAX_FONTSTACKS][MAX_FONTFAM][64];
static int fontstack_len[MAX_FONTSTACKS];
static int nfontstacks = 1;

static int intern_fontstack(const char *list) {
    char fams[MAX_FONTFAM][64];
    int nf = 0;
    const char *p = list;

    while (*p) {
        char out[64];
        size_t o = 0;
        int quoted = 0;

        while (*p == ' ' || *p == 9) p++;
        if (!*p) break;
        if (*p == 34 || *p == 39) {
            quoted = 1;
            p++;
        }
        while (*p && (quoted ? (*p != 34 && *p != 39) : *p != ',')) {
            if (o + 1 < sizeof out) out[o++] = *p;
            p++;
        }
        if (quoted && *p) p++;
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
        while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == 9)) o--;
        out[o] = 0;
        if (!o) continue;
        if (nf >= MAX_FONTFAM) die("too many families in one font stack");
        memcpy(fams[nf], out, o + 1);
        nf++;
    }
    if (!nf) die("empty font-family");
    for (int i = 1; i < nfontstacks; i++) {
        int same = fontstack_len[i] == nf;
        for (int j = 0; j < nf && same; j++)
            if (strcmp(fontstacks[i][j], fams[j]) != 0) same = 0;
        if (same) return i;
    }
    if (nfontstacks >= MAX_FONTSTACKS) die("too many font stacks");
    for (int j = 0; j < nf; j++)
        memcpy(fontstacks[nfontstacks][j], fams[j], strlen(fams[j]) + 1);
    fontstack_len[nfontstacks] = nf;
    return nfontstacks++;
}

void css_font_family(Style *style, const char *value) {
    style->font = (unsigned char)intern_fontstack(value);
    style->flags |= STYLE_FONT;
}

static int intern_style(const Style *st) {
    for (int i = 0; i < nstyles; i++)
        if (memcmp(&style_table[i], st, sizeof *st) == 0) return i;
    if (nstyles >= BUNDLE_MAX_STYLE) die("too many unique styles");
    style_table[nstyles] = *st;
    return nstyles++;
}

static void put_style(const Style *s) {
    put32((unsigned long)s->flags);
    if (s->flags & STYLE_MARGIN)
        for (int i = 0; i < 4; i++) puti16(s->margin[i]);
    if (s->flags & STYLE_PADDING)
        for (int i = 0; i < 4; i++) puti16(s->padding[i]);
    if (s->flags & STYLE_WIDTH) {
        put8(s->width_mode);
        puti16(s->width);
    }
    if (s->flags & STYLE_HEIGHT) {
        put8(s->height_mode);
        puti16(s->height);
    }
    if (s->flags & STYLE_BG) put32(s->bg);
    if (s->flags & STYLE_COLOR) put32(s->color);
    if (s->flags & STYLE_SIZE) put8(s->size);
    if (s->flags & STYLE_DISPLAY) put8(s->display);
    if (s->flags & STYLE_DIRECTION) put8(s->direction);
    if (s->flags & STYLE_JUSTIFY) put8(s->justify);
    if (s->flags & STYLE_ALIGN) put8(s->align);
    if (s->flags & STYLE_GAP) puti16(s->gap);
    if (s->flags & STYLE_GROW) put8(s->grow);
    if (s->flags & STYLE_RADIUS) put8(s->radius);
    if (s->flags & STYLE_BORDER) put8(s->border);
    if (s->flags & STYLE_BORDER_COLOR) put32(s->border_color);
    if (s->flags & STYLE_FONT) put8(s->font);
    if (s->flags & STYLE_WEIGHT) put8(s->weight);
    if((s->flags & (STYLE_MIN_WIDTH|STYLE_MAX_WIDTH|STYLE_CURSOR|STYLE_SHRINK|STYLE_OUTLINE|STYLE_OUTLINE_OFFSET)) || s->grow!=(int)s->grow)
        die("this CSS requires the checked ZX module compiler");
    if (s->flags & STYLE_ITALIC) put8(s->italic);
}

static const char *const elem_names[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};

static const unsigned char elem_kinds[] = {
#define X(n, k, m, p, s) k,
    ELEMENTS(X)
#undef X
};

static int tag_count(void) {
    return (int)(sizeof elem_names / sizeof elem_names[0]);
}

static int tag_id(const char *name) {
    for (int i = 0; i < tag_count(); i++)
        if (strcmp(elem_names[i], name) == 0) return i + 1;
    return 0;
}

static int tag_kind(int id) {
    if (id < 1 || id > tag_count()) return ELEM_BLOCK;
    return elem_kinds[id - 1];
}

static int tag_is_inline(int id) { return tag_kind(id) == ELEM_INLINE; }
static int tag_is_none(int id) { return tag_kind(id) == ELEM_NONE; }

static void sputstr(const char *s);
static const char *strlit_tab[BUNDLE_MAX_STRLIT];
static int nstrlit_tab;

static int strlit_idx(const char *s) {
    for (int i = 0; i < nstrlit_tab; i++)
        if (strcmp(strlit_tab[i], s) == 0) return i;
    if (nstrlit_tab >= BUNDLE_MAX_STRLIT) die("too many string literals");
    strlit_tab[nstrlit_tab] = s;
    return nstrlit_tab++;
}

static void emit_state(int slot, int init, int kind, const char *init_str) {
    if (slot >= BUNDLE_MAX_STATE) die("too many state slots");
    sput8(REC_STATE);
    sput8(slot);
    sput8(kind);
    if (kind) sputstr(init_str ? init_str : "");
    else sput32((u32)init);
}

static void sputstr(const char *s) {
    size_t n = strlen(s);
    sput16((int)n);
    for (size_t i = 0; i < n; i++) sput8((unsigned char)s[i]);
}

static void emit_data(int slot, int init, const char *key, int kind,
                     const char *init_str) {
    if (slot >= BUNDLE_MAX_STATE) die("too many data slots");
    sput8(REC_DATA);
    sput8(slot);
    sput8(kind);
    if (kind) sputstr(init_str ? init_str : "");
    else sput32((u32)init);
    sputstr(key);
}

static void emit_array(int base, int count) {
    sput8(REC_ARRAY);
    sput16(base);
    sput16(count);
}

static void emit_array_s(int base, int count, const char *prefix,
                         const char *init) {
    sput8(REC_ARRAY_S);
    sput16(base);
    sput16(count);
    sputstr(prefix);
    sputstr(init);
}

static int state_kind(Scope *sc, const char *name) {
    if (!sc) return 0;
    for (int i = 0; i < sc->comp->nstate; i++)
        if (strcmp(sc->comp->svar[i], name) == 0) return sc->comp->skind[i];
    return 0;
}

static int state_slot(Scope *sc, const char *name) {
    if (!sc) return -1;
    for (int i = 0; i < sc->comp->nstate; i++)
        if (strcmp(sc->comp->svar[i], name) == 0) return sc->slots[i];
    return -1;
}

static int setter_kind(Scope *sc, const char *name) {
    if (!sc) return 0;
    for (int i = 0; i < sc->comp->nstate; i++)
        if (sc->comp->setter[i] &&
            strcmp(sc->comp->setter[i], name) == 0) return sc->comp->skind[i];
    return 0;
}

static int setter_slot(Scope *sc, const char *name) {
    if (!sc) return -1;
    for (int i = 0; i < sc->comp->nstate; i++)
        if (sc->comp->setter[i] &&
            strcmp(sc->comp->setter[i], name) == 0) return sc->slots[i];
    return -1;
}

typedef struct {
    u8 code[BUNDLE_MAX_CODE];
    int len;
    const char *params[4];
    unsigned char paramstr[4];
    int nparams;
    const char *locname[12];
    int locidx[12];
    unsigned char locstr[12];
    int nloc;
    int retpatch[64];
    int nretpatch;
    int nreg;
} Code;

static Code *emit_code_ctx;

static void put_op16(Code *c, int op, int v) {
    if (c->len + 3 > (int)sizeof c->code) die("handler too large");
    c->code[c->len++] = (u8)op;
    c->code[c->len++] = (u8)(v & 0xFF);
    c->code[c->len++] = (u8)((v >> 8) & 0xFF);
}

static void str_put_op16(Code *c, int op, int a, int v);
static void put_op8x2(Code *c, int op, int a, int b);
static int is_str_expr(Expr *e, Scope *sc);
static int str_reg_alloc(Code *c, int n);
static void emit_str_expr(Code *c, Expr *e, Scope *sc, Expr **env,
                   const char **envname, int nenv, int reg);
static void emit_str_arg(Code *c, Expr *e, Scope *sc, Expr **env,
                   const char **envname, int nenv, int imp, int argi);
static int str_depth(Expr *e, Scope *sc);
static void emit_expr(Code *c, Expr *e, Scope *sc, Expr **env, const char **envname, int nenv);

static void push_i32(Code *c, long v) {
    if (c->len + 5 > (int)sizeof c->code) die("handler too large");
    c->code[c->len++] = OP_PUSH;
    c->code[c->len++] = (u8)(v & 0xFF);
    c->code[c->len++] = (u8)((v >> 8) & 0xFF);
    c->code[c->len++] = (u8)((v >> 16) & 0xFF);
    c->code[c->len++] = (u8)((v >> 24) & 0xFF);
}

static void push_op(Code *c, int op) {
    if (c->len + 1 > (int)sizeof c->code) die("handler too large");
    c->code[c->len++] = (u8)op;
}

static void put_jump(Code *c, int op) {
    if (c->len + 3 > (int)sizeof c->code) die("handler too large");
    c->code[c->len++] = (u8)op;
    c->len += 2;
}

static void patch_jump(Code *c, int pos, int target) {
    c->code[pos + 1] = (u8)(target & 0xFF);
    c->code[pos + 2] = (u8)((target >> 8) & 0xFF);
}

static void emit_expr(Code *c, Expr *e, Scope *sc, Expr **env, const char **envname, int nenv) {
    long v;

    if (!e) die("missing expression");
    switch (e->kind) {
    case EX_NUM:
        push_i32(c, e->num);
        return;
    case EX_ID: {
        int slot = state_slot(sc, e->str);
        for (int i = 0; i < c->nparams; i++)
            if (strcmp(c->params[i], e->str) == 0) {
                if (library_emit) {
                    if (c->len + 2 > (int)sizeof c->code) die("handler too large");
                    c->code[c->len++] = OP_ARGX;
                    c->code[c->len++] = (u8)i;
                } else {
                    push_op(c, OP_ARG);
                }
                return;
            }
        for (int k = 0; k < c->nloc; k++)
            if (strcmp(c->locname[k], e->str) == 0) {
                if (c->len + 2 > (int)sizeof c->code) die("handler too large");
                c->code[c->len++] = OP_LLOAD;
                c->code[c->len++] = (u8)c->locidx[k];
                return;
            }
        if (sc && sc->eachvar && strcmp(e->str, sc->eachvar) == 0) {
            push_op(c, OP_ITER);
            return;
        }
        if (slot >= 0) {
            if (c->len + 2 > (int)sizeof c->code) die("handler too large");
            put_op16(c, OP_LOAD, slot);
            return;
        }
        for (int i = 0; i < nenv; i++) {
            if (strcmp(envname[i], e->str) == 0) {
                emit_expr(c, env[i], sc, env, envname, nenv);
                return;
            }
        }
        if (eval_const(e, sc, &v)) {
            push_i32(c, v);
            return;
        }
        die("unsupported handler identifier %s", e->str);
        return;
    }
    case EX_INDEX: {
        int base;
        if (e->a->kind != EX_ID) die("index target must be a state array");
        base = state_slot(sc, e->a->str);
        if (base < 0) die("%s is not a state array", e->a->str);
        push_i32(c, base);
        emit_expr(c, e->b, sc, env, envname, nenv);
        push_op(c, OP_LOADX);
        return;
    }
    case EX_UNARY:
        if (eval_const(e, sc, &v)) {
            push_i32(c, v);
            return;
        }
        emit_expr(c, e->a, sc, env, envname, nenv);
        push_op(c, e->op == '-' ? OP_NEG : OP_NOT);
        return;
    case EX_BIN:
        if ((e->op == BIN_EQ || e->op == BIN_NE) &&
            is_str_expr(e->a, sc) && is_str_expr(e->b, sc)) {
            int r0 = str_reg_alloc(c, 2);
            emit_str_expr(c, e->a, sc, env, envname, nenv, r0);
            emit_str_expr(c, e->b, sc, env, envname, nenv, r0 + 1);
            if (c->len + 2 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SCMP;
            c->code[c->len++] = (u8)r0;
            c->code[c->len++] = (u8)(r0 + 1);
            push_i32(c, 0);
            push_op(c, e->op == BIN_EQ ? OP_EQ : OP_NE);
            return;
        }
        emit_expr(c, e->a, sc, env, envname, nenv);
        emit_expr(c, e->b, sc, env, envname, nenv);
        switch (e->op) {
        case '+': push_op(c, OP_ADD); break;
        case '-': push_op(c, OP_SUB); break;
        case '*': push_op(c, OP_MUL); break;
        case '/': push_op(c, OP_DIV); break;
        case '%': push_op(c, OP_MOD); break;
        case '<': push_op(c, OP_LT); break;
        case '>': push_op(c, OP_GT); break;
        case BIN_LE: push_op(c, OP_LE); break;
        case BIN_GE: push_op(c, OP_GE); break;
        case BIN_EQ: push_op(c, OP_EQ); break;
        case BIN_NE: push_op(c, OP_NE); break;
        case BIN_AND: push_op(c, OP_LAND); break;
        case BIN_OR: push_op(c, OP_LOR); break;
        default: die("unsupported operator");
        }
        return;
    case EX_CALL:
        if (e->a->kind == EX_ID && strcmp(e->a->str, "today") == 0 &&
            e->nargs == 0) {
            push_op(c, OP_TODAY);
            return;
        }
        if (e->a->kind == EX_ID && strcmp(e->a->str, "len") == 0 &&
            e->nargs == 1) {
            int r0 = str_reg_alloc(c, str_depth(e->args[0], sc));
            emit_str_expr(c, e->args[0], sc, env, envname, nenv, r0);
            if (c->len + 1 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SLEN;
            c->code[c->len++] = (u8)r0;
            return;
        }
        if (e->a->kind == EX_ID && strcmp(e->a->str, "char") == 0 &&
            e->nargs == 2) {
            int r0 = str_reg_alloc(c, str_depth(e->args[0], sc));
            emit_str_expr(c, e->args[0], sc, env, envname, nenv, r0);
            emit_expr(c, e->args[1], sc, env, envname, nenv);
            if (c->len + 1 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SCHAR;
            c->code[c->len++] = (u8)r0;
            return;
        }
        if (e->a->kind == EX_ID && strcmp(e->a->str, "find") == 0 &&
            e->nargs == 3) {
            int r0 = str_reg_alloc(c, str_depth(e->args[0], sc));
            emit_str_expr(c, e->args[0], sc, env, envname, nenv, r0);
            emit_expr(c, e->args[1], sc, env, envname, nenv);
            emit_expr(c, e->args[2], sc, env, envname, nenv);
            if (c->len + 1 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SFIND;
            c->code[c->len++] = (u8)r0;
            return;
        }
        if (e->a->kind == EX_ID && strcmp(e->a->str, "rfind") == 0 &&
            e->nargs == 2) {
            int r0 = str_reg_alloc(c, str_depth(e->args[0], sc));
            emit_str_expr(c, e->args[0], sc, env, envname, nenv, r0);
            emit_expr(c, e->args[1], sc, env, envname, nenv);
            if (c->len + 1 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SRFIND;
            c->code[c->len++] = (u8)r0;
            return;
        }
        if (e->a->kind == EX_ID && import_index(e->a->str) >= 0) {
            int imp = import_index(e->a->str);
            const ExportSig *sig = export_sig(imp);
            if (sig && sig->retstr)
                die("%s returns a string; use it in a string context",
                    e->a->str);
            if (sig && e->nargs != sig->arity)
                die("%s expects %d arguments", e->a->str, sig->arity);
            if (e->nargs > 4) die("too many module call arguments");
            for (int i = 0; i < e->nargs; i++)
                emit_str_arg(c, e->args[i], sc, env, envname, nenv, imp, i);
            if (c->len + 3 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_CALLX;
            c->code[c->len++] = (u8)imp;
            c->code[c->len++] = (u8)e->nargs;
            return;
        }
        die("unsupported handler call %s",
            e->a->kind == EX_ID ? e->a->str : "?");
        return;
    default:
        die("unsupported handler expression kind %d", (int)e->kind);
    }
}

static void emit_str_expr(Code *c, Expr *e, Scope *sc, Expr **env,
                   const char **envname, int nenv, int reg) {
    if (!e) die("missing string expression");
    switch (e->kind) {
    case EX_STR:
        str_put_op16(c, OP_SSET, reg, strlit_idx(e->str));
        return;
    case EX_ID: {
        for (int k = 0; k < c->nloc; k++)
            if (strcmp(c->locname[k], e->str) == 0 && c->locstr[k]) {
                put_op8x2(c, OP_SLLOAD, reg, c->locidx[k]);
                return;
            }
        for (int i = 0; i < c->nparams && i < 4; i++)
            if (strcmp(c->params[i], e->str) == 0 && c->paramstr[i]) {
                if (!library_emit)
                    die("string parameters are library-only");
                if (c->len + 2 > (int)sizeof c->code) die("handler too large");
                c->code[c->len++] = OP_SARGX;
                c->code[c->len++] = (u8)reg;
                c->code[c->len++] = (u8)i;
                return;
            }
        int slot = state_slot(sc, e->str);
        if (slot < 0) die("%s is not a string variable", e->str);
        str_put_op16(c, OP_SLOAD, reg, slot);
        return;
    }
    case EX_INDEX: {
        int base = state_slot(sc, e->a->str);
        if (base < 0) die("%s is not a state array", e->a->str);
        if (e->b->kind == EX_ID && sc && sc->eachvar &&
            strcmp(e->b->str, sc->eachvar) == 0)
            push_op(c, OP_ITER);
        else
            emit_expr(c, e->b, sc, env, envname, nenv);
        str_put_op16(c, OP_SLOADX, reg, base);
        return;
    }
    case EX_CALL: {
        int imp = import_index(e->a->str);
        int nargs = e->nargs;
        int dest;
        if (e->a->kind == EX_ID && strcmp(e->a->str, "slice") == 0 &&
            e->nargs == 3) {
            emit_str_expr(c, e->args[0], sc, env, envname, nenv, reg);
            emit_expr(c, e->args[1], sc, env, envname, nenv);
            emit_expr(c, e->args[2], sc, env, envname, nenv);
            if (c->len + 3 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SSLICE;
            c->code[c->len++] = (u8)reg;
            c->code[c->len++] = (u8)reg;
            return;
        }
        if (imp < 0 || nargs > 4) die("unsupported string call");
        {
            const ExportSig *sig = export_sig(imp);
            if (sig && nargs != sig->arity)
                die("%s expects %d arguments", e->a->str, sig->arity);
        }
        for (int i = 0; i < nargs; i++)
            emit_str_arg(c, e->args[i], sc, env, envname, nenv, imp, i);
        dest = scratch_slot--;
        if (dest <= next_slot) die("too many state slots");
        if (c->len + 5 > (int)sizeof c->code) die("handler too large");
        c->code[c->len++] = OP_CALLXS;
        c->code[c->len++] = (u8)imp;
        c->code[c->len++] = (u8)nargs;
        c->code[c->len++] = (u8)dest;
        c->code[c->len++] = (u8)(dest >> 8);
        /* CALLXS leaves dest on the int stack for slot codes; SLOADX with
         * base 0 consumes it and loads the result register. */
        str_put_op16(c, OP_SLOADX, reg, 0);
        return;
    }

    case EX_BIN:
        if (e->op != 43) die("unsupported string operator");
        if (is_str_expr(e->a, sc) && is_str_expr(e->b, sc)) {
            emit_str_expr(c, e->a, sc, env, envname, nenv, reg);
            emit_str_expr(c, e->b, sc, env, envname, nenv, reg + 1);
            if (c->len + 2 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SCAT;
            c->code[c->len++] = (u8)reg;
            c->code[c->len++] = (u8)(reg + 1);
        } else if (is_str_expr(e->a, sc)) {
            emit_str_expr(c, e->a, sc, env, envname, nenv, reg);
            emit_expr(c, e->b, sc, env, envname, nenv);
            if (c->len + 1 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SNUM;
            c->code[c->len++] = (u8)reg;
        } else {
            str_put_op16(c, OP_SSET, reg, strlit_idx(""));
            emit_expr(c, e->a, sc, env, envname, nenv);
            if (c->len + 1 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SNUM;
            c->code[c->len++] = (u8)reg;
            emit_str_expr(c, e->b, sc, env, envname, nenv, reg + 1);
            if (c->len + 2 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_SCAT;
            c->code[c->len++] = (u8)reg;
            c->code[c->len++] = (u8)(reg + 1);
        }
        return;
    default:
        die("unsupported string expression");
    }
}

static int print_num(unsigned char *text, int n, int cap, long v) {
    int w = snprintf((char *)text + n, (size_t)(cap - n), "%ld", v);

    if (w < 0 || w >= cap - n) die("print text too long");
    return n + w;
}

static void emit_print(Code *c, Expr *call, Scope *sc, Expr **env,
                       const char **envname, int nenv) {
    unsigned char text[512];
    unsigned char slots[BUNDLE_MAX_SLOTS];
    int n = 0;
    int ns = 0;

    for (int i = 0; i < call->nargs; i++) {
        Expr *a = call->args[i];
        long v = 0;
        int slot = -1;
        int done = 0;

        if (a->kind == EX_STR) {
            for (const char *s = a->str; *s; s++) {
                if (n >= (int)sizeof text - 2) die("print text too long");
                if (*s == '%') text[n++] = '%';
                text[n++] = (unsigned char)*s;
            }
            continue;
        }
        if (a->kind == EX_ID) {
            slot = state_slot(sc, a->str);
            for (int k = 0; k < nenv && slot < 0 && !done; k++)
                if (strcmp(envname[k], a->str) == 0 &&
                    eval_const(env[k], sc, &v))
                    done = 1;
            if (slot < 0 && !done && !eval_const(a, sc, &v))
                die("print: unsupported argument");
        } else if (!eval_const(a, sc, &v)) {
            die("print: unsupported argument");
        }
        if (slot >= 0) {
            if (n >= (int)sizeof text - 2 || ns >= BUNDLE_MAX_SLOTS)
                die("print text too long");
            text[n++] = '%';
            text[n++] = 'd';
            slots[ns++] = (unsigned char)slot;
        } else {
            n = print_num(text, n, (int)sizeof text, v);
        }
    }
    if (c->len + 3 + n + 1 + ns > (int)sizeof c->code) die("handler too large");
    c->code[c->len++] = OP_PRINT;
    c->code[c->len++] = (u8)(n & 0xFF);
    c->code[c->len++] = (u8)((n >> 8) & 0xFF);
    for (int i = 0; i < n; i++) c->code[c->len++] = text[i];
    c->code[c->len++] = (u8)ns;
    for (int i = 0; i < ns; i++) c->code[c->len++] = slots[i];
}

/* String arguments travel as state-slot addresses; computed strings are
 * materialized in scratch slots. Export signatures determine argument kinds. */
static void emit_str_arg(Code *c, Expr *e, Scope *sc, Expr **env,
                   const char **envname, int nenv, int imp, int argi) {
    if (!e) die("missing module argument");
    const ExportSig *sig = export_sig(imp);
    int wantstr;
    if (sig) {
        if (argi >= sig->arity)
            die("%s expects %d arguments", imports[imp].alias, sig->arity);
        wantstr = (sig->parammask >> argi) & 1;
        if (wantstr != is_str_expr(e, sc))
            die("%s argument %d must be %s", imports[imp].alias,
                argi + 1, wantstr ? "a string" : "an int");
    } else {
        wantstr = is_str_expr(e, sc);
    }
    if (!wantstr) {
        emit_expr(c, e, sc, env, envname, nenv);
        return;
    }
    if (e->kind == EX_ID) {
        int slot = state_slot(sc, e->str);
        if (slot >= 0) {
            push_i32(c, slot);
            return;
        }
    }
    if (e->kind == EX_INDEX) {
        int base = state_slot(sc, e->a->str);
        if (base < 0) die("%s is not a state array", e->a->str);
        push_i32(c, base);
        if (e->b->kind == EX_ID && sc && sc->eachvar &&
            strcmp(e->b->str, sc->eachvar) == 0)
            push_op(c, OP_ITER);
        else
            emit_expr(c, e->b, sc, env, envname, nenv);
        push_op(c, OP_ADD);
        return;
    }
    {
        int sdest = scratch_slot--;
        int r0 = str_reg_alloc(c, str_depth(e, sc));
        if (sdest <= next_slot) die("too many state slots");
        emit_str_expr(c, e, sc, env, envname, nenv, r0);
        str_put_op16(c, OP_SSTORE, r0, sdest);
        push_i32(c, sdest);
    }
}

static int is_str_expr(Expr *e, Scope *sc);
static void emit_str_expr(Code *c, Expr *e, Scope *sc, Expr **env,
                   const char **envname, int nenv, int reg);

static int is_str_expr(Expr *e, Scope *sc) {
    if (!e) return 0;
    switch (e->kind) {
    case EX_STR: return 1;
    case EX_ID:
        if (state_kind(sc, e->str)) return 1;
        if (emit_code_ctx) {
            for (int k = 0; k < emit_code_ctx->nloc; k++)
                if (strcmp(emit_code_ctx->locname[k], e->str) == 0 &&
                    emit_code_ctx->locstr[k]) return 1;
            for (int i = 0; i < emit_code_ctx->nparams && i < 4; i++)
                if (strcmp(emit_code_ctx->params[i], e->str) == 0 &&
                    emit_code_ctx->paramstr[i]) return 1;
        }
        return 0;
    case EX_INDEX:
        return e->a->kind == EX_ID && state_kind(sc, e->a->str) ? 1 : 0;
    case EX_BIN:
        return e->op == 43 && (is_str_expr(e->a, sc) || is_str_expr(e->b, sc));
    case EX_CALL:
        if (e->a->kind != EX_ID) return 0;
        if (strcmp(e->a->str, "slice") == 0) return 1;
        {
            int imp = import_index(e->a->str);
            if (imp < 0) return 0;
            const ExportSig *sig = export_sig(imp);
            return sig ? sig->retstr : 1;
        }
    default: return 0;
    }
}

static int str_depth(Expr *e, Scope *sc) {
    int da, db;
    if (!e) return 1;
    if (e->kind == EX_BIN && e->op == 43) {
        da = is_str_expr(e->a, sc) ? str_depth(e->a, sc) : 1;
        db = is_str_expr(e->b, sc) ? str_depth(e->b, sc) : 1;
        return da > db + 1 ? da : db + 1;
    }
    return 1;
}

static int str_reg_alloc(Code *c, int n) {
    int r = c->nreg;
    if (r + n > BUNDLE_SREGS) die("too many string registers");
    c->nreg = r + n;
    return r;
}

static void put_op8x2(Code *c, int op, int a, int b) {
    if (c->len + 3 > (int)sizeof c->code) die("handler too large");
    c->code[c->len++] = (u8)op;
    c->code[c->len++] = (u8)a;
    c->code[c->len++] = (u8)b;
}

static void str_put_op16(Code *c, int op, int a, int v) {
    if (c->len + 4 > (int)sizeof c->code) die("handler too large");
    c->code[c->len++] = (u8)op;
    c->code[c->len++] = (u8)a;
    c->code[c->len++] = (u8)(v & 0xFF);
    c->code[c->len++] = (u8)((v >> 8) & 0xFF);
}

static void emit_stmts(Handler *h, Code *c, Scope *sc) {
    Expr *env[16];
    const char *envname[16];
    int nenv = 0;

    for (int i = 0; i < h->nparams && i < 4; i++)
        c->params[i] = h->params[i];
    if (library_emit)
        for (int i = 0; i < h->nparams && i < 4; i++)
            c->paramstr[i] = h->paramstr[i];
    if (h->nparams > c->nparams) c->nparams = h->nparams;
    for (int i = 0; i < h->n; i++) {
        Stmt *st = &h->st[i];
        if (st->kind == ST_CONST) {
            if (nenv >= 16) die("too many handler locals");
            envname[nenv] = st->name;
            env[nenv] = st->ex;
            nenv++;
            continue;
        }
        if (st->kind == ST_LET) {
            int idx = -1;
            int sloc = st->ex && is_str_expr(st->ex, sc);
            for (int k = 0; k < c->nloc; k++)
                if (strcmp(c->locname[k], st->name) == 0) { idx = c->locidx[k]; break; }
            if (idx < 0) {
                if (c->nloc >= 12) die("too many local variables");
                idx = c->nloc;
                c->locname[c->nloc] = st->name;
                c->locidx[c->nloc] = idx;
                c->locstr[c->nloc] = (unsigned char)sloc;
                c->nloc++;
            }
            if (sloc) {
                int r0 = str_reg_alloc(c, str_depth(st->ex, sc));
                emit_str_expr(c, st->ex, sc, env, envname, nenv, r0);
                put_op8x2(c, OP_SLSTORE, r0, idx);
                continue;
            }
            if (st->ex) emit_expr(c, st->ex, sc, env, envname, nenv);
            else push_i32(c, 0);
            if (c->len + 2 > (int)sizeof c->code) die("handler too large");
            c->code[c->len++] = OP_LSTORE;
            c->code[c->len++] = (u8)idx;
            continue;
        }
        if (st->kind == ST_ASSIGN) {
            if (st->tgt->kind == EX_ID) {
                int sloc = -1;
                for (int k = 0; k < c->nloc; k++)
                    if (strcmp(c->locname[k], st->tgt->str) == 0 &&
                        c->locstr[k]) { sloc = c->locidx[k]; break; }
                if (sloc >= 0) {
                    int r0 = str_reg_alloc(c, str_depth(st->ex, sc));
                    emit_str_expr(c, st->ex, sc, env, envname, nenv, r0);
                    put_op8x2(c, OP_SLSTORE, r0, sloc);
                    continue;
                }
                int idx = -1;
                for (int k = 0; k < c->nloc; k++)
                    if (strcmp(c->locname[k], st->tgt->str) == 0) { idx = c->locidx[k]; break; }
                if (idx >= 0) {
                    emit_expr(c, st->ex, sc, env, envname, nenv);
                    if (c->len + 2 > (int)sizeof c->code) die("handler too large");
                    c->code[c->len++] = OP_LSTORE;
                    c->code[c->len++] = (u8)idx;
                    continue;
                }
                int slot = state_slot(sc, st->tgt->str);
                if (slot < 0) die("cannot assign %s", st->tgt->str);
                if (state_kind(sc, st->tgt->str)) {
                    int r0 = str_reg_alloc(c, str_depth(st->ex, sc));
                    emit_str_expr(c, st->ex, sc, env, envname, nenv, r0);
                    str_put_op16(c, OP_SSTORE, r0, slot);
                    continue;
                }

                emit_expr(c, st->ex, sc, env, envname, nenv);
                if (c->len + 2 > (int)sizeof c->code) die("handler too large");
                put_op16(c, OP_STORE, slot);
            } else if (st->tgt->kind == EX_INDEX) {
                int base = state_slot(sc, st->tgt->a->str);
                if (base < 0) die("%s is not a state array", st->tgt->a->str);
                int r0;
                if (state_kind(sc, st->tgt->a->str)) {
                    if (st->tgt->b->kind == EX_ID && sc && sc->eachvar &&
                        strcmp(st->tgt->b->str, sc->eachvar) == 0)
                        push_op(c, OP_ITER);
                    else
                        emit_expr(c, st->tgt->b, sc, env, envname, nenv);
                    r0 = str_reg_alloc(c, str_depth(st->ex, sc));
                    emit_str_expr(c, st->ex, sc, env, envname, nenv, r0);
                    str_put_op16(c, OP_SSTOREX, r0, base);
                } else {
                    push_i32(c, base);
                    emit_expr(c, st->tgt->b, sc, env, envname, nenv);
                    emit_expr(c, st->ex, sc, env, envname, nenv);
                    push_op(c, OP_STOREX);
                }

            } else {
                die("unsupported assignment target");
            }
            continue;
        }
        if (st->kind == ST_RETURN) {
            if (st->ex && is_str_expr(st->ex, sc)) {
                int sr = str_reg_alloc(c, str_depth(st->ex, sc));
                emit_str_expr(c, st->ex, sc, env, envname, nenv, sr);
                if (c->len + 2 > (int)sizeof c->code) die("handler too large");
                c->code[c->len++] = OP_SRET;
                c->code[c->len++] = (u8)sr;
            } else if (st->ex) emit_expr(c, st->ex, sc, env, envname, nenv);

            if (c->nretpatch >= 64) die("too many return statements");
            c->retpatch[c->nretpatch++] = c->len;
            put_jump(c, OP_JMP);
            break;
        }
        if (st->kind == ST_IF) {
            int jz, jmp;

            emit_expr(c, st->ex, sc, env, envname, nenv);
            jz = c->len;
            put_jump(c, OP_JZ);
            emit_stmts(st->body1, c, sc);
            if (st->body2) {
                jmp = c->len;
                put_jump(c, OP_JMP);
                patch_jump(c, jz, c->len);
                emit_stmts(st->body2, c, sc);
                patch_jump(c, jmp, c->len);
            } else {
                patch_jump(c, jz, c->len);
            }
            continue;
        }
        if (st->kind == ST_WHILE) {
            int start = c->len, jz, jmp;

            emit_expr(c, st->ex, sc, env, envname, nenv);
            jz = c->len;
            put_jump(c, OP_JZ);
            emit_stmts(st->body1, c, sc);
            jmp = c->len;
            put_jump(c, OP_JMP);
            patch_jump(c, jmp, start);
            patch_jump(c, jz, c->len);
            continue;
        }
        if (st->ex->kind == EX_CALL && st->ex->a->kind == EX_ID &&
            strcmp(st->ex->a->str, "print") == 0) {
            emit_print(c, st->ex, sc, env, envname, nenv);
            continue;
        }
        if (st->ex->kind == EX_CALL && st->ex->a->kind == EX_ID) {
            int slot = setter_slot(sc, st->ex->a->str);
            if (slot >= 0) {
                if (setter_kind(sc, st->ex->a->str)) {
                    int r0 = str_reg_alloc(c, str_depth(st->ex->args[0], sc));
                    emit_str_expr(c, st->ex->args[0], sc, env, envname, nenv, r0);
                    str_put_op16(c, OP_SSTORE, r0, slot);
                } else {
                    emit_expr(c, st->ex->args[0], sc, env, envname, nenv);
                    put_op16(c, OP_STORE, slot);
                }

            }
            continue;
        }
        if (st->ex->kind == EX_INC) {
            int slot = state_slot(sc, st->ex->str);
            if (slot >= 0) {
                if (c->len + 2 > (int)sizeof c->code) die("handler too large");
                put_op16(c, OP_INC, slot);
            }
            continue;
        }
        die("unsupported handler statement");
    }
}

static void emit_handler(Handler *h, Scope *sc, int event) {
    Code c;
    const char *each_ov = sc ? sc->eachvar : NULL;

    memset(&c, 0, sizeof c);
    /* Handler bodies resolve their own parameters, never the JSX loop
     * variable: events receive the row via the handler argument. */
    if (sc) sc->eachvar = NULL;
    emit_code_ctx = &c;
    emit_stmts(h, &c, sc);
    emit_code_ctx = NULL;
    if (sc) sc->eachvar = each_ov;
    for (int i = 0; i < c.nretpatch; i++) patch_jump(&c, c.retpatch[i], c.len);
    if (c.len + 1 > (int)sizeof c.code) die("handler too large");
    c.code[c.len++] = OP_END;

    if (event != EVENT_ENTRY && event >= BUNDLE_MAX_HANDLERS)
        die("too many handlers");
    hput8(REC_HANDLER);
    hput16(event);
    hput16(c.len);
    for (int i = 0; i < c.len; i++) hput8(c.code[i]);
}

static const char *eval_str(Expr *e, Scope *sc);

static unsigned char sem_code[8192];
static size_t sem_code_used;

static void add_sem_str(Node *n, int key, const char *value) {
    PackSem *a;

    if (!value) return;
    for (int i = 0; i < n->nsem; i++)
        if (n->sem[i].key == key) return;
    if (n->nsem >= BUNDLE_MAX_SEM) die("too many semantic attributes");
    a = &n->sem[n->nsem++];
    memset(a, 0, sizeof *a);
    a->key = (unsigned char)key;
    a->type = SEM_STRING;
    a->str = value;
}

static void add_sem_int(Node *n, int key, long value) {
    PackSem *a;

    for (int i = 0; i < n->nsem; i++)
        if (n->sem[i].key == key) return;
    if (n->nsem >= BUNDLE_MAX_SEM) die("too many semantic attributes");
    a = &n->sem[n->nsem++];
    memset(a, 0, sizeof *a);
    a->key = (unsigned char)key;
    a->type = SEM_INT;
    a->int_value = (int)value;
}

static void add_sem_bool_value(Node *n, int key, int value) {
    PackSem *a;

    for (int i = 0; i < n->nsem; i++)
        if (n->sem[i].key == key) return;
    if (n->nsem >= BUNDLE_MAX_SEM) die("too many semantic attributes");
    a = &n->sem[n->nsem++];
    memset(a, 0, sizeof *a);
    a->key = (unsigned char)key;
    a->type = SEM_BOOL;
    a->int_value = value ? 1 : 0;
}

static void add_sem_expr(Node *n, int key, int type, Expr *e, Scope *sc) {
    Code c;
    PackSem *a;

    if (n->nsem >= BUNDLE_MAX_SEM) die("too many semantic attributes");
    memset(&c, 0, sizeof c);
    emit_expr(&c, e, sc, NULL, NULL, 0);
    if (c.len + 1 > (int)sizeof c.code) die("semantic expression too large");
    c.code[c.len++] = OP_END;
    if (sem_code_used + (size_t)c.len > sizeof sem_code)
        die("semantic expression pool exhausted");
    a = &n->sem[n->nsem++];
    memset(a, 0, sizeof *a);
    a->key = (unsigned char)key;
    a->type = (unsigned char)type;
    a->code_off = (int)sem_code_used;
    a->code_len = c.len;
    memcpy(sem_code + sem_code_used, c.code, (size_t)c.len);
    sem_code_used += (size_t)c.len;
}

static void add_sem_code(Node *n, int key, int type, Code *c) {
    PackSem *a;

    if (n->nsem >= BUNDLE_MAX_SEM) die("too many semantic attributes");
    if (c->len + 1 > (int)sizeof c->code) die("semantic expression too large");
    c->code[c->len++] = OP_END;
    if (sem_code_used + (size_t)c->len > sizeof sem_code)
        die("semantic expression pool exhausted");
    a = &n->sem[n->nsem++];
    memset(a, 0, sizeof *a);
    a->key = (unsigned char)key;
    a->type = (unsigned char)type;
    a->code_off = (int)sem_code_used;
    a->code_len = c->len;
    memcpy(sem_code + sem_code_used, c->code, (size_t)c->len);
    sem_code_used += (size_t)c->len;
}

static void add_sem_bool(Node *n, int key, Expr *e, Scope *sc) {
    long value;

    if (!e) return;
    if (e->kind == EX_STR) {
        if (!strcasecmp(e->str, "true")) value = 1;
        else if (!strcasecmp(e->str, "false")) value = 0;
        else die("semantic boolean %s must be true or false", e->str);
        add_sem_bool_value(n, key, value != 0);
        return;
    }
    if (eval_const(e, sc, &value)) {
        add_sem_bool_value(n, key, value != 0);
        return;
    }
    add_sem_expr(n, key, SEM_CODE, e, sc);
}

static void add_sem_number(Node *n, int key, Expr *e, Scope *sc) {
    long value;

    if (!e) return;
    if (eval_const(e, sc, &value)) add_sem_int(n, key, value);
    else add_sem_expr(n, key, SEM_CODE, e, sc);
}

static int eval_const(Expr *e, Scope *sc, long *out);
static int state_slot(Scope *sc, const char *name);
static const char *eval_str(Expr *e, Scope *sc);

static void collect_semantic(Node *n, Scope *sc) {
    static const char *const strings[] = {
        "id", "role", "href", "for", "alt", "title", "aria-label",
        "aria-labelledby", "aria-describedby", "aria-details", "aria-controls",
        "aria-owns", "aria-activedescendant", "placeholder", "name",
        "type", "target", "rel", "lang", "valuetext", "live", "current",
        "pressed", "orientation", "aria-valuetext", "aria-live",
        "aria-current", "aria-pressed", "aria-orientation", "aria-level"
    };
    static const int string_keys[] = {
        SEM_ID, SEM_ROLE, SEM_HREF, SEM_FOR, SEM_ALT, SEM_TITLE,
        SEM_ARIA_LABEL, SEM_ARIA_LABELLEDBY, SEM_ARIA_DESCRIBEDBY,
        SEM_ARIA_DETAILS, SEM_ARIA_CONTROLS, SEM_ARIA_OWNS,
        SEM_ARIA_ACTIVEDESCENDANT, SEM_PLACEHOLDER, SEM_NAME,
        SEM_TYPE, SEM_TARGET, SEM_REL, SEM_LANG, SEM_VALUETEXT, SEM_LIVE,
        SEM_CURRENT, SEM_PRESSED, SEM_ORIENTATION, SEM_VALUETEXT, SEM_LIVE,
        SEM_CURRENT, SEM_PRESSED, SEM_ORIENTATION, SEM_LEVEL
    };
    static const char *const booleans[] = {
        "aria-disabled", "aria-checked", "aria-expanded", "aria-selected",
        "aria-required", "aria-hidden", "readonly", "disabled", "checked",
        "required"
    };
    static const int boolean_keys[] = {
        SEM_ARIA_DISABLED, SEM_ARIA_CHECKED, SEM_ARIA_EXPANDED,
        SEM_ARIA_SELECTED, SEM_ARIA_REQUIRED, SEM_ARIA_HIDDEN,
        SEM_READONLY, SEM_DISABLED, SEM_CHECKED, SEM_REQUIRED
    };

    for (int i = 0; i < (int)(sizeof strings / sizeof strings[0]); i++) {
        Expr *e = attr(n, strings[i]);
        const char *s;
        if (!e) continue;
        s = eval_str(e, sc);
        if (!s) die("semantic attribute %s is not a string", strings[i]);
        add_sem_str(n, string_keys[i], s);
    }
    for (int i = 0; i < (int)(sizeof booleans / sizeof booleans[0]); i++)
        add_sem_bool(n, boolean_keys[i], attr(n, booleans[i]), sc);
    add_sem_number(n, SEM_LEVEL, attr(n, "level"), sc);
    add_sem_number(n, SEM_VALUENOW, attr(n, "aria-valuenow"), sc);
    add_sem_number(n, SEM_VALUEMIN, attr(n, "aria-valuemin"), sc);
    add_sem_number(n, SEM_VALUEMAX, attr(n, "aria-valuemax"), sc);

    {
        Expr *ve = attr(n, "value");
        if (ve) {
            int vtag = tag_id(n->name);
            if (vtag && strcmp(n->name, "input") == 0) {
                const char *vs = eval_str(ve, sc);
                if (vs) {
                    add_sem_str(n, SEM_VALUE, vs);
                } else if (ve->kind == EX_ID && state_slot(sc, ve->str) >= 0) {
                    add_sem_int(n, SEM_VALUE, state_slot(sc, ve->str));
                } else if (ve->kind == EX_INDEX && ve->a &&
                           ve->a->kind == EX_ID &&
                           state_slot(sc, ve->a->str) >= 0) {
                    Code vc;
                    memset(&vc, 0, sizeof vc);
                    push_i32(&vc, state_slot(sc, ve->a->str));
                    if (ve->b->kind == EX_ID && sc && sc->eachvar &&
                        strcmp(ve->b->str, sc->eachvar) == 0)
                        push_op(&vc, OP_ITER);
                    else
                        emit_expr(&vc, ve->b, sc, NULL, NULL, 0);
                    push_op(&vc, OP_ADD);
                    add_sem_code(n, SEM_VALUE, SEM_CODE, &vc);
                } else {
                    die("input value must be a state string or array element");
                }
            } else if (vtag) {
                die("the value attribute is only supported on <input>");
            }
        }
    }
}

typedef struct {
    Node *node;
    Scope *scope;
} Ref;

static int eval_const(Expr *e, Scope *sc, long *out);
static int state_slot(Scope *sc, const char *name);
static const char *eval_str(Expr *e, Scope *sc);

typedef struct {
    char s[1024];
    int n;
    int slots[BUNDLE_MAX_SLOTS];
    unsigned char sflags[BUNDLE_MAX_SLOTS];
    unsigned int scode_off[BUNDLE_MAX_SLOTS];
    unsigned short scode_len[BUNDLE_MAX_SLOTS];
    int ns;
} Fmt;

static void fmt_add(Fmt *f, const char *s);
static void fmt_expr(Fmt *f, Expr *e, Scope *sc);


static Node *semantic_text_node(Node *source, Scope *sc) {
    Node *n;
    Fmt f;

    n = new_node(ND_TEXT);
    n->kind = ND_TEXT;
    n->out_kind = NODE_TEXT;
    memset(&f, 0, sizeof f);
    if (source->kind == ND_TEXT) {
        fmt_add(&f, source->text);
    } else {
        fmt_expr(&f, source->expr, sc);
    }
    n->text = intern(f.s, f.n);
    n->nslots = f.ns;
    for (int i = 0; i < f.ns; i++) {
        n->slots[i] = f.slots[i];
        n->slotflags[i] = f.sflags[i];
        n->slotcode_off[i] = f.scode_off[i];
        n->slotcode_len[i] = f.scode_len[i];
    }
    return n;
}

static Scope scopepool[256];
static int nscope;

static void instantiate(Component *c, Node *inst, Scope *sc) {
    memset(sc, 0, sizeof *sc);
    sc->comp = c;
    for (int i = 0; i < c->nprops; i++) {
        Expr *e = attr(inst, c->props[i].name);
        sc->props[i] = e ? e : c->props[i].def;
    }
    for (int i = 0; i < c->nstate; i++) {
        long init = 0;
        if (c->asize[i] > 0) {
            if (next_slot + c->asize[i] > BUNDLE_MAX_STATE)
                die("too many state slots");
            sc->slots[i] = next_slot;
            next_slot += c->asize[i];
            if (c->skind[i])
                emit_array_s(sc->slots[i], c->asize[i], c->sprefix[i],
                             c->sinit[i] && c->sinit[i]->kind == EX_STR ?
                                 c->sinit[i]->str : "");
            else
                emit_array(sc->slots[i], c->asize[i]);
            continue;
        }
        if (next_slot >= BUNDLE_MAX_STATE) die("too many state slots");
        sc->slots[i] = next_slot++;
        if (c->skind[i]) {
            const char *sv = c->sinit[i] && c->sinit[i]->kind == EX_STR ?
                              c->sinit[i]->str : "";
            if (c->dkey[i]) emit_data(sc->slots[i], 0, c->dkey[i], 1, sv);
            else emit_state(sc->slots[i], 0, 1, sv);
            continue;
        }
        if (!eval_const(c->sinit[i], sc, &init)) die("state init is not constant");
        if (c->dkey[i]) emit_data(sc->slots[i], (int)init, c->dkey[i], 0, NULL);
        else emit_state(sc->slots[i], (int)init, 0, NULL);
    }
}

static void expand_node(Node *node, Scope *sc, Ref *out, int *count, int max) {
    int id;

    if (!node) return;
    if (node->kind == ND_FRAG) {
        for (int i = 0; i < node->nkids; i++)
            expand_node(node->kids[i], sc, out, count, max);
        return;
    }
    if (node->kind != ND_ELEM) return;

    id = tag_id(node->name);
    if (id) {
        if (tag_is_none(id)) return;
        if (*count >= max) die("too many children");
        out[*count].node = node;
        out[*count].scope = sc;
        (*count)++;
        return;
    }

    {
        Component *c = find_component(node->name);
        if (!c) {
            int imp = import_index(node->name);
            if (imp < 0) die("unknown element <%s>", node->name);
            if (!attr(node, "id"))
                die("embedded app needs an instance id: <%s>", node->name);
            node->embed = node->name;
            node->name = "embed";
            if (*count >= max) die("too many children");
            out[*count].node = node;
            out[*count].scope = sc;
            (*count)++;
            return;
        }
        if (nscope >= (int)(sizeof scopepool / sizeof scopepool[0]))
            die("too many component instances");
        {
            Scope *cs = &scopepool[nscope++];
            instantiate(c, node, cs);
            expand_node(c->ret, cs, out, count, max);
        }
    }
}

static int collect_children(Node *n, Scope *sc, Ref *out, int max) {
    int count = 0;

    for (int i = 0; i < n->nkids; i++)
        if (n->kids[i]->kind == ND_TEXT || n->kids[i]->kind == ND_EXPR) {
            if (count >= max) die("too many children");
            out[count].node = semantic_text_node(n->kids[i], sc);
            out[count].scope = sc;
            count++;
        } else if (n->kids[i]->kind == ND_ELEM) {
            expand_node(n->kids[i], sc, out, &count, max);
        }
    return count;
}


static void fmt_add(Fmt *f, const char *s) {
    while (*s) {
        if (*s == '%') {
            if (f->n >= (int)sizeof f->s - 2) die("text too long");
            f->s[f->n++] = '%';
        }
        if (f->n >= (int)sizeof f->s - 1) die("text too long");
        f->s[f->n++] = *s;
        s++;
    }
}

static const char *eval_str(Expr *e, Scope *sc);

static const char *eval_str(Expr *e, Scope *sc) {
    if (!e) return NULL;
    if (e->kind == EX_STR) return e->str;
    if (e->kind == EX_ID && sc) {
        for (int i = 0; i < sc->comp->nprops; i++)
            if (strcmp(sc->comp->props[i].name, e->str) == 0)
                return eval_str(sc->props[i], sc);
    }
    return NULL;
}

static void fmt_slot(Fmt *f, int slot, unsigned flags, Expr *idx, Scope *sc) {
    if (f->ns >= BUNDLE_MAX_SLOTS) die("too many text slots");
    if (f->n + 2 >= (int)sizeof f->s) die("text too long");
    f->s[f->n++] = 37;
    f->s[f->n++] = (flags & 1) ? 115 : 100;
    f->slots[f->ns] = slot;
    f->sflags[f->ns] = (unsigned char)flags;
    if (flags & 4) {
        Code c;

        if (!idx) die("missing slot index expression");
        memset(&c, 0, sizeof c);
        emit_expr(&c, idx, sc, NULL, NULL, 0);
        if (c.len + 1 > (int)sizeof c.code) die("slot code too large");
        c.code[c.len++] = OP_END;
        if (sem_code_used + (size_t)c.len > sizeof sem_code)
            die("semantic expression pool exhausted");
        f->scode_off[f->ns] = (unsigned int)sem_code_used;
        f->scode_len[f->ns] = (unsigned short)c.len;
        memcpy(sem_code + sem_code_used, c.code, (size_t)c.len);
        sem_code_used += (size_t)c.len;
    }
    f->ns++;
}

static void fmt_call(Fmt *f, Expr *e, Scope *sc) {
    int imp = import_index(e->a->str);
    int nargs = e->nargs;
    int dest;
    Code c;

    if (imp < 0 || nargs > 4) die("unsupported string call");
    {
        const ExportSig *sig = export_sig(imp);
        if (sig && nargs != sig->arity)
            die("%s expects %d arguments", e->a->str, sig->arity);
    }
    if (f->ns >= BUNDLE_MAX_SLOTS) die("too many text slots");
    if (f->n + 2 >= (int)sizeof f->s) die("text too long");
    memset(&c, 0, sizeof c);
    for (int i = 0; i < nargs; i++)
        emit_str_arg(&c, e->args[i], sc, NULL, NULL, 0, imp, i);
    dest = scratch_slot--;
    if (dest <= next_slot) die("too many state slots");
    if (c.len + 6 > (int)sizeof c.code) die("slot code too large");
    c.code[c.len++] = OP_CALLXS;
    c.code[c.len++] = (u8)imp;
    c.code[c.len++] = (u8)nargs;
    c.code[c.len++] = (u8)dest;
    c.code[c.len++] = (u8)(dest >> 8);
    c.code[c.len++] = OP_END;
    if (sem_code_used + (size_t)c.len > sizeof sem_code)
        die("semantic expression pool exhausted");
    f->s[f->n++] = 37;
    f->s[f->n++] = 115;
    f->slots[f->ns] = 0;
    f->sflags[f->ns] = 5;
    f->scode_off[f->ns] = (unsigned int)sem_code_used;
    f->scode_len[f->ns] = (unsigned short)c.len;
    memcpy(sem_code + sem_code_used, c.code, (size_t)c.len);
    sem_code_used += (size_t)c.len;
    f->ns++;
}

static void fmt_str_expr(Fmt *f, Expr *e, Scope *sc) {
    int base;
    if (!e) die("unsupported string display");
    switch (e->kind) {
    case EX_STR:
        fmt_add(f, e->str);
        return;
    case EX_ID:
        base = state_slot(sc, e->str);
        if (base < 0) die("unsupported string display");
        fmt_slot(f, base, state_kind(sc, e->str) ? 1 : 0, NULL, sc);
        return;
    case EX_INDEX:
        base = state_slot(sc, e->a->str);
        if (base < 0) die("unsupported string display");
        if (e->b->kind == EX_ID && sc->eachvar &&
            strcmp(e->b->str, sc->eachvar) == 0)
            fmt_slot(f, base, 3, NULL, sc);
        else
            fmt_slot(f, base, 5, e->b, sc);
        return;
    case EX_CALL:
        fmt_call(f, e, sc);
        return;
    case EX_BIN:
        if (e->op != 43) die("unsupported string display");
        fmt_str_expr(f, e->a, sc);
        fmt_str_expr(f, e->b, sc);
        return;
    default:
        die("unsupported string display");
    }
}

static void fmt_expr(Fmt *f, Expr *e, Scope *sc) {
    long v;
    const char *s;
    int slot;
    char tmp[32];
    int base;
    if (!e) die("unsupported text expression");
    if ((s = eval_str(e, sc))) {
        fmt_add(f, s);
        return;
    }
    if (is_str_expr(e, sc) ||
        (e->kind == EX_CALL && e->a->kind == EX_ID &&
         import_index(e->a->str) >= 0)) {
        /* Module calls display through the string slot; int-returning
         * exports render there at runtime. */
        fmt_str_expr(f, e, sc);
        return;
    }
    if (e->kind == EX_ID && (slot = state_slot(sc, e->str)) >= 0) {
        fmt_slot(f, slot, 0, NULL, sc);
        return;
    }
    if (eval_const(e, sc, &v)) {
        snprintf(tmp, sizeof tmp, "%ld", v);
        fmt_add(f, tmp);
        return;
    }
    if (e->kind == EX_INDEX && e->a->kind == EX_ID &&
        (base = state_slot(sc, e->a->str)) >= 0 &&
        !state_kind(sc, e->a->str)) {
        if (e->b->kind == EX_ID && sc->eachvar &&
            strcmp(e->b->str, sc->eachvar) == 0)
            fmt_slot(f, base, 2, NULL, sc);
        else
            fmt_slot(f, base, 4, e->b, sc);
        return;
    }
    die("unsupported text expression");
}

static void fmt_build(Node *n, Scope *sc, Fmt *f) {
    for (int i = 0; i < n->nkids; i++) {
        Node *k = n->kids[i];
        if (k->kind == ND_TEXT) {
            fmt_add(f, k->text);
        } else if (k->kind == ND_EXPR) {
            fmt_expr(f, k->expr, sc);
        } else if (k->kind == ND_ELEM) {
            int id = tag_id(k->name);
            if (id && tag_is_inline(id)) fmt_build(k, sc, f);
        }
    }
    f->s[f->n] = 0;
}

static int attr_int(Node *n, const char *name, int *out) {
    Expr *e = attr(n, name);
    long v;

    if (!e) return 0;
    if (!eval_const(e, NULL, &v)) die("attribute %s is not constant", name);
    if (v < INT_MIN || v > INT_MAX) die("attribute %s out of range", name);
    *out = (int)v;
    return 1;
}

static void apply_direct_style(Node *n, Style *st) {
    int v;

    if (attr_int(n, "margin", &v)) {
        for (int i = 0; i < 4; i++) st->margin[i] = (short)v;
        st->flags |= STYLE_MARGIN;
    }
    if (attr_int(n, "padding", &v)) {
        for (int i = 0; i < 4; i++) st->padding[i] = (short)v;
        st->flags |= STYLE_PADDING;
    }
    if (attr_int(n, "width", &v)) {
        st->width_mode = STYLE_PX;
        st->width = (short)v;
        st->flags |= STYLE_WIDTH;
    }
    if (attr_int(n, "height", &v)) {
        st->height_mode = STYLE_PX;
        st->height = (short)v;
        st->flags |= STYLE_HEIGHT;
    }
    if (attr(n, "bg")) {
        st->bg = color_attr(n, "bg", 0);
        st->flags |= STYLE_BG;
    }
    if (attr(n, "color")) {
        st->color = color_attr(n, "color", 0);
        st->flags |= STYLE_COLOR;
    }
    if (attr_int(n, "font-size", &v)) {
        if (v < 0 || v > 255) die("font-size out of range");
        st->size = (unsigned char)v;
        st->flags |= STYLE_SIZE;
    }
    if (attr(n, "font-family")) {
        css_font_family(st, str_attr(n, "font-family", ""));
    }
    if (attr(n, "font-weight")) {
        int wv;
        if (attr_int(n, "font-weight", &wv)) {
            if (wv < 100 || wv > 900) die("font-weight out of range");
            st->weight = wv >= 600 ? 1 : 0;
        } else {
            const char *w = str_attr(n, "font-weight", "");
            if (strcmp(w, "bold") == 0) st->weight = 1;
            else if (strcmp(w, "normal") == 0) st->weight = 0;
            else die("unknown font-weight");
        }
        st->flags |= STYLE_WEIGHT;
    }
    if (attr(n, "font-style")) {
        const char *sl = str_attr(n, "font-style", "");
        if (strcmp(sl, "italic") == 0 || strcmp(sl, "oblique") == 0) st->italic = 1;
        else if (strcmp(sl, "normal") == 0) st->italic = 0;
        else die("unknown font-style");
        st->flags |= STYLE_ITALIC;
    }
}

static void emit_text_node(Node *n) {
    if (emitted_nodes >= BUNDLE_MAX_NODE) die("too many nodes");
    emitted_nodes++;
    put8(REC_TEXT);
    put16(0);
    putstr(n->text);
    put16(n->nslots);
    for (int i = 0; i < n->nslots; i++) {
        put8(n->slotflags[i]);
        put16(n->slots[i]);
        if (n->slotflags[i] & 4) {
            put16(n->slotcode_len[i]);
            for (int j = 0; j < n->slotcode_len[i]; j++)
                put8(sem_code[n->slotcode_off[i] + j]);
        }
    }
}

static int resolve_jsx_handler(Expr *e, Scope *sc, int *argiter, int *arg) {
    const char *hname = NULL;
    long v;
    int hi = -1;

    if (!sc) die("handler outside a component");
    if (e->kind == EX_ID) {
        hname = e->str;
        *argiter = 0;
        *arg = 0;
    } else if (e->kind == EX_CALL && e->a->kind == EX_ID) {
        hname = e->a->str;
        if (e->nargs != 1) die("handler call needs one argument");
        if (eval_const(e->args[0], sc, &v)) {
            *argiter = 0;
            *arg = (int)v;
        } else if (e->args[0]->kind == EX_ID && sc->eachvar &&
                   strcmp(e->args[0]->str, sc->eachvar) == 0) {
            *argiter = 1;
            *arg = 0;
        } else {
            die("handler argument must be constant or the each variable");
        }
    } else {
        die("handler must name a function");
    }
    for (int i = 0; i < sc->comp->nhandlers; i++)
        if (strcmp(sc->comp->hname[i], hname) == 0) hi = i;
    if (hi < 0) die("unknown handler %s", hname);
    return hi;
}

static void emit_sems(Node *n) {
    put8(n->nsem ? REC_SEM : 0);
    if (n->nsem) {
        put8(n->nsem);
        for (int i = 0; i < n->nsem; i++) {
            PackSem *a = &n->sem[i];
            put8(a->key);
            put8(a->type);
            if (a->type == SEM_STRING) putstr(a->str);
            else if (a->type == SEM_BOOL) put8(a->int_value);
            else if (a->type == SEM_INT) put32((u32)a->int_value);
            else {
                put16(a->code_len);
                for (int j = 0; j < a->code_len; j++)
                    put8(sem_code[a->code_off + j]);
            }
        }
    }
}

static void emit_node(Node *n, Scope *sc, const CssNode *parent);

static void emit_kids(Node *n, Scope *sc, Ref *refs, int nk,
                      const CssNode *parent) {
    (void)n;
    put16(nk);
    for (int i = 0; i < nk; i++)
        if (refs[i].node->out_kind == NODE_TEXT)
            emit_text_node(refs[i].node);
        else
            emit_node(refs[i].node, refs[i].scope, parent);
}

static void emit_node(Node *n, Scope *sc, const CssNode *parent) {
    int id = tag_id(n->name);
    int kind;
    Fmt f;
    Style st;
    CssNode me={0};
    const char *inline_style;
    int has_when = 0;
    unsigned char wcode[BUNDLE_MAX_CODE];
    int wlen = 0;
    Ref refs[BUNDLE_MAX_KIDS];
    int nk = 0;
    int sid;
    int nev = 0;
    int ekind[8], eev[8], earg[8], eiter[8];

    if (!id) die("unknown element <%s>", n->name);
    kind = tag_kind(id);
    if (++emit_depth > BUNDLE_MAX_DEPTH) die("element tree too deep");
    memset(&me, 0, sizeof me);

    if (kind == ELEM_EACH) {
        Expr *ofe = attr(n, "of");
        Expr *ase = attr(n, "as");
        Expr *ce = attr(n, "count");
        const char *asname, *ov;

        if (!ofe || ofe->kind != EX_ID) die("<each> needs of={array}");
        if (state_slot(sc, ofe->str) < 0) die("<each> of must be a state array");
        if (!ase || ase->kind != EX_STR) die("<each> needs as=name string");
        asname = ase->str;
        if (!ce) die("<each> needs count={n}");
        add_sem_expr(n, SEM_EACH_COUNT, SEM_CODE, ce, sc);
        ov = sc->eachvar;
        sc->eachvar = asname;
        nk = collect_children(n, sc, refs, BUNDLE_MAX_KIDS);
        me.tag = "each";
        if (emitted_nodes >= BUNDLE_MAX_NODE) die("too many elements");
        emitted_nodes++;
        put8(REC_ELEM);
        put8(id);
        put16(0);
        putstr("");
        put16(0);
        put8(0);
        put8(0);
        emit_sems(n);
        emit_kids(n, sc, refs, nk, &me);
        sc->eachvar = ov;
        emit_depth--;
        return;
    }
    if (kind == ELEM_NONE) {
        emit_depth--;
        return;
    }
    if (emitted_nodes >= BUNDLE_MAX_NODE) die("too many elements");
    emitted_nodes++;
    memset(&st, 0, sizeof st);
    me.tag = n->name;
    me.id = str_attr(n, "id", "");
    me.classes = str_attr(n, "className", "");
    me.parent = parent;
    css_compute(&me, &st);
    inline_style = str_attr(n, "style", NULL);
    if (inline_style) css_apply_inline(inline_style, &st);
    apply_direct_style(n, &st);
    sid = intern_style(&st);

    memset(&f, 0, sizeof f);
    fmt_build(n, sc, &f);
    if (kind == ELEM_INPUT) {
        Expr *v = attr(n, "value");
        if (v && v->kind == EX_STR) {
            memset(&f, 0, sizeof f);
            fmt_add(&f, v->str);
        }
    }
    {
        static const struct { const char *name; int kind; } evs[] = {
            {"onClick", 0}, {"onDragStart", 1}, {"onDrop", 2}, {"onInput", 3},
        };
        for (int i = 0; i < 4; i++) {
            Expr *e = attr(n, evs[i].name);
            int hi, argiter = 0, arg = 0;
            if (!e) continue;
            hi = resolve_jsx_handler(e, sc, &argiter, &arg);
            if (nev >= 4) die("too many events");
            ekind[nev] = evs[i].kind;
            eev[nev] = next_event++;
            earg[nev] = arg;
            eiter[nev] = argiter;
            nev++;
            emit_handler(sc->comp->handlers[hi], sc, eev[nev - 1]);
        }
    }
    if (kind != ELEM_BR && kind != ELEM_HR && !n->embed)
        nk = collect_children(n, sc, refs, BUNDLE_MAX_KIDS);
    collect_semantic(n, sc);
    if (n->embed) add_sem_str(n, SEM_TARGET, n->embed);
    {
        Expr *w = attr(n, "when");
        if (w) {
            Code wc;
            memset(&wc, 0, sizeof wc);
            emit_expr(&wc, w, sc, NULL, NULL, 0);
            if (wc.len + 1 > (int)sizeof wc.code) die("when code too large");
            wc.code[wc.len++] = OP_END;
            wlen = wc.len;
            memcpy(wcode, wc.code, (size_t)wc.len);
            has_when = 1;
        }
    }
    put8(REC_ELEM);
    if (id > 255) die("element id out of range");
    put8(id);
    put16(sid);
    putstr(f.s);
    put16(f.ns);
    for (int i = 0; i < f.ns; i++) {
        put8(f.sflags[i]);
        put16(f.slots[i]);
        if (f.sflags[i] & 4) {
            put16(f.scode_len[i]);
            for (int j = 0; j < f.scode_len[i]; j++)
                put8(sem_code[f.scode_off[i] + j]);
        }
    }
    put8(nev);
    for (int i = 0; i < nev; i++) {
        put8(ekind[i]);
        put16(eev[i]);
        put8(eiter[i] ? 1 : 0);
        if (!eiter[i]) put32((u32)earg[i]);
    }
    put8(has_when);
    if (has_when) {
        put16(wlen);
        for (int i = 0; i < wlen; i++) put8(wcode[i]);
    }
    emit_sems(n);
    put16(nk);
    for (int i = 0; i < nk; i++)
        if (refs[i].node->out_kind == NODE_TEXT)
            emit_text_node(refs[i].node);
        else
            emit_node(refs[i].node, refs[i].scope, &me);
    emit_depth--;
}


static Component *entry_component(void) {
    if (default_name)
        for (int i = 0; i < ncomp; i++)
            if (strcmp(comps[i].name, default_name) == 0) return &comps[i];
    for (int i = 0; i < ncomp; i++)
        if (comps[i].is_default) return &comps[i];
    for (int i = 0; i < ncomp; i++)
        if (strcmp(comps[i].name, "main") == 0) return &comps[i];
    return NULL;
}

static void emit_script(void) {
    Component *c = entry_component();
    Scope *sc;

    if (!c) die("no <window> and no main(): nothing to run");
    if (nscope >= (int)(sizeof scopepool / sizeof scopepool[0]))
        die("too many component instances");
    sc = &scopepool[nscope++];
    instantiate(c, NULL, sc);
    emit_handler(c->body, sc, EVENT_ENTRY);
}

static void emit_root(void) {
    Node *r = root;
    long w, h;
    u32 bg;
    const char *title;
    CssNode win={0};
    Ref refs[BUNDLE_MAX_KIDS];
    int nk;

    if (!r) {
        emit_script();
        return;
    }
    if (r->kind != ND_ELEM || strcmp(r->name, "window") != 0)
        die("root must be <window>");
    w = num_attr(r, "w", 320, NULL);
    h = num_attr(r, "h", 200, NULL);
    bg = color_attr(r, "bg", 0);
    title = str_attr(r, "title", "app");

    put8(REC_WINDOW);
    put16(checked_i16((int)w, "window width"));
    put16(checked_i16((int)h, "window height"));
    put32(bg);
    putstr(title);

    memset(&win, 0, sizeof win);
    win.tag = "window";
    win.id = str_attr(r, "id", "");
    win.classes = str_attr(r, "className", "");

    nk = collect_children(r, NULL, refs, BUNDLE_MAX_KIDS);
    for (int i = 0; i < nk; i++)
        if (refs[i].node->out_kind == NODE_TEXT)
            emit_text_node(refs[i].node);
        else
            emit_node(refs[i].node, refs[i].scope, &win);
}

static void build_bundle(void) {
    if (metadata_id && app_id && strcmp(metadata_id, app_id) != 0)
        die("--id conflicts with metadata id");
    if (!app_id && metadata_id) app_id = metadata_id;
    outlen = 0;
    soutlen = 0;
    houtlen = 0;
    next_slot = 0;
    next_event = 0;
    emitted_nodes = 0;
    emit_depth = 0;
    nscope = 0;
    nstyles = 0;
    nfontstacks = 1;
    nstrlit_tab = 0;
    for (int i = 0; i < 4; i++) put8(ZX_APP_MAGIC[i]);
    put8(ZX_APP_VERSION);
    put8(0);
    put8(0);
    put8(0);
    if (app_id) {
        put8(REC_APP_ID);
        putstr(app_id);
    }
    for (int i = 0; i < nimport; i++) {
        put8(REC_IMPORT);
        putstr(imports[i].alias);
        putstr(imports[i].id);
    }
    if (probe_mode) {
        put8(REC_END);
        return;
    }
    emit_metadata();
    emit_root();
    put8(REC_STRPOOL);
    put16(nstrlit_tab);
    for (int i = 0; i < nstrlit_tab; i++) putstr(strlit_tab[i]);
    put8(REC_FONTS);
    put16(nfontstacks);
    for (int i = 0; i < nfontstacks; i++) {
        put8(fontstack_len[i]);
        for (int j = 0; j < fontstack_len[i]; j++) putstr(fontstacks[i][j]);
    }
    for (int i = 0; i < nstyles; i++) {
        put8(REC_STYLE);
        put_style(&style_table[i]);
    }
    for (size_t i = 0; i < soutlen; i++) put8(sout[i]);
    for (size_t i = 0; i < houtlen; i++) put8(hout[i]);
    put8(REC_END);
}

static int handler_returns_string(const Handler *h) {
    if (!h) return 0;
    for (int i = 0; i < h->n; i++) {
        const Stmt *st = &h->st[i];
        if (st->kind == ST_RETURN && st->ex && is_str_expr(st->ex, NULL)) return 1;
        if (handler_returns_string(st->body1) || handler_returns_string(st->body2))
            return 1;
    }
    return 0;
}

static void build_library(void) {
    if (!app_id) die("library images need --id");
    if (!ncomp) die("library source exports no functions");
    outlen = 0;
    nstrlit_tab = 0;
    for (int i = 0; i < 4; i++) put8(ZX_LIBRARY_MAGIC[i]);
    put8(ZX_LIBRARY_VERSION);
    put8(0);
    put8(0);
    put8(0);
    put8(REC_APP_ID);
    putstr(app_id);
    for (int i = 0; i < ncomp; i++) {
        Component *c = &comps[i];
        Code code;

        memset(&code, 0, sizeof code);
        emit_code_ctx = &code;
        library_emit = 1;
        emit_stmts(c->body, &code, NULL);
        library_emit = 0;
        int retstr = handler_returns_string(c->body);
        emit_code_ctx = NULL;
        for (int i = 0; i < code.nretpatch; i++) patch_jump(&code, code.retpatch[i], code.len);
        if (code.len + 1 > (int)sizeof code.code) die("export too large");
        code.code[code.len++] = OP_END;
        unsigned char mask = 0;
        for (int j = 0; j < c->body->nparams && j < 4; j++)
            if (c->body->paramstr[j]) mask |= (unsigned char)(1u << j);
        put8(REC_EXPORT);
        putstr(c->name);
        put8(retstr ? 2 : 1);
        put8(mask);
        put8(c->nprops);
        put16(code.len);
        for (int j = 0; j < code.len; j++) put8(code.code[j]);
    }
    put8(REC_STRPOOL);
    put16(nstrlit_tab);
    for (int i = 0; i < nstrlit_tab; i++) putstr(strlit_tab[i]);
    put8(REC_END);
}

static void usage(const char *prog) {
    fprintf(stderr,
        "usage: %s file.tsx --id owner/name -o out.zx [--library] [--probe]\n"
        "       [--module-images list.txt] [--catalog catalog.txt]\n"
        "       %s --dump out.zx\n", prog, prog);
    exit(1);
}

int main(int argc, char **argv) {
    const char *infile = NULL;
    const char *outfile = "out.zx";
    int dump_after = 0;

    if (argc >= 3 && strcmp(argv[1], "--dump") == 0)
        return dump_file(argv[2]);
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (++i >= argc) usage(argv[0]);
            outfile = argv[i];
        } else if (strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--dump") == 0) {
            dump_after = 1;
        } else if (strcmp(argv[i], "--id") == 0) {
            if (++i >= argc) usage(argv[0]);
            app_id = argv[i];
        } else if (strcmp(argv[i], "--catalog") == 0) {
            if (++i >= argc) usage(argv[0]);
            catalog_path = argv[i];
        } else if (strcmp(argv[i], "--library") == 0) {
            library_mode = 1;
        } else if (strcmp(argv[i], "--probe") == 0) {
            probe_mode = 1;
        } else if (strcmp(argv[i], "--module-images") == 0) {
            if (++i >= argc) usage(argv[0]);
            FILE *lf = fopen(argv[i], "r");
            if (!lf) die("cannot read %s: %s", argv[i], strerror(errno));
            char line[8192];
            while (fgets(line, sizeof line, lf)) {
                size_t n = strlen(line);
                while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
                    line[--n] = 0;
                if (!n) continue;
                char *eq = strchr(line, '=');
                if (!eq) die("%s: expected id=path", argv[i]);
                *eq = 0;
                load_module_image(line, eq + 1);
            }
            fclose(lf);
        } else {
            infile = argv[i];
        }
    }
    if (!infile) usage(argv[0]);

    path = infile;
    {
        FILE *f = fopen(infile, "rb");
        if (!f) {
            perror(infile);
            return 1;
        }
        slen = (int)fread(src, 1, sizeof src - 1, f);
        if (ferror(f) || slen == (int)sizeof src - 1) {
            fprintf(stderr, "%s: file too large\n", infile);
            fclose(f);
            return 1;
        }
        fclose(f);
        src[slen] = 0;
    }
    p.s = src;
    p.i = 0;
    p.line = 1;
    parse_program(&p);
    if (library_mode) build_library();
    else build_bundle();

    {
        FILE *f = fopen(outfile, "wb");
        if (!f) {
            perror(outfile);
            return 1;
        }
        if (fwrite(out, 1, outlen, f) != outlen) {
            perror(outfile);
            fclose(f);
            return 1;
        }
        fclose(f);
    }
    printf("%s: %zu bytes\n", outfile, outlen);
    if (dump_after) return dump_file(outfile);
    return 0;
}
