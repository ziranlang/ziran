#ifndef ZIRAN_COMPILER_WORD_FLOW_H
#define ZIRAN_COMPILER_WORD_FLOW_H

/* A normalization following an exact Number sum or difference may consume
 * the low word directly. The intermediate must have no other observer. */
static int normalized_sum(const Lower *l, uint32_t pc) {
  const ZxInstruction *op = &l->fn->code[pc];
  uint32_t r = op->args[0];
  if (pc + 2 >= l->fn->length || l->blocks[pc + 1] != NONE ||
      l->blocks[pc + 2] != NONE || l->named[r] || l->reads[pc] != 1 || l->flow[r] ||
      l->spill[r] != NONE || op[1].op != ZX_OP_NUMBER || op[2].op != ZX_OP_BINARY) {
    return 0;
  }
  const uint32_t *n = op[1].args, *shift = op[2].args;
  return n[0] != r && !l->named[n[0]] && !n[1] && !n[2] && shift[1] == 17 &&
         shift[2] == r && shift[3] == n[0];
}

static int word_input(const Lower *l, uint32_t block, uint32_t reg) {
  return l->word_inputs && word_bit(l->word_inputs + block * l->width, reg);
}

static int word_definition(const Lower *l, uint32_t pc, const uint32_t *known) {
  const ZxInstruction *op = &l->fn->code[pc];
  const uint32_t *a = op->args;
  switch (op->op) {
  case ZX_OP_NUMBER: {
    uint64_t bits = (uint64_t)a[2] << 32 | a[1];
    double value;
    memcpy(&value, &bits, sizeof value);
    return !signbit(value) && value <= UINT32_MAX && value == (uint32_t)value;
  }
  case ZX_OP_MOVE:
    return word_bit(known, a[1]);
  case ZX_OP_BINARY:
    return (a[1] == 17 || (a[1] <= 1 && normalized_sum(l, pc))) &&
           word_bit(known, a[2]) && word_bit(known, a[3]);
  case ZX_OP_I32:
    return a[1] != V3_COMPARE && !(a[1] == V3_CONVERT && a[2] <= 4);
  default:
    return 0;
  }
}

/* Intersect proofs from every reachable predecessor, including loop backedges.
 * Track the unsigned Number range separately from the stronger i32 proof.
 * A successful >>> always yields an unsigned Number. With dynamic inputs
 * the reader has no raw bits for an i32 edge, but a subsequent >>> 0 is
 * redundant. The range survives copies and spills of any live length.
 * A decoded module can reuse one register for unrelated block parameters, so
 * give its proven words explicit edges even over long live ranges. */
