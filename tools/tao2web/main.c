#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "bundle_internal.h"
#include "elements.h"
#include "tao2web_runtime.h"

static const char *const tags[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};
static const unsigned char margins[] = {
#define X(n, k, m, p, s) m,
    ELEMENTS(X)
#undef X
};
static const unsigned char paddings[] = {
#define X(n, k, m, p, s) p,
    ELEMENTS(X)
#undef X
};
static const unsigned char sizes[] = {
#define X(n, k, m, p, s) s,
    ELEMENTS(X)
#undef X
};

void bundle_fatal(const char *fmt, ...) {
    va_list ap;
    fputs("tao2web: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static void html(FILE *out, const char *text) {
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        switch (*p) {
        case '&': fputs("&amp;", out); break;
        case '<': fputs("&lt;", out); break;
        case '>': fputs("&gt;", out); break;
        case '"': fputs("&quot;", out); break;
        case '\'': fputs("&#39;", out); break;
        default: fputc(*p, out); break;
        }
    }
}

static void json(FILE *out, const char *text) {
    fputc('"', out);
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == '"' || *p == '\\') fprintf(out, "\\%c", *p);
        else if (*p < 32 || *p == '<' || *p == '>' || *p == '&')
            fprintf(out, "\\u%04x", *p);
        else fputc(*p, out);
    }
    fputc('"', out);
}

static void bytes(FILE *out, const unsigned char *data, int len) {
    fputc('[', out);
    for (int i = 0; i < len; i++) fprintf(out, "%s%u", i ? "," : "", data[i]);
    fputc(']', out);
}

static void text(FILE *out, Bundle *b, Node *node) {
    const char *p = node->text;
    int slot = 0;
    while (*p) {
        if (p[0] == '%' && p[1] == 'd') {
            if (slot >= node->nslots) bundle_fatal("missing text slot");
            fprintf(out, "%d", b->state[node->slots[slot++]]);
            p += 2;
        } else if (p[0] == '%' && p[1] == '%') {
            fputc('%', out);
            p += 2;
        } else {
            char ch[2] = {*p++, 0};
            html(out, ch);
        }
    }
    if (slot != node->nslots) bundle_fatal("unused text slot");
}

static int is_void(const char *tag) {
    const char *const names[] = {"area", "base", "br", "col", "embed", "hr",
        "img", "input", "link", "meta", "param", "source", "track", "wbr"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!strcmp(tag, names[i])) return 1;
    return 0;
}

static const char *const attributes[SEM_KEY_COUNT] = {
    [SEM_ID] = "id", [SEM_ROLE] = "role", [SEM_HREF] = "href",
    [SEM_FOR] = "for", [SEM_ALT] = "alt", [SEM_TITLE] = "title",
    [SEM_ARIA_LABEL] = "aria-label", [SEM_ARIA_LABELLEDBY] = "aria-labelledby",
    [SEM_ARIA_DESCRIBEDBY] = "aria-describedby", [SEM_ARIA_DETAILS] = "aria-details",
    [SEM_ARIA_DISABLED] = "aria-disabled", [SEM_ARIA_CHECKED] = "aria-checked",
    [SEM_ARIA_EXPANDED] = "aria-expanded", [SEM_ARIA_SELECTED] = "aria-selected",
    [SEM_ARIA_REQUIRED] = "aria-required", [SEM_ARIA_HIDDEN] = "aria-hidden",
    [SEM_ARIA_CONTROLS] = "aria-controls", [SEM_ARIA_OWNS] = "aria-owns",
    [SEM_ARIA_ACTIVEDESCENDANT] = "aria-activedescendant", [SEM_VALUE] = "value",
    [SEM_PLACEHOLDER] = "placeholder", [SEM_NAME] = "name", [SEM_TYPE] = "type",
    [SEM_TARGET] = "target", [SEM_REL] = "rel", [SEM_LANG] = "lang",
    [SEM_LEVEL] = "aria-level", [SEM_VALUENOW] = "aria-valuenow",
    [SEM_VALUEMIN] = "aria-valuemin", [SEM_VALUEMAX] = "aria-valuemax",
    [SEM_VALUETEXT] = "aria-valuetext", [SEM_LIVE] = "aria-live",
    [SEM_CURRENT] = "aria-current", [SEM_PRESSED] = "aria-pressed",
    [SEM_ORIENTATION] = "aria-orientation", [SEM_READONLY] = "readonly",
    [SEM_DISABLED] = "disabled", [SEM_CHECKED] = "checked", [SEM_REQUIRED] = "required",
};

static int boolean_attribute(int key) {
    return key == SEM_READONLY || key == SEM_DISABLED || key == SEM_CHECKED || key == SEM_REQUIRED;
}

