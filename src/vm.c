#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bundle_internal.h"

static char *sreg_get(Bundle *b, int reg) {
    if (!b->sreg[reg]) {
        b->sreg[reg] = strdup("");
        if (!b->sreg[reg]) bundle_fatal("out of memory");
    }
    return b->sreg[reg];
}

static void sreg_set(Bundle *b, int reg, const char *s) {
    char *copy = strdup(s ? s : "");
    if (!copy) bundle_fatal("out of memory");
    free(b->sreg[reg]);
    b->sreg[reg] = copy;
}

static void sreg_cat(Bundle *b, int dst, const char *s) {
    char *old = sreg_get(b, dst);
    size_t a = strlen(old);
    size_t n = strlen(s ? s : "");
    char *cat = malloc(a + n + 1);
    if (!cat) bundle_fatal("out of memory");
    memcpy(cat, old, a);
    memcpy(cat + a, s ? s : "", n + 1);
    free(b->sreg[dst]);
    b->sreg[dst] = cat;
}

static void sreg_num(Bundle *b, int reg, int v) {
    char tmp[16];
    snprintf(tmp, sizeof tmp, "%d", v);
    sreg_cat(b, reg, tmp);
}
static int exec_code(Bundle *b, const unsigned char *code, int len, int arg,
                     const int *frame, int nframe, int foreign) {
    int stack[32];
    int framebuf[16];
    int localsbuf[16];
    char *slocals[16];
    int sp = 0;
    int pc = 0;

    for (int i = 0; i < 16; i++)
        framebuf[i] = frame && i < nframe ? frame[i] : 0;
    for (int i = 0; i < 16; i++)
        slocals[i] = NULL;
    for (int i = 0; i < 16; i++)
        localsbuf[i] = 0;

    while (pc < len) {
        int op = code[pc++];
        if (op == OP_PUSH) {
            int v;
            if (pc + 4 > len) bundle_fatal("truncated PUSH");
            v = code[pc] | (code[pc + 1] << 8) |
                (code[pc + 2] << 16) | (code[pc + 3] << 24);
            pc += 4;
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = v;
        } else if (op == OP_LOAD) {
            int slot;
            if (pc + 2 > len) bundle_fatal("truncated LOAD");
            slot = code[pc] | (code[pc + 1] << 8);
            pc += 2;
            if (slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = b->state[slot];
        } else if (op == OP_ADD || op == OP_SUB || op == OP_MUL ||
                   op == OP_DIV || op == OP_MOD) {
            int right, left;
            if (sp < 2) bundle_fatal("handler stack underflow");
            right = stack[--sp];
            left = stack[--sp];
            if ((op == OP_DIV || op == OP_MOD) && right == 0)
                bundle_fatal("division by zero");
            if (op == OP_ADD) stack[sp++] = left + right;
            else if (op == OP_SUB) stack[sp++] = left - right;
            else if (op == OP_MUL) stack[sp++] = left * right;
            else if (op == OP_DIV) stack[sp++] = left / right;
            else stack[sp++] = left % right;
        } else if (op >= OP_LT && op <= OP_NE) {
            int right, left, r;
            if (sp < 2) bundle_fatal("handler stack underflow");
            right = stack[--sp];
            left = stack[--sp];
            if (op == OP_LT) r = left < right;
            else if (op == OP_LE) r = left <= right;
            else if (op == OP_GT) r = left > right;
            else if (op == OP_GE) r = left >= right;
            else if (op == OP_EQ) r = left == right;
            else r = left != right;
            stack[sp++] = r;
        } else if (op == OP_NOT || op == OP_NEG) {
            int v;
            if (sp < 1) bundle_fatal("handler stack underflow");
            v = stack[--sp];
            stack[sp++] = op == OP_NOT ? !v : -v;
        } else if (op == OP_TODAY) {
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = (int)(time(NULL) / 86400);
        } else if (op == OP_ARG) {
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = arg;
        } else if (op == OP_ARGX) {
            int idx;
            if (pc >= len) bundle_fatal("truncated ARGX");
            idx = code[pc++];
            if (idx >= nframe) bundle_fatal("bad argument index");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = framebuf[idx];
        } else if (op == OP_CALLX) {
            int idx, argc, result;
            int args[4];
            const ModuleImport *import;
            const Module *library;
            const ModuleExport *export;
            ModuleImage *image;
            if (pc + 2 > len) bundle_fatal("truncated CALLX");
            idx = code[pc++];
            argc = code[pc++];
            if (argc > 4) bundle_fatal("too many module arguments");
            if (sp < argc) bundle_fatal("handler stack underflow");
            if (!b->graph) bundle_fatal("module call without a module graph");
            if (idx < 0 || (size_t)idx >= b->module.import_count)
                bundle_fatal("bad module import reference");
            import = &b->module.imports[idx];
            image = module_graph_load(b->graph, import->id, import->app);
            if (!image) bundle_fatal("%s", module_graph_error(b->graph));
            library = module_image_module(image);
            export = module_export(library, import->name);
            if (!export) bundle_fatal("module export is missing: %s", import->name);
            if (export->arity != argc)
                bundle_fatal("module call arity mismatch: %s", import->name);
            for (int i = argc - 1; i >= 0; i--) args[i] = stack[--sp];
            const char **saved_lit = b->strlit;
            int saved_n = b->nstrlit;
            int saved_sret = b->last_sret;
            b->strlit = library->strlit;
            b->nstrlit = library->nstrlit;
            b->last_sret = -1;
            result = exec_code(b, export->code, (int)export->length, 0, args, argc, 1);
            b->strlit = saved_lit;
            b->nstrlit = saved_n;
            b->last_sret = saved_sret;

            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = result;
        } else if (op == OP_CALLXS) {
            int idx, argc, dest;
            int args[4];
            const ModuleImport *import;
            const Module *library;
            const ModuleExport *export;
            ModuleImage *image;
            const char *text;
            const char **saved_lit;
            int saved_n, saved_sret;
            if (pc + 4 > len) bundle_fatal("truncated CALLXS");
            idx = code[pc++]; argc = code[pc++];
            dest = code[pc] | (code[pc + 1] << 8); pc += 2;
            if (argc > 4) bundle_fatal("too many module arguments");
            if (dest >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            if (sp < argc) bundle_fatal("handler stack underflow");
            if (!b->graph) bundle_fatal("module call without a module graph");
            if (idx < 0 || (size_t)idx >= b->module.import_count)
                bundle_fatal("bad module import reference");
            import = &b->module.imports[idx];
            image = module_graph_load(b->graph, import->id, import->app);
            if (!image) bundle_fatal("%s", module_graph_error(b->graph));
            library = module_image_module(image);
            export = module_export(library, import->name);
            if (!export) bundle_fatal("module export is missing: %s", import->name);
            if (export->arity != argc)
                bundle_fatal("module call arity mismatch: %s", import->name);
            for (int i = argc - 1; i >= 0; i--) args[i] = stack[--sp];
            saved_lit = b->strlit;
            saved_n = b->nstrlit;
            saved_sret = b->last_sret;
            b->strlit = library->strlit;
            b->nstrlit = library->nstrlit;
            b->last_sret = -1;
            int rres = exec_code(b, export->code, (int)export->length, 0,
                                 args, argc, 1);
            b->strlit = saved_lit;
            b->nstrlit = saved_n;
            if (b->last_sret < 0 && export->public == 1) {
                /* Int-returning export used in a string context: render it. */
                char buf[32];
                snprintf(buf, sizeof buf, "%d", rres);
                free(b->state_text[dest]);
                b->state_text[dest] = strdup(buf);
            } else {
                if (b->last_sret < 0)
                    bundle_fatal("module export returned no string: %s",
                                 import->name);
                text = b->sreg[b->last_sret];
                free(b->state_text[dest]);
                b->state_text[dest] = strdup(text ? text : "");
            }
            if (!b->state_text[dest]) bundle_fatal("out of memory");
            b->state_dirty = 1;
            b->last_sret = saved_sret;
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = dest;
        } else if (op == OP_SRET) {
            int reg;
            if (pc + 1 > len) bundle_fatal("truncated SRET");
            reg = code[pc++];
            if (reg >= BUNDLE_SREGS) bundle_fatal("bad string register");
            b->last_sret = reg;
        } else if (op == OP_SARGX) {
            int reg, idx;
            const char *s;
            if (pc + 2 > len) bundle_fatal("truncated SARGX");
            reg = code[pc++];
            idx = code[pc++];
            if (reg >= BUNDLE_SREGS || idx >= 16) bundle_fatal("bad string register");
            s = b->state_text[framebuf[idx]];
            sreg_set(b, reg, s ? s : "");
        } else if (op == OP_SLLOAD) {
            int reg, idx;
            if (pc + 2 > len) bundle_fatal("truncated SLLOAD");
            reg = code[pc++];
            idx = code[pc++];
            if (reg >= BUNDLE_SREGS || idx >= 16) bundle_fatal("bad string register");
            sreg_set(b, reg, slocals[idx] ? slocals[idx] : "");
        } else if (op == OP_SLSTORE) {
            int reg, idx;
            char *scopy;
            if (pc + 2 > len) bundle_fatal("truncated SLSTORE");
            reg = code[pc++];
            idx = code[pc++];
            if (reg >= BUNDLE_SREGS || idx >= 16) bundle_fatal("bad string register");
            scopy = strdup(sreg_get(b, reg));
            if (!scopy) bundle_fatal("out of memory");
            free(slocals[idx]);
            slocals[idx] = scopy;
        } else if (op == OP_LOADX) {

            int idx, base;
            if (sp < 2) bundle_fatal("handler stack underflow");
            idx = stack[--sp];
            base = stack[--sp];
            if (base < 0 || idx < 0 || base + idx >= BUNDLE_MAX_STATE)
                bundle_fatal("bad state index");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = b->state[base + idx];
        } else if (op == OP_STOREX) {
            int v, idx, base;
            if (sp < 3) bundle_fatal("handler stack underflow");
            v = stack[--sp];
            idx = stack[--sp];
            base = stack[--sp];
            if (base < 0 || idx < 0 || base + idx >= BUNDLE_MAX_STATE)
                bundle_fatal("bad state index");
            b->state[base + idx] = v;
            b->state_dirty = 1;
        } else if (op == OP_LAND || op == OP_LOR) {
            int right, left;
            if (sp < 2) bundle_fatal("handler stack underflow");
            right = stack[--sp];
            left = stack[--sp];
            stack[sp++] = op == OP_LAND ? (left && right) : (left || right);
        } else if (op == OP_JMP || op == OP_JZ) {
            int target;
            if (pc + 2 > len) bundle_fatal("truncated jump");
            target = code[pc] | (code[pc + 1] << 8);
            pc += 2;
            if (target < 0 || target > len) bundle_fatal("bad jump target");
            if (op == OP_JZ) {
                if (sp < 1) bundle_fatal("handler stack underflow");
                if (stack[--sp] == 0) pc = target;
            } else {
                pc = target;
            }
        } else if (op == OP_STORE) {
            int slot;
            if (pc + 2 > len) bundle_fatal("truncated STORE");
            slot = code[pc] | (code[pc + 1] << 8);
            pc += 2;
            if (slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            if (sp < 1) bundle_fatal("handler stack underflow");
            b->state[slot] = stack[--sp];
            b->state_dirty = 1;
        } else if (op == OP_LLOAD) {
            int idx;
            if (pc >= len) bundle_fatal("truncated LLOAD");
            idx = code[pc++];
            if (idx >= 16) bundle_fatal("bad local index");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = localsbuf[idx];
        } else if (op == OP_LSTORE) {
            int idx;
            if (pc >= len) bundle_fatal("truncated LSTORE");
            idx = code[pc++];
            if (idx >= 16) bundle_fatal("bad local index");
            if (sp < 1) bundle_fatal("handler stack underflow");
            localsbuf[idx] = stack[--sp];
        } else if (op == OP_INC) {
            int slot;
            if (pc + 2 > len) bundle_fatal("truncated INC");
            slot = code[pc] | (code[pc + 1] << 8);
            pc += 2;
            if (slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            b->state[slot]++;
            b->state_dirty = 1;
        } else if (op == OP_PRINT) {
            unsigned plen, ns, si = 0;
            unsigned char text[512];
            if (pc + 3 > len) bundle_fatal("truncated PRINT");
            plen = (unsigned)(code[pc] | (code[pc + 1] << 8));
            pc += 2;
            if (plen > sizeof text || pc + plen + 1 > (size_t)len)
                bundle_fatal("bad PRINT");
            memcpy(text, code + pc, plen);
            pc += plen;
            ns = code[pc++];
            if (pc + ns > (size_t)len) bundle_fatal("truncated PRINT slots");
            for (unsigned i = 0; i < plen; i++) {
                if (i + 1 < plen && text[i] == '%' && text[i + 1] == 'd') {
                    int slot;
                    if (si >= ns) bundle_fatal("PRINT slot missing");
                    slot = code[pc + si++];
                    if (slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
                    printf("%d", b->state[slot]);
                    i++;
                } else {
                    putchar(text[i]);
                }
            }
            pc += ns;
            putchar('\n');
        } else if (op == OP_ITER) {
            if (foreign) bundle_fatal("module code cannot iterate");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = b->iter < 0 ? 0 : b->iter;
        } else if (op == OP_SSET) {
            int reg, idx;
            if (pc + 3 > len) bundle_fatal("truncated SSET");
            reg = code[pc++]; idx = code[pc] | (code[pc + 1] << 8); pc += 2;
            if (reg >= BUNDLE_SREGS || idx >= b->nstrlit) bundle_fatal("bad string literal");
            sreg_set(b, reg, b->strlit[idx]);
        } else if (op == OP_SLOAD) {
            if (foreign) bundle_fatal("module code cannot read state");
            int reg, slot;
            if (pc + 3 > len) bundle_fatal("truncated SLOAD");
            reg = code[pc++]; slot = code[pc] | (code[pc + 1] << 8); pc += 2;
            if (reg >= BUNDLE_SREGS || slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            sreg_set(b, reg, b->state_text[slot] ? b->state_text[slot] : "");
        } else if (op == OP_SSTORE) {
            if (foreign) bundle_fatal("module code cannot write state");
            int reg, slot;
            if (pc + 3 > len) bundle_fatal("truncated SSTORE");
            reg = code[pc++]; slot = code[pc] | (code[pc + 1] << 8); pc += 2;
            if (reg >= BUNDLE_SREGS || slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            {
                char *copy = strdup(sreg_get(b, reg));
                if (!copy) bundle_fatal("out of memory");
                free(b->state_text[slot]);
                b->state_text[slot] = copy;
                b->state_dirty = 1;
            }
        } else if (op == OP_SCAT) {
            int dst, src;
            if (pc + 2 > len) bundle_fatal("truncated SCAT");
            dst = code[pc++]; src = code[pc++];
            if (dst >= BUNDLE_SREGS || src >= BUNDLE_SREGS) bundle_fatal("bad string register");
            sreg_cat(b, dst, sreg_get(b, src));
        } else if (op == OP_SNUM) {
            int reg, v;
            if (pc >= len) bundle_fatal("truncated SNUM");
            reg = code[pc++];
            if (reg >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (sp < 1) bundle_fatal("handler stack underflow");
            v = stack[--sp];
            sreg_num(b, reg, v);
        } else if (op == OP_SLEN) {
            int reg;
            if (pc >= len) bundle_fatal("truncated SLEN");
            reg = code[pc++];
            if (reg >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = (int)strlen(sreg_get(b, reg));
        } else if (op == OP_SCHAR) {
            int reg, pos;
            const char *s;
            if (pc >= len) bundle_fatal("truncated SCHAR");
            reg = code[pc++];
            if (reg >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (sp < 1) bundle_fatal("handler stack underflow");
            pos = stack[--sp];
            s = sreg_get(b, reg);
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = (pos >= 0 && pos < (int)strlen(s)) ? (unsigned char)s[pos] : 0;
        } else if (op == OP_SSLICE) {
            int dst, src, start, take;
            const char *s;
            if (pc + 2 > len) bundle_fatal("truncated SSLICE");
            dst = code[pc++]; src = code[pc++];
            if (dst >= BUNDLE_SREGS || src >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (sp < 2) bundle_fatal("handler stack underflow");
            take = stack[--sp]; start = stack[--sp];
            s = sreg_get(b, src);
            if (start < 0) start = 0;
            if (take < 0) take = 0;
            if (start > (int)strlen(s)) start = (int)strlen(s);
            if (start + take > (int)strlen(s)) take = (int)strlen(s) - start;
            {
                char *part = malloc((size_t)take + 1);
                if (!part) bundle_fatal("out of memory");
                memcpy(part, s + start, (size_t)take);
                part[take] = 0;
                sreg_set(b, dst, part);
                free(part);
            }
        } else if (op == OP_SFIND || op == OP_SRFIND) {
            int reg, ch, at = -1;
            const char *s;
            if (pc >= len) bundle_fatal("truncated SFIND");
            reg = code[pc++];
            if (reg >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (op == OP_SFIND) {
                int from;
                if (sp < 2) bundle_fatal("handler stack underflow");
                ch = stack[--sp]; from = stack[--sp];
                s = sreg_get(b, reg);
                if (from < 0) from = 0;
                for (int i = from; s[i]; i++)
                    if ((unsigned char)s[i] == ch) { at = i; break; }
            } else {
                if (sp < 1) bundle_fatal("handler stack underflow");
                ch = stack[--sp];
                s = sreg_get(b, reg);
                for (int i = (int)strlen(s) - 1; i >= 0; i--)
                    if ((unsigned char)s[i] == ch) { at = i; break; }
            }
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = at;
        } else if (op == OP_SCMP) {
            int ra, rb;
            if (pc + 2 > len) bundle_fatal("truncated SCMP");
            ra = code[pc++]; rb = code[pc++];
            if (ra >= BUNDLE_SREGS || rb >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = strcmp(sreg_get(b, ra), sreg_get(b, rb));
        } else if (op == OP_SLOADX) {
            if (foreign) bundle_fatal("module code cannot read state");
            int reg, base, idx, slot;
            if (pc + 3 > len) bundle_fatal("truncated SLOADX");
            reg = code[pc++]; base = code[pc] | (code[pc + 1] << 8); pc += 2;
            if (reg >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (sp < 1) bundle_fatal("handler stack underflow");
            idx = stack[--sp];
            slot = base + idx;
            if (base < 0 || idx < 0 || slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state index");
            sreg_set(b, reg, b->state_text[slot] ? b->state_text[slot] : "");
        } else if (op == OP_SSTOREX) {
            if (foreign) bundle_fatal("module code cannot write state");
            int reg, base, idx, slot;
            if (pc + 3 > len) bundle_fatal("truncated SSTOREX");
            reg = code[pc++]; base = code[pc] | (code[pc + 1] << 8); pc += 2;
            if (reg >= BUNDLE_SREGS) bundle_fatal("bad string register");
            if (sp < 1) bundle_fatal("handler stack underflow");
            idx = stack[--sp];
            slot = base + idx;
            if (base < 0 || idx < 0 || slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state index");
            {
                char *copy = strdup(sreg_get(b, reg));
                if (!copy) bundle_fatal("out of memory");
                free(b->state_text[slot]);
                b->state_text[slot] = copy;
                b->state_dirty = 1;
            }
        } else if (op == OP_END) {
            for (int i = 0; i < 16; i++) free(slocals[i]);
            return sp ? stack[sp - 1] : 0;
        } else {
            bundle_fatal("bad handler opcode 0x%02x", op);
        }
    }
    bundle_fatal("handler missing END");
    for (int i = 0; i < 16; i++) free(slocals[i]);
    return 0;
}

int bundle_eval(Bundle *b, const unsigned char *code, int len) {
    return exec_code(b, code, len, 0, NULL, 0, 0);
}

void bundle_run_handler(Bundle *b, int event, int arg) {
    Handler *h = NULL;

    for (int i = 0; i < b->nhandlers; i++)
        if (b->handlers[i].event == event) h = &b->handlers[i];
    if (!h) return;
    exec_code(b, h->code, h->len, arg, NULL, 0, 0);
}