static void word_flow(Lower *l, uint32_t count, const uint32_t *end) {
  const ZxFunction *f = l->fn;
  int words = 0, decoded = 0;
  for (uint32_t i = 0; i < f->length; ++i) {
    const ZxInstruction *op = &f->code[i];
    words |= op->op == ZX_OP_BINARY && op->args[1] >= 12 && op->args[1] <= 17;
    decoded |= op->op == ZX_OP_I32;
  }
  if ((!words && !decoded) || count < 2) {
    return;
  }
  size_t width = l->width;
  l->word_inputs = slots((count + 1) * width);
  l->unsigned_inputs = slots((count + 1) * width);
  uint32_t *exact = slots(width);
  uint32_t *known = slots(width);
  uint32_t *wanted = slots(width);
  for (uint32_t i = 0; i < f->length; ++i) {
    if (!l->blocks[i]) {
      continue;
    }
    const ZxInstruction *op = &f->code[i];
    const uint32_t *a = op->args;
    if (op->op == ZX_OP_BINARY &&
        ((a[1] >= 12 && a[1] <= 17) || (a[1] <= 1 && normalized_sum(l, i)))) {
      for (int k = 2; k <= 3; ++k) {
        wanted[a[k] / 32] |= 1u << (a[k] % 32);
      }
    }
  }
  /* Avoid threading unrelated live constants through large functions. */
  for (uint32_t r = 0; r < f->registers; ++r) {
    if (l->named[r]) {
      continue;
    }
    if (!decoded) {
      if (!word_bit(wanted, r)) {
        continue;
      }
      if (!l->flow[r]) {
        uint32_t live = 0;
        for (uint32_t b = 1; b <= count; ++b) {
          live += word_bit(l->live + b * width, r);
        }
        if (live > 16) {
          continue;
        }
      }
    }
    known[r / 32] |= 1u << (r % 32);
  }
  for (uint32_t b = 2; b <= count; ++b) {
    for (size_t w = 0; w < width; ++w) {
      size_t at = b * width + w;
      l->word_inputs[at] = l->live[at] & known[w];
      l->unsigned_inputs[at] = l->live[at];
    }
  }
  free(wanted);
  int changed;
  do {
    changed = 0;
    uint32_t block = 0;
    for (uint32_t i = 0; i < f->length; ++i) {
      if (!l->blocks[i]) {
        continue;
      }
      if (l->blocks[i] != NONE) {
        block = l->blocks[i];
        memcpy(known, l->word_inputs + block * width, width * sizeof *known);
        memcpy(exact, l->unsigned_inputs + block * width, width * sizeof *exact);
      }
      const ZxInstruction *op = &f->code[i];
      const uint32_t *a = op->args;
      uint32_t code = op->op;
      if (code == ZX_OP_CLEAR) {
        for (uint32_t r = a[0]; r < a[0] + a[1]; ++r) {
          known[r / 32] &= ~(1u << (r % 32));
          exact[r / 32] &= ~(1u << (r % 32));
        }
      } else if (!ends_block(code) && !zx03_setter(code) && code != ZX_OP_LINE &&
                 code != ZX_OP_LOCAL_SET && code != ZX_OP_LOCAL_NEW &&
                 code != ZX_OP_CAPTURE_SET && code != ZX_OP_GLOBAL_SET &&
                 code != ZX_OP_LUA_DEBUG_INFO && code != ZX_OP_LUA_DEBUG_SCOPE) {
        uint32_t r = a[0];
        uint32_t mask = 1u << (r % 32);
        int raw = !l->named[r] && word_definition(l, i, known);
        int normalized = (code == ZX_OP_BINARY && a[1] == 17) ||
                         (code == ZX_OP_MOVE && word_bit(exact, a[1]));
        known[r / 32] = (known[r / 32] & ~mask) | (raw ? mask : 0);
        exact[r / 32] =
            (exact[r / 32] & ~mask) | (raw || (normalized && !l->named[r]) ? mask : 0);
      }
      if (i != end[block]) {
        continue;
      }
      uint32_t targets[2] = {0};
      if (code == ZX_OP_JUMP) {
        targets[0] = l->blocks[a[0]];
      } else if (code == ZX_OP_BRANCH) {
        targets[0] = l->blocks[a[1]];
        targets[1] = l->blocks[i + 1];
      } else if (!ends_block(code)) {
        targets[0] = l->blocks[i + 1];
      }
      for (unsigned k = 0; k < 2 && targets[k]; ++k) {
        uint32_t *in = l->word_inputs + targets[k] * width;
        uint32_t *ranges = l->unsigned_inputs + targets[k] * width;
        for (size_t w = 0; w < width; ++w) {
          changed |= !!(in[w] & ~known[w]);
          in[w] &= known[w];
          changed |= !!(ranges[w] & ~exact[w]);
          ranges[w] &= exact[w];
        }
      }
    }
  } while (changed);
  free(exact);
  free(known);
  for (uint32_t r = 0; r < f->registers; ++r) {
    if (l->flow[r] || l->named[r] || l->spill[r] == NONE) {
      continue;
    }
    for (uint32_t b = 2; b <= count; ++b) {
      if (word_input(l, b, r)) {
        l->flow[r] = FLOW_ARGUMENT;
        l->spill[r] = NONE;
        break;
      }
    }
  }
  l->edge_words = slots(f->registers);
}
#endif