static int boolean_value(int key) {
    return boolean_attribute(key) || (key >= SEM_ARIA_DISABLED && key <= SEM_ARIA_HIDDEN);
}

static int dynamic_text(const Node *node) {
    return node->nslots && (node->kind == NODE_TEXT || !node->nkids);
}

static int has_binding(const Node *node) {
    if (dynamic_text(node) || node->when_len || node->event != EVENT_ENTRY) return 1;
    for (int i = 0; i < node->nsem; i++) if (node->sem[i].type == SEM_CODE) return 1;
    return 0;
}

static void semantic(FILE *out, Bundle *b, const SemAttr *a) {
    if (a->key >= SEM_KEY_COUNT || !attributes[a->key]) bundle_fatal("unknown semantic attribute");
    int value = a->type == SEM_CODE
        ? bundle_eval(b, b->whenpool + a->code_off, a->code_len) : a->int_value;
    if (boolean_attribute(a->key)) {
        if (a->type == SEM_STRING) bundle_fatal("invalid boolean attribute");
        if (value) fprintf(out, " %s", attributes[a->key]);
        return;
    }
    fprintf(out, " %s=\"", attributes[a->key]);
    if (a->type == SEM_STRING) html(out, a->str);
    else if (boolean_value(a->key)) fputs(value ? "true" : "false", out);
    else fprintf(out, "%d", value);
    fputc('"', out);
}

static void element(FILE *out, Bundle *b, int id) {
    Node *n = &b->node[id];
    if (n->kind == NODE_TEXT) {
        if (dynamic_text(n)) fprintf(out, "<!--tao:text:%d-->", id);
        text(out, b, n);
        if (dynamic_text(n)) fputs("<!--/tao:text-->", out);
        return;
    }
    const char *tag = tags[n->tag - 1];
    if (!strcmp(tag, "html") || !strcmp(tag, "body"))
        bundle_fatal("nested <%s> document wrappers are not supported", tag);
    if (n->nslots && (!strcmp(tag, "textarea") || !strcmp(tag, "input")))
        bundle_fatal("dynamic <%s> values are not supported", tag);
    fprintf(out, "<%s data-tao-style=\"%d\"", tag, n->style_id);
    if (has_binding(n)) fprintf(out, " data-tao=\"%d\"", id);
    if (n->when_len && !bundle_eval(b, b->whenpool + n->when_off, n->when_len))
        fputs(" hidden", out);
    int has_type = 0, has_value = 0;
    for (int i = 0; i < n->nsem; i++) {
        has_type |= n->sem[i].key == SEM_TYPE;
        has_value |= n->sem[i].key == SEM_VALUE;
        semantic(out, b, &n->sem[i]);
    }
    if (!strcmp(tag, "button") && !has_type) fputs(" type=\"button\"", out);
    if (!strcmp(tag, "input") && !has_value && *n->text) {
        fputs(" value=\"", out); text(out, b, n); fputc('"', out);
    }
    fputc('>', out);
    if (is_void(tag)) {
        if (n->nkids) bundle_fatal("unsupported children on <%s>", tag);
        return;
    }
    if (!n->nkids) {
        if (dynamic_text(n)) fprintf(out, "<!--tao:text:%d-->", id);
        text(out, b, n);
        if (dynamic_text(n)) fputs("<!--/tao:text-->", out);
    }
    for (int i = 0; i < n->nkids; i++) element(out, b, n->kids[i]);
    fprintf(out, "</%s>", tag);
}

