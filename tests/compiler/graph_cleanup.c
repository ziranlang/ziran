/* Exercise the actual shared final pass, including shapes frontends rarely
 * emit. Link with function sections so unrelated encoder dependencies drop. */
#include "../../src/compiler/codegen/zx01.c"
#include <assert.h>
#include <stdio.h>

static Graph graph(const uint32_t *words, size_t n) {
  Graph g = {0};
  memcpy(reserve(&g, n), words, n * sizeof *words);
  return g;
}

#define H(op, type, n) ((op) | ((type) << 8) | ((uint32_t)(n) << 16))
#define CHECK(input, expected)                                                         \
  do {                                                                                 \
    Graph g = graph(input, sizeof(input) / sizeof *(input));                           \
    clean_without_lines(&g);                                                           \
    assert(g.size == sizeof(expected) / sizeof *(expected));                           \
    assert(!memcmp(g.words, expected, sizeof(expected)));                              \
    clean_without_lines(&g);                                                           \
    assert(g.size == sizeof(expected) / sizeof *(expected));                           \
    assert(!memcmp(g.words, expected, sizeof(expected)));                              \
    free(g.words);                                                                     \
  } while (0)

/* Measure the same pass on inspector-reconstructed production graphs, without
 * compiling an alternate implementation or changing the saved applications. */
static uint32_t composition(const Graph *g, uint64_t totals[7]) {
  const uint32_t *p = g->words;
  uint32_t blocks = *p++, next = 0;
  totals[0] += blocks;
  for (uint32_t b = 0; b < blocks; b++) {
    uint32_t params = *p++;
    totals[1] += params;
    const uint32_t *types = p;
    p += params;
    next += params;
    uint32_t ops = *p++;
    size_t prefix = zx01_encode_block(NULL, 0, types, params, ops);
    assert(prefix);
    totals[3] += prefix;
    size_t bytes = 0;
    totals[2] += ops;
    for (uint32_t j = 0; j < ops; j++) {
      uint32_t h = *p++, n = h >> 16, op = h & 255, type = (h >> 8) & 255;
      if (n == UINT16_MAX) {
        n = *p++;
      }
      size_t span = zx01_encode_instruction(NULL, 0, op, type, p, n, next);
      assert(span);
      bytes += span;
      if (op == ZX01_JUMP || op == ZX01_BRANCH || op == ZX01_SCOPE_EXIT ||
          op == ZX01_RETURN || op == ZX01_THROW) {
        uint32_t largest = 0;
        for (uint32_t k = 0; k < n; k++) {
          if (p[k] > largest) {
            largest = p[k];
          }
        }
        totals[4] += n * (largest <= 255 ? 1 : largest <= 65535 ? 2 : 4);
      }
      next += type != ZX01_VOID;
      p += n;
    }
    totals[5] += bytes;
    totals[6] += (0u - prefix - bytes) & 3u;
  }
  assert(p == g->words + g->size);
  return next;
}

static void clean_without_lines(Graph *g) {
  Graph lines = {0};
  Linkage link = {0};
  memset(reserve(&link.control, 512), 0xff, 512 * sizeof(uint32_t));
  memset(reserve(&link.scratch, 512), 0xff, 512 * sizeof(uint32_t));
  uint64_t totals[7] = {0};
  clean_body(g, &lines, &link, composition(g, totals));
  free(link.control.words);
  free(link.scratch.words);
  free(lines.words);
}

/* Exhaust all five-instruction control-flow shapes with no falloff. Use
 * repeated set union as an independent oracle for reachability and splits. */
