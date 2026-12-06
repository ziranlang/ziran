#include <stdio.h>
#include <string.h>
#include <time.h>

#include "bundle_internal.h"

static int exec_code(Bundle *b, const unsigned char *code, int len, int arg,
                     const int *frame, int nframe) {
    int stack[32];
    int framebuf[16];
    int sp = 0;
    int pc = 0;

    for (int i = 0; i < 16; i++)
        framebuf[i] = frame && i < nframe ? frame[i] : 0;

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
            if (pc >= len) bundle_fatal("truncated LOAD");
            slot = code[pc++];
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
            if (idx < 0 || (size_t)idx >= b->module.import_count ||
                b->module.imports[idx].app == 1)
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
            result = exec_code(b, export->code, (int)export->length, 0, args, argc);
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = result;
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
            if (pc >= len) bundle_fatal("truncated STORE");
            slot = code[pc++];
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
            stack[sp++] = framebuf[idx];
        } else if (op == OP_LSTORE) {
            int idx;
            if (pc >= len) bundle_fatal("truncated LSTORE");
            idx = code[pc++];
            if (idx >= 16) bundle_fatal("bad local index");
            if (sp < 1) bundle_fatal("handler stack underflow");
            framebuf[idx] = stack[--sp];
        } else if (op == OP_INC) {
            int slot;
            if (pc >= len) bundle_fatal("truncated INC");
            slot = code[pc++];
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
        } else if (op == OP_END) {
            return sp ? stack[sp - 1] : 0;
        } else {
            bundle_fatal("bad handler opcode 0x%02x", op);
        }
    }
    bundle_fatal("handler missing END");
    return 0;
}

int bundle_eval(Bundle *b, const unsigned char *code, int len) {
    return exec_code(b, code, len, 0, NULL, 0);
}

void bundle_run_handler(Bundle *b, int event, int arg) {
    Handler *h = NULL;

    for (int i = 0; i < b->nhandlers; i++)
        if (b->handlers[i].event == event) h = &b->handlers[i];
    if (!h) return;
    exec_code(b, h->code, h->len, arg, NULL, 0);
}