static void css(FILE *out, Bundle *b) {
    fputs("*{box-sizing:border-box}[hidden]{display:none!important}\n"
          "body{margin:0;min-height:100vh;font:16px sans-serif;color:#fff;", out);
    fprintf(out, "background:#%06lx}\n", b->scene.bg & 0xffffffUL);
    fputs("button,input,select,textarea{font:inherit;color:inherit}"
          "button{background:#333;border:0}\n", out);
    for (size_t i = 0; i < sizeof tags / sizeof tags[0]; i++) {
        int used = 0;
        for (int j = 0; j < b->nnode; j++)
            if (b->node[j].tag == (int)i + 1) used = 1;
        if (!used) continue;
        fprintf(out, "%s{margin:%upx;padding:%upx;", tags[i], margins[i], paddings[i]);
        if (sizes[i]) fprintf(out, "font-size:%upx;", sizes[i]);
        fputs("}\n", out);
    }
    for (int i = 0; i < b->nstyle; i++) {
        const Style *s = &b->style[i];
        fprintf(out, "[data-tao-style=\"%d\"]{", i);
        if (s->flags & STYLE_MARGIN)
            fprintf(out, "margin:%dpx %dpx %dpx %dpx;", s->margin[0], s->margin[1], s->margin[2], s->margin[3]);
        if (s->flags & STYLE_PADDING)
            fprintf(out, "padding:%dpx %dpx %dpx %dpx;", s->padding[0], s->padding[1], s->padding[2], s->padding[3]);
        if (s->flags & STYLE_WIDTH) {
            if (s->width_mode > STYLE_PERCENT) bundle_fatal("invalid width mode");
            if (s->width_mode == STYLE_AUTO) fputs("width:auto;", out);
            else fprintf(out, "width:%d%s;", s->width, s->width_mode == STYLE_PERCENT ? "%" : "px");
        }
        if (s->flags & STYLE_HEIGHT) {
            if (s->height_mode > STYLE_PERCENT) bundle_fatal("invalid height mode");
            if (s->height_mode == STYLE_AUTO) fputs("height:auto;", out);
            else fprintf(out, "height:%d%s;", s->height, s->height_mode == STYLE_PERCENT ? "%" : "px");
        }
        if (s->flags & STYLE_BG) fprintf(out, "background:#%06lx;", s->bg & 0xffffffUL);
        if (s->flags & STYLE_COLOR) fprintf(out, "color:#%06lx;", s->color & 0xffffffUL);
        if (s->flags & STYLE_SIZE) fprintf(out, "font-size:%upx;", s->size);
        if (s->flags & STYLE_DISPLAY) {
            const char *const values[] = {"revert", "block", "flex", "none"};
            if (s->display > STYLE_DISPLAY_NONE) bundle_fatal("invalid display value");
            fprintf(out, "display:%s;", values[s->display]);
        }
        if (s->flags & STYLE_DIRECTION) {
            if (s->direction > FLEX_COLUMN) bundle_fatal("invalid flex direction");
            fprintf(out, "flex-direction:%s;", s->direction == FLEX_COLUMN ? "column" : "row");
        }
        if (s->flags & STYLE_JUSTIFY) {
            const char *const values[] = {"flex-start", "center", "flex-end", "space-between", "space-around"};
            if (s->justify > JUSTIFY_SPACE_AROUND) bundle_fatal("invalid justify value");
            fprintf(out, "justify-content:%s;", values[s->justify]);
        }
        if (s->flags & STYLE_ALIGN) {
            const char *const values[] = {"flex-start", "center", "flex-end", "stretch"};
            if (s->align > ALIGN_STRETCH) bundle_fatal("invalid align value");
            fprintf(out, "align-items:%s;", values[s->align]);
        }
        if (s->flags & STYLE_GAP) fprintf(out, "gap:%dpx;", s->gap);
        if (s->flags & STYLE_GROW) fprintf(out, "flex-grow:%u;", s->grow);
        if (s->flags & STYLE_RADIUS) fprintf(out, "border-radius:%upx;", s->radius);
        if (s->flags & STYLE_BORDER) fprintf(out, "border:%upx solid;", s->border);
        if (s->flags & STYLE_BORDER_COLOR) fprintf(out, "border-color:#%06lx;", s->border_color & 0xffffffUL);
        fputs("}\n", out);
    }
}

static void script(FILE *out, Bundle *b) {
    fputs("import {mount} from './runtime.js';\nmount({state:[", out);
    for (int i = 0; i < BUNDLE_MAX_STATE; i++) fprintf(out, "%s%d", i ? "," : "", b->state[i]);
    fputs("],handlers:{", out);
    for (int i = 0; i < b->nhandlers; i++) {
        fprintf(out, "%s\"%d\":", i ? "," : "", b->handlers[i].event);
        bytes(out, b->handlers[i].code, b->handlers[i].len);
    }
    fputs("},bindings:[", out);
    int count = 0;
    for (int i = 0; i < b->nnode; i++) {
        const Node *n = &b->node[i];
        if (!has_binding(n)) continue;
        fprintf(out, "%s{id:%d", count++ ? "," : "", i);
        if (dynamic_text(n)) {
            fputs(",text:", out);
            json(out, n->text);
            fputs(",slots:", out);
            bytes(out, n->slots, n->nslots);
        }
        if (n->when_len) {
            fputs(",when:", out);
            bytes(out, b->whenpool + n->when_off, n->when_len);
        }
        fputs(",attributes:[", out);
        int attrs = 0;
        for (int j = 0; j < n->nsem; j++) {
            const SemAttr *a = &n->sem[j];
            if (a->type != SEM_CODE) continue;
            fprintf(out, "%s{name:", attrs++ ? "," : "");
            json(out, attributes[a->key]);
            fprintf(out, ",boolean:%s,flag:%s,code:",
                boolean_attribute(a->key) ? "true" : "false",
                boolean_value(a->key) ? "true" : "false");
            bytes(out, b->whenpool + a->code_off, a->code_len);
            fputc('}', out);
        }
        fputc(']', out);
        if (n->event != EVENT_ENTRY) fprintf(out, ",event:%d,arg:%d", n->event, n->arg);
        fputc('}', out);
    }
    fputs("]});\n", out);
}

