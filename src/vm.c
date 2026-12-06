#include <stdio.h>
#include <string.h>

#include "bundle_internal.h"

void bundle_run_handler(Bundle *b, int event) {
    Handler *h = NULL;
    int stack[32];
    int sp = 0;
    size_t pc = 0;

    for (int i = 0; i < b->nhandlers; i++)
        if (b->handlers[i].event == event) h = &b->handlers[i];
    if (!h) return;

    while (pc < (size_t)h->len) {
        int op = h->code[pc++];
        if (op == OP_PUSH) {
            int v;
            if (pc + 4 > (size_t)h->len) bundle_fatal("truncated PUSH");
            v = h->code[pc] | (h->code[pc + 1] << 8) |
                (h->code[pc + 2] << 16) | (h->code[pc + 3] << 24);
            pc += 4;
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = v;
        } else if (op == OP_LOAD) {
            int slot;
            if (pc >= (size_t)h->len) bundle_fatal("truncated LOAD");
            slot = h->code[pc++];
            if (slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            if (sp >= 32) bundle_fatal("handler stack overflow");
            stack[sp++] = b->state[slot];
        } else if (op == OP_ADD || op == OP_SUB) {
            int right, left;
            if (sp < 2) bundle_fatal("handler stack underflow");
            right = stack[--sp];
            left = stack[--sp];
            stack[sp++] = op == OP_ADD ? left + right : left - right;
        } else if (op == OP_STORE) {
            int slot;
            if (pc >= (size_t)h->len) bundle_fatal("truncated STORE");
            slot = h->code[pc++];
            if (slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            if (sp < 1) bundle_fatal("handler stack underflow");
            b->state[slot] = stack[--sp];
        } else if (op == OP_INC) {
            int slot;
            if (pc >= (size_t)h->len) bundle_fatal("truncated INC");
            slot = h->code[pc++];
            if (slot >= BUNDLE_MAX_STATE) bundle_fatal("bad state slot");
            b->state[slot]++;
        } else if (op == OP_PRINT) {
            unsigned len, ns, si = 0;
            unsigned char text[512];
            if (pc + 3 > (size_t)h->len) bundle_fatal("truncated PRINT");
            len = h->code[pc] | (h->code[pc + 1] << 8);
            pc += 2;
            if (len > sizeof text || pc + len + 1 > (size_t)h->len)
                bundle_fatal("bad PRINT");
            memcpy(text, h->code + pc, len);
            pc += len;
            ns = h->code[pc++];
            if (pc + ns > (size_t)h->len) bundle_fatal("truncated PRINT slots");
            for (unsigned i = 0; i < len; i++) {
                if (i + 1 < len && text[i] == '%' && text[i + 1] == 'd') {
                    int slot;
                    if (si >= ns) bundle_fatal("PRINT slot missing");
                    slot = h->code[pc + si++];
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
            return;
        } else {
            bundle_fatal("bad handler opcode 0x%02x", op);
        }
    }
    bundle_fatal("handler missing END");
}