static void check_leaders(void) {
  enum { N = 5, choices = 2 * N + 4 };

  ZxInstruction code[N];
  ZxFunction f = {.code = code, .length = N};
  uint32_t args[N][2];
  for (unsigned shape = 0; shape < (N + 2) * choices * choices * choices * choices;
       shape++) {
    unsigned edges[N], splits = 0, digits = shape;
    for (unsigned i = 0; i < N; i++) {
      unsigned kind = digits % choices;
      digits /= choices;
      unsigned target = kind % N;
      args[i][0] = args[i][1] = target;
      unsigned op = kind < N        ? ZX_OP_JUMP
                    : kind == N     ? ZX_OP_RETURN
                    : kind == N + 1 ? ZX_OP_THROW
                    : kind == N + 2 ? ZX_OP_MOVE
                    : kind == N + 3 ? ZX_OP_CLEAR
                                    : ZX_OP_BRANCH;
      code[i] = (ZxInstruction){.op = op, .args = args[i]};
      edges[i] = op == ZX_OP_JUMP || op == ZX_OP_BRANCH ? 1u << target : 0;
      if (op == ZX_OP_MOVE || op == ZX_OP_CLEAR || op == ZX_OP_BRANCH) {
        edges[i] |= 1u << (i + 1);
      }
      if (op != ZX_OP_MOVE) {
        splits |= 1u << i;
      }
    }
    unsigned reached = 1, leaders = 1;
    for (unsigned round = 0; round < N; round++) {
      for (unsigned i = 0; i < N; i++) {
        if (reached & (1u << i)) {
          reached |= edges[i];
          if (splits & (1u << i)) {
            leaders |= edges[i];
          }
        }
      }
    }
    uint32_t marks[N] = {0}, count = mark_blocks(&f, marks), expected = 0;
    for (unsigned i = 0; i < N; i++) {
      unsigned bit = 1u << i;
      expected += !!(leaders & bit);
      assert(marks[i] == (leaders & bit ? 1u : reached & bit ? NONE : 0u));
    }
    assert(count == expected);
  }
}

/* Dropping one constant slides the extended call across its own arguments.
 * Check both the function index and every renumbered SSA operand. */
static void check_wide_compaction(void) {
  const uint32_t prefix[] = {1,          0,
                             4,          H(ZX01_CONST, ZX01_I32, 1),
                             11,         H(ZX01_CONST, ZX01_I32, 1),
                             23,         H(ZX01_CALL, 0, UINT16_MAX),
                             UINT16_MAX, 17};
  Graph g = graph(prefix, sizeof prefix / sizeof *prefix);
  uint32_t *args = reserve(&g, UINT16_MAX - 1);
  for (uint32_t i = 0; i < UINT16_MAX - 1; i++) {
    args[i] = 1;
  }
  push(&g, H(ZX01_RETURN, 0, 0));
  uint32_t *storage = g.words;
  for (int pass = 0; pass < 2; pass++) {
    clean_without_lines(&g);
    assert(g.words == storage && g.size == UINT16_MAX + 8);
    assert(g.words[2] == 3 && g.words[3] == H(ZX01_CONST, ZX01_I32, 1));
    assert(g.words[4] == 23 && g.words[5] == H(ZX01_CALL, 0, UINT16_MAX));
    assert(g.words[6] == UINT16_MAX && g.words[7] == 17);
    for (size_t i = 8; i < g.size - 1; i++) {
      assert(g.words[i] == 0);
    }
    assert(g.words[g.size - 1] == H(ZX01_RETURN, 0, 0));
  }
  free(g.words);
}

/* All module initializers run, even when no code reads the module. Only
 * instructions naming a renumbered function need private argument storage. */
static void check_pruning(void) {
  uint32_t direct[] = {0, 4}, closure[] = {0, 2}, get[] = {0, 1, 0};
  uint32_t arithmetic[] = {0, 0, 0, 0, 5}, unary[] = {0, 0, 0, 4};
  ZxInstruction calls[] = {{.op = ZX_OP_DIRECT, .args = direct, .count = 2},
                           {.op = ZX_OP_CLOSURE, .args = closure, .count = 2},
                           {.op = ZX_OP_GLOBAL_GET, .args = get, .count = 3},
                           {.op = ZX_OP_ARITH, .args = arithmetic, .count = 5},
                           {.op = ZX_OP_UNARY, .args = unary, .count = 4}};
  ZxFunction functions[7] = {{.code = calls, .length = 5},
                             {0},
                             {.code = calls + 2, .length = 1},
                             {.module = 1}};
  ZxModule modules[] = {{.init = 0}, {.init = 3}, {.init = 6}};
  ZxProgram p = {.functions = functions,
                 .function_count = 7,
                 .modules = modules,
                 .module_count = 3,
                 .root = 2};
  PrunedProgram *out = prune_program(&p);
  assert(out && out->program.function_count == 6 && out->program.module_count == 3);
  assert(out->program.root == 2 && out->program.modules[2].init == 5);
  ZxInstruction *code = out->program.functions[0].code;
  assert(code != calls && code[0].args[1] == 3 && code[1].args[1] == 1);
  assert(code[3].args[4] == 4 && code[4].args[3] == 3);
  assert(code[2].args == get && out->program.functions[1].code == calls + 2);
  assert(!prune_program(&out->program));
  free_pruned_program(out);
  assert(direct[1] == 4 && closure[1] == 2 && arithmetic[4] == 5 && unary[3] == 4);
}