static FILE *output(const char *dir, const char *name) {
    char path[4096];
    if (snprintf(path, sizeof path, "%s/%s", dir, name) >= (int)sizeof path)
        bundle_fatal("output path too long");
    FILE *file = fopen(path, "wb");
    if (!file) bundle_fatal("%s: %s", path, strerror(errno));
    return file;
}

static void finish(FILE *file) {
    int bad = ferror(file);
    if (fclose(file) != 0 || bad) bundle_fatal("cannot write output: %s", strerror(errno));
}

static void write_stream(const char *dir, const char *name, FILE *stream) {
    unsigned char buffer[8192];
    if (ferror(stream) || fseek(stream, 0, SEEK_SET))
        bundle_fatal("cannot render %s", name);
    FILE *file = output(dir, name);
    size_t count;
    while ((count = fread(buffer, 1, sizeof buffer, stream)))
        if (fwrite(buffer, 1, count, file) != count)
            bundle_fatal("cannot write %s", name);
    if (ferror(stream)) bundle_fatal("cannot read %s stream", name);
    finish(file);
    fclose(stream);
}

static void directory(const char *dir) {
    char *path = strdup(dir);
    if (!path) bundle_fatal("out of memory");
    for (char *p = path + 1;; p++) {
        if (*p != '/' && *p) continue;
        char end = *p;
        *p = 0;
        if (mkdir(path, 0755) && errno != EEXIST)
            bundle_fatal("%s: %s", path, strerror(errno));
        *p = end;
        if (!end) break;
    }
    free(path);
}

int main(int argc, char **argv) {
    const char *input = NULL, *dir = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            puts("usage: tao2web INPUT.tao -o DIRECTORY");
            return 0;
        }
        if (!strcmp(argv[i], "-o") && i + 1 < argc && !dir) dir = argv[++i];
        else if (argv[i][0] != '-' && !input) input = argv[i];
        else bundle_fatal("usage: tao2web INPUT.tao -o DIRECTORY");
    }
    if (!input || !dir || !*dir) bundle_fatal("usage: tao2web INPUT.tao -o DIRECTORY");
    unsigned char data[128 * 1024 + 1];
    FILE *file = fopen(input, "rb");
    if (!file) bundle_fatal("%s: %s", input, strerror(errno));
    size_t len = fread(data, 1, sizeof data, file);
    int bad = ferror(file);
    fclose(file);
    if (bad || len >= sizeof data) bundle_fatal("cannot read bundle or bundle too large");
    static Bundle b;
    if (bundle_read_memory(&b, data, len)) bundle_fatal("invalid or unsupported Tao bundle (expected version %d)", BUNDLE_VERSION);
    if (!b.has_window) bundle_fatal("headless script bundles do not contain a web document");
    int interactive = 0;
    for (int i = 0; i < b.nnode; i++) interactive |= has_binding(&b.node[i]);

    // Render before writing files so unsupported content leaves the destination alone.
    FILE *page = tmpfile();
    if (!page) bundle_fatal("cannot create HTML stream");
    fputs("<!doctype html>\n<html><head><meta charset=\"utf-8\">"
          "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
          "<title>", page);
    html(page, b.scene.title);
    fputs("</title><link rel=\"stylesheet\" href=\"./style.css\"></head><body>", page);
    for (int i = 0; i < b.nrootkids; i++) element(page, &b, b.rootkids[i]);
    if (interactive) fputs("<script type=\"module\" src=\"./app.js\"></script>", page);
    fputs("</body></html>\n", page);
    FILE *sheet = tmpfile();
    if (!sheet) bundle_fatal("cannot create CSS stream");
    css(sheet, &b);
    if (ferror(page) || ferror(sheet)) bundle_fatal("cannot render document");
    directory(dir);
    write_stream(dir, "index.html", page);
    write_stream(dir, "style.css", sheet);
    if (interactive) {
        file = output(dir, "app.js");
        script(file, &b);
        finish(file);
        file = output(dir, "runtime.js");
        if (fwrite(tao_web_runtime, 1, tao_web_runtime_len, file) != tao_web_runtime_len)
            bundle_fatal("cannot write browser runtime");
        finish(file);
    }
    printf("%s -> %s/index.html (%s)\n", input, dir, interactive ? "interactive" : "static");
    return 0;
}
