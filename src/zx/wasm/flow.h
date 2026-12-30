#ifndef ZIRAN_ZX_WASM_FLOW_H
#define ZIRAN_ZX_WASM_FLOW_H
/* Jumps as blocks and loops (Norman Ramsey, "Beyond Relooper", 2022). */
#include "instructions.h"

static void tree(Work *w, uint32_t b);

static int is_jump(const Work *w, uint32_t from, uint32_t to) {
  return w->blocks[to].order <= w->blocks[from].order || w->blocks[to].forward > 1;
}

static uint32_t jump_label(Work *w, uint32_t from, uint32_t to) {
  return label(w, w->blocks[to].order <= w->blocks[from].order ? LOOP : AFTER, to);
}

static void go(Work *w, uint32_t from, uint32_t to) {
  if (is_jump(w, from, to)) {
    op1(w, 0x0c, jump_label(w, from, to));
  } else {
    tree(w, to);
  }
}

static void instructions(Work *w, uint32_t b) {
  const ZxFunction *f = w->f;
  Block *block = w->blocks + b;
  memcpy(w->state, w->in + (size_t)b * w->slots, w->slots);
  memset(w->names, 0, f->registers * sizeof *w->names);
  w->memory_valid = block->memory == 2;
  w->line_pending = 0;
  if (f->code_lines) {
    /* Blocks that lead here can have stored different lines. */
    w->line = 0;
  }
  uint32_t pc = block->start;
  for (; pc < block->end; pc++) {
    w->now = pc;
    unsigned code = f->code[pc].op;
    if (code == ZX_OP_JUMP || code == ZX_OP_BRANCH || code == ZX_OP_RETURN) {
      break;
    }
    if (f->code_lines && f->code_lines[pc] && f->code_lines[pc] != w->line) {
      w->line = f->code_lines[pc];
      w->line_pending = 1;
    }
    uint32_t from = w->read_count;
    Result result = effect(w);
    w->read_count = from;
    instruction(w, pc, result);
    follow_names(w, f->code + pc, result);
  }
  const ZxInstruction *last = f->code + block->end - 1;
  if (last->op == ZX_OP_RETURN) {
    if (w->typed) {
      uint32_t type = f->types[f->arity];
      if (type) {
        push(w, last->args[0], form_of(type));
      }
    } else {
      constant(w, last->args[0]);
    }
    op(w, 0x0f);
    return;
  }
  if (last->op == ZX_OP_BRANCH) {
    flush_line(w);
    push_truth(w, last->args[0]);
    uint32_t yes = block->next[0], no = block->next[1];
    if (is_jump(w, b, yes)) {
      op1(w, 0x0d, jump_label(w, b, yes));
      go(w, b, no);
    } else if (is_jump(w, b, no)) {
      op(w, 0x45);
      op1(w, 0x0d, jump_label(w, b, no));
      go(w, b, yes);
    } else {
      op(w, 0x04);
      op(w, EMPTY);
      enter(w, IF, b);
      tree(w, yes);
      op(w, 0x05);
      tree(w, no);
      op(w, 0x0b);
      w->depth--;
      op(w, 0x00);
    }
    return;
  }
  if (last->op == ZX_OP_THROW) {
    return;
  }
  flush_line(w);
  if (block->count) {
    go(w, b, block->next[0]);
  } else {
    call(w, FUNCTION(zx_ir_missing_return), "");
    op(w, 0x00);
  }
}

/* A block, then the blocks it dominates that several paths reach. */
static void within(Work *w, uint32_t b, uint32_t child) {
  while (child != UINT32_MAX && w->blocks[child].forward <= 1) {
    child = w->blocks[child].sibling;
  }
  if (child == UINT32_MAX) {
    instructions(w, b);
    return;
  }
  op(w, 0x02);
  op(w, EMPTY);
  enter(w, AFTER, child);
  within(w, b, w->blocks[child].sibling);
  op(w, 0x0b);
  w->depth--;
  tree(w, child);
}

static void tree(Work *w, uint32_t b) {
  if (w->failed) {
    return;
  }
  if (w->blocks[b].loop) {
    op(w, 0x03);
    op(w, EMPTY);
    enter(w, LOOP, b);
    within(w, b, w->blocks[b].child);
    op(w, 0x0b);
    w->depth--;
    op(w, 0x00);
  } else {
    within(w, b, w->blocks[b].child);
  }
}

/* Where the base and limit of C memory are still those loaded at entry. */
static void memory_flow(Work *w) {
  const ZxFunction *f = w->f;
  w->memory = 0;
  for (uint32_t i = 0; i < w->order_count; i++) {
    w->blocks[w->orders[i]].memory = 2;
  }
  for (int changed = 1; changed;) {
    changed = 0;
    for (uint32_t i = 0; i < w->order_count; i++) {
      Block *block = w->blocks + w->orders[i];
      int valid = block->memory == 2;
      for (uint32_t pc = block->start; pc < block->end; pc++) {
        const ZxInstruction *op_ = f->code + pc;
        switch (op_->op) {
        case ZX_OP_TYPED_LOAD:
        case ZX_OP_TYPED_STORE:
          if (op_->args[op_->op == ZX_OP_TYPED_LOAD] !=
              (op_->op == ZX_OP_TYPED_LOAD ? (uint32_t)ZX_LOAD_VALUE
                                           : (uint32_t)ZX_STORE_VALUE)) {
            w->memory = 1;
            valid = 1;
          } else {
            valid = 0;
          }
          break;
        case ZX_OP_LINE:
        case ZX_OP_JUMP:
        case ZX_OP_CLEAR:
        case ZX_OP_NUMBER:
        case ZX_OP_BOOLEAN:
        case ZX_OP_STRING:
        case ZX_OP_NULL:
        case ZX_OP_UNDEFINED:
        case ZX_OP_TYPED_CONST:
        case ZX_OP_MOVE:
        case ZX_OP_I32:
        case ZX_OP_TYPED:
        case ZX_OP_TYPED_COMPARE:
        case ZX_OP_TYPED_CONVERT:
        case ZX_OP_GLOBAL_GET:
        case ZX_OP_GLOBAL_SET:
          break;
        case ZX_OP_BRANCH:
        case ZX_OP_RETURN:
        case ZX_OP_ARITH:
        case ZX_OP_UNARY:
        case ZX_OP_TYPED_SELECT:
          valid = valid && w->typed;
          break;
        default:
          valid = 0;
        }
      }
      if (!valid) {
        for (uint32_t k = 0; k < block->count; k++) {
          if (w->blocks[block->next[k]].memory == 2) {
            w->blocks[block->next[k]].memory = 1;
            changed = 1;
          }
        }
      }
    }
  }
}

#endif