/* A smaller function can inherit storage, never the previous function's
 * facts. Keep its reserved edge registers even when word analysis runs. */
static void check_analysis_rows(void) {
  Linkage link = {0};
  uint32_t blocks[] = {1, NONE, NONE, 2}, end[] = {0, 2, 3};
  uint32_t literal[] = {0, ZX01_I32, 3, 0}, add[] = {1, ZX01_ADD, 0, 0, 0};
  uint32_t jump[] = {3}, result[] = {1};
  ZxInstruction code[] = {{ZX_OP_TYPED_CONST, 4, literal},
                          {ZX_OP_I32, 5, add},
                          {ZX_OP_JUMP, 1, jump},
                          {ZX_OP_RETURN, 1, result}};
  ZxFunction fn = {.code = code, .length = 4};
  const unsigned widths[] = {65, 2, 33};
  for (unsigned i = 0; i < 3; ++i) {
    fn.registers = widths[i];
    uint32_t named[65] = {0}, spill[65] = {0}, flow[65] = {0}, edge[65] = {0};
    uint32_t live[9] = {0};
    Lower l = {.fn = &fn,
               .link = &link,
               .blocks = blocks,
               .width = (fn.registers + 31) / 32,
               .live = live,
               .flow = flow,
               .named = named,
               .spill = spill,
               .edge_words = edge};
    live[2 * l.width] = 3;
    typed_flow(&l, 2, end, 1);
    word_flow(&l, 2, end);
    assert(l.edge_words == edge && word_input(&l, 2, 1) && !word_input(&l, 2, 0));
    assert(l.entry_types[2 * fn.registers] == ZX01_I32);
    assert(!l.entry_words && !entry_word(&l, 2, 0) && !l.edge_raw[0]);

    /* Number inputs need distinct signed and unsigned conversions. */
    uint32_t negative[] = {0, 0, 0xbff00000}, large[] = {1, 0, 0x41e00000};
    ZxInstruction numbers[] = {
        {ZX_OP_NUMBER, 3, negative}, {ZX_OP_NUMBER, 3, large}, code[2], code[3]};
    fn.code = numbers;
    typed_flow(&l, 2, end, 1);
    assert(!entry_word(&l, 0, 0) && !entry_word(&l, 1, 0));
    assert(entry_word(&l, 2, 0) == 3 && entry_word(&l, 2, 1) == 4);
    fn.code = code;
    memset(link.typed.words, 0xff, link.typed.size * sizeof(uint32_t));
    memset(link.words.words, 0xff, link.words.size * sizeof(uint32_t));
  }
  free(link.typed.words);
  free(link.words.words);
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "--measure")) {
    uint64_t totals[2][7] = {{0}};
    uint32_t n;
    while (fread(&n, sizeof n, 1, stdin) == 1) {
      Graph g = {0};
      assert(fread(reserve(&g, n), sizeof n, n, stdin) == n);
      composition(&g, totals[0]);
      clean_without_lines(&g);
      composition(&g, totals[1]);
      free(g.words);
    }
    assert(feof(stdin));
    for (unsigned i = 0; i < 2; i++) {
      for (unsigned k = 0; k < 7; k++) {
        printf("%s%llu", k ? " " : "", (unsigned long long)totals[i][k]);
      }
      putchar('\n');
    }
    return 0;
  }
  check_analysis_rows();
  check_leaders();
  check_wide_compaction();
  check_pruning();
  /* Dead chains disappear; positional parameters retain their ABI. */
  const uint32_t dead[] = {1,
                           1,
                           ZX01_I32,
                           4,
                           H(ZX01_CONST, ZX01_I32, 1),
                           9,
                           H(ZX01_ADD, ZX01_I32, 2),
                           0,
                           1,
                           H(ZX01_NEG, ZX01_I32, 1),
                           2,
                           H(ZX01_RETURN, 0, 1),
                           0};
  const uint32_t dead_out[] = {1, 1, ZX01_I32, 1, H(ZX01_RETURN, 0, 1), 0};
  CHECK(dead, dead_out);
  /* A single-edge phi and entry jump disappear together. */
  const uint32_t linear[] = {2, 1, ZX01_I32, 1, H(ZX01_JUMP, 0, 3),   1, 1,
                             0, 1, ZX01_I32, 1, H(ZX01_RETURN, 0, 1), 1};
  CHECK(linear, dead_out);
  /* Fold both aliases across a bare entry jump, retaining an unused trap. */
  const uint32_t plain[] = {
      2, 1, ZX01_I32, 1, H(ZX01_JUMP, 0, 2), 1, 0, 0, 5,
      H(ZX01_CONST, ZX01_I32, 1), 0, H(ZX01_XOR, ZX01_I32, 2), 0, 1,
      H(ZX01_ADD, ZX01_I32, 2), 2, 1, H(ZX01_SDIV, ZX01_I32, 2), 3, 1,
      H(ZX01_RETURN, 0, 1), 3};
  const uint32_t plain_out[] = {
      1, 1, ZX01_I32, 3, H(ZX01_CONST, ZX01_I32, 1), 0,
      H(ZX01_SDIV, ZX01_I32, 2), 0, 1, H(ZX01_RETURN, 0, 1), 0};
  CHECK(plain, plain_out);
  /* The block argument aliases an add that folds later. The call and global
   * store keep their immediates while their value inputs are renumbered. */
  const uint32_t folded_edge[] = {2,
                                  1,
                                  ZX01_I32,
                                  3,
                                  H(ZX01_CONST, ZX01_I32, 1),
                                  0,
                                  H(ZX01_ADD, ZX01_I32, 2),
                                  0,
                                  1,
                                  H(ZX01_JUMP, 0, 3),
                                  1,
                                  1,
                                  2,
                                  1,
                                  ZX01_I32,
                                  3,
                                  H(ZX01_CALL, ZX01_I32, 2),
                                  77,
                                  3,
                                  H(ZX01_GLOBAL_SET, 0, 3),
                                  55,
                                  66,
                                  4,
                                  H(ZX01_RETURN, 0, 1),
                                  4};
  const uint32_t folded_out[] = {1,
                                 1,
                                 ZX01_I32,
                                 3,
                                 H(ZX01_CALL, ZX01_I32, 2),
                                 77,
                                 0,
                                 H(ZX01_GLOBAL_SET, 0, 3),
                                 55,
                                 66,
                                 1,
                                 H(ZX01_RETURN, 0, 1),
                                 1};
  CHECK(folded_edge, folded_out);
  const uint32_t same_branch[] = {2,
                                  1,
                                  ZX01_I32,
                                  2,
                                  H(ZX01_CONST, ZX01_BOOL, 1),
                                  1,
                                  H(ZX01_BRANCH, 0, 7),
                                  1,
                                  1,
                                  1,
                                  0,
                                  1,
                                  1,
                                  0,
                                  1,
                                  ZX01_I32,
                                  1,
                                  H(ZX01_RETURN, 0, 1),
                                  2};
  CHECK(same_branch, dead_out);
  const uint32_t checked_branch[] = {
      2, 1, ZX01_DYN, 2, H(ZX01_UNBOX, ZX01_BOOL, 1), 0, H(ZX01_BRANCH, 0, 5), 1, 1, 0,
      1, 0, 0,        1, H(ZX01_RETURN, 0, 0)};
  const uint32_t checked_branch_out[] = {
      1, 1, ZX01_DYN, 2, H(ZX01_UNBOX, ZX01_BOOL, 1), 0, H(ZX01_RETURN, 0, 0)};
  CHECK(checked_branch, checked_branch_out);
  /* Boxing is pure. Keep a returned box and remove an unused one. */
  const uint32_t unused_box[] = {
      1, 1, ZX01_I32, 2, H(ZX01_BOX, ZX01_DYN, 1), 0, H(ZX01_RETURN, 0, 1), 0};
  const uint32_t unboxed[] = {1, 1, ZX01_I32, 1, H(ZX01_RETURN, 0, 1), 0};
  CHECK(unused_box, unboxed);
  /* Checked operations, effects and source lines remain roots. */
  const uint32_t effects[] = {1,
                              2,
                              ZX01_I32,
                              ZX01_DYN,
                              7,
                              H(ZX01_SDIV, ZX01_I32, 2),
                              0,
                              0,
                              H(ZX01_UNBOX, ZX01_BOOL, 1),
                              1,
                              H(ZX01_BOX, ZX01_DYN, 1),
                              0,
                              H(ZX01_LOAD, ZX01_I32, 2),
                              ZX_LOAD_I32,
                              0,
                              H(ZX01_CALL, ZX01_I32, 2),
                              0,
                              0,
                              H(ZX01_LINE, 0, 1),
                              42,
                              H(ZX01_RETURN, 0, 1),
                              4};
  CHECK(effects, effects);
  /* Different incoming values are not a trivial phi. */
  const uint32_t branch[] = {3,
                             3,
                             ZX01_BOOL,
                             ZX01_I32,
                             ZX01_I32,
                             1,
                             H(ZX01_BRANCH, 0, 7),
                             0,
                             1,
                             1,
                             1,
                             2,
                             1,
                             2,
                             1,
                             ZX01_I32,
                             1,
                             H(ZX01_RETURN, 0, 1),
                             3,
                             1,
                             ZX01_I32,
                             1,
                             H(ZX01_RETURN, 0, 1),
                             4};
  const uint32_t branch_out[] = {3,
                                 3,
                                 ZX01_BOOL,
                                 ZX01_I32,
                                 ZX01_I32,
                                 1,
                                 H(ZX01_BRANCH, 0, 5),
                                 0,
                                 1,
                                 0,
                                 2,
                                 0,
                                 0,
                                 1,
                                 H(ZX01_RETURN, 0, 1),
                                 1,
                                 0,
                                 1,
                                 H(ZX01_RETURN, 0, 1),
                                 2};
  CHECK(branch, branch_out);
  const uint32_t diamond[] = {4,
                              3,
                              ZX01_BOOL,
                              ZX01_I32,
                              ZX01_I32,
                              1,
                              H(ZX01_BRANCH, 0, 5),
                              0,
                              1,
                              0,
                              2,
                              0,
                              0,
                              1,
                              H(ZX01_JUMP, 0, 3),
                              3,
                              1,
                              1,
                              0,
                              1,
                              H(ZX01_JUMP, 0, 3),
                              3,
                              1,
                              2,
                              1,
                              ZX01_I32,
                              1,
                              H(ZX01_RETURN, 0, 1),
                              3};
  CHECK(diamond, diamond);
  /* Loop-carried changes survive, while an unused phi cycle is dead. */
  const uint32_t loop[] = {2,
                           2,
                           ZX01_BOOL,
                           ZX01_I32,
                           1,
                           H(ZX01_JUMP, 0, 3),
                           1,
                           1,
                           1,
                           1,
                           ZX01_I32,
                           2,
                           H(ZX01_ADD, ZX01_I32, 2),
                           2,
                           1,
                           H(ZX01_BRANCH, 0, 7),
                           0,
                           1,
                           1,
                           3,
                           1,
                           1,
                           3};
  const uint32_t loop_out[] = {
      2, 2, ZX01_BOOL,          ZX01_I32, 1, H(ZX01_JUMP, 0, 2), 1, 0,
      0, 1, H(ZX01_JUMP, 0, 2), 1,        0};
  CHECK(loop, loop_out);
  /* A definition later on disk may dominate an earlier block. */
  const uint32_t late[] = {3, 0,
                           1, H(ZX01_JUMP, 0, 2),
                           2, 0,
                           1, ZX01_I32,
                           1, H(ZX01_RETURN, 0, 1),
                           0, 0,
                           2, H(ZX01_CONST, ZX01_I32, 1),
                           7, H(ZX01_JUMP, 0, 3),
                           1, 1,
                           1};
  const uint32_t late_out[] = {3,
                               0,
                               1,
                               H(ZX01_JUMP, 0, 2),
                               2,
                               0,
                               0,
                               1,
                               H(ZX01_RETURN, 0, 1),
                               0,
                               0,
                               2,
                               H(ZX01_CONST, ZX01_I32, 1),
                               7,
                               H(ZX01_JUMP, 0, 2),
                               1,
                               0};
  CHECK(late, late_out);
  /* A changing loop phi remains live, including both backedge arguments. */
  const uint32_t live_loop[] = {3,
                                2,
                                ZX01_BOOL,
                                ZX01_I32,
                                1,
                                H(ZX01_JUMP, 0, 3),
                                1,
                                1,
                                1,
                                1,
                                ZX01_I32,
                                2,
                                H(ZX01_ADD, ZX01_I32, 2),
                                2,
                                1,
                                H(ZX01_BRANCH, 0, 6),
                                0,
                                1,
                                1,
                                3,
                                2,
                                0,
                                0,
                                1,
                                H(ZX01_RETURN, 0, 1),
                                3};
  CHECK(live_loop, live_loop);
  /* Scope exit arity controls lifetime clearing, so keep its phi and edge. */
  const uint32_t scope[] = {2, 1, ZX01_DYN, 1, H(ZX01_JUMP, 0, 2),
                            1, 0, 0,        1, H(ZX01_SCOPE_EXIT, 0, 2),
                            1, 0};
  CHECK(scope, scope);
  const uint32_t entry_scope[] = {3, 0, 1, H(ZX01_JUMP, 0, 2),       1,
                                  0, 0, 1, H(ZX01_SCOPE_EXIT, 0, 2), 2,
                                  0, 0, 1, H(ZX01_RETURN, 0, 0)};
  /* Returning already releases the frame, so this exit and both jumps fold. */
  const uint32_t folded_scope[] = {1, 0, 1, H(ZX01_RETURN, 0, 0)};
  CHECK(entry_scope, folded_scope);
  const uint32_t debug[] = {
      2, 1, ZX01_I32, 2, H(ZX01_DEBUG_INFO, 0, 2), 0, 0, H(ZX01_JUMP, 0, 2),
      1, 0, 0,        1, H(ZX01_RETURN, 0, 1),     0};
  CHECK(debug, debug);
  /* Writer keeps exact UTF-16 units, including NUL and unpaired surrogates. */
  const uint16_t texts[][6] = {{'a', 0, 'z'}, {0xe9, 0xd800, 0, 0xdc00}, {0}};
  const uint32_t lengths[] = {3, 4, 0};
  for (unsigned t = 0; t < 3; t++) {
    Graph encoded = {0};
    emit_text(&encoded, texts[t], lengths[t]);
    unsigned char bytes[32] = {0};
    assert(encoded.size * 4 <= sizeof bytes);
    for (size_t i = 0; i < encoded.size; i++) {
      for (unsigned j = 0; j < 4; j++) {
        bytes[i * 4 + j] = encoded.words[i] >> (j * 8);
      }
    }
    Zx01Text decoded;
    assert(zx01_decode_text(bytes, encoded.size * 4, &decoded) == encoded.size * 4);
    assert(decoded.length == lengths[t]);
    assert(decoded.width == (t == 1 ? 2u : 1u));
    for (unsigned i = 0; i < lengths[t]; i++) {
      assert(zx01_text_unit(decoded, i) == texts[t][i]);
    }
    free(encoded.words);
  }
  const uint32_t minimal[] = {1, 0, 1, H(ZX01_RETURN, 0, 0)};
  Graph image = {0}, body = graph(minimal, sizeof minimal / sizeof *minimal);
  for (unsigned i = 0; i < 5; i++) {
    push(&image, 0);
  }
  LineTable table = {0};
  Linkage link = {0};
  emit_body(&image, &body, &table, &link, 0);
  free(link.control.words);
  free(link.scratch.words);
  free(table.lines.words);
  free(table.steps.words);
  free(table.bytes.words);
  assert(image.size == 7 && image.words[0] == 24);
  assert(image.words[6] == 0x00520100);
  free(image.words);
  free(body.words);
  puts("PASS shared graph cleanup: dead chains/cycles, edges, effects, debug, late "
       "dominance");
  return 0;
}
