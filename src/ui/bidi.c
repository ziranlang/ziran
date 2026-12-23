#include "bidi.h"
#include "bidi_data.h"
#include <stdlib.h>
#include <string.h>

enum { DEPTH = 125 };

static unsigned find(const uint32_t *table, size_t count, uint32_t point) {
  size_t low = 0, high = count;
  while (low < high) {
    const size_t middle = low + (high - low) / 2;
    if ((table[middle] >> 8) <= point) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  return low ? table[low - 1] & 255 : 0;
}

BidiType bidi_type(uint32_t point) {
  return (BidiType)find(bidi_types, sizeof bidi_types / sizeof *bidi_types, point);
}

static unsigned joining(uint32_t point) {
  return point < 0x600
             ? JOINS_NONE
             : find(bidi_joining, sizeof bidi_joining / sizeof *bidi_joining, point);
}

int bidi_connects(uint32_t before, uint32_t after) {
  return (joining(before) & JOINS_AFTER) && (joining(after) & JOINS_BEFORE);
}

int bidi_transparent(uint32_t point) {
  return joining(point) == JOINS_ACROSS;
}

/* The bracket that belongs to POINT, or 0. OPENS tells which of the two it is. */
static uint32_t bracket(uint32_t point, int *opens) {
  size_t low = 0, high = sizeof bidi_brackets / sizeof *bidi_brackets;
  while (low < high) {
    const size_t middle = low + (high - low) / 2;
    if (bidi_brackets[middle].point < point) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  if (low == sizeof bidi_brackets / sizeof *bidi_brackets ||
      bidi_brackets[low].point != point) {
    return 0;
  }
  *opens = bidi_brackets[low].opens;
  return bidi_brackets[low].pair;
}

uint32_t bidi_mirrored(uint32_t point) {
  static const uint32_t pairs[][2] = {
      {'<', '>'}, {0xab, 0xbb}, {0x2039, 0x203a}, {0x2264, 0x2265}};
  for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++) {
    if (point == pairs[i][0] || point == pairs[i][1]) {
      return point == pairs[i][0] ? pairs[i][1] : pairs[i][0];
    }
  }
  int opens;
  const uint32_t other = bracket(point, &opens);
  return other ? other : point;
}

/* U+2329 and U+232A are the same characters as U+3008 and U+3009. */
static uint32_t canonical(uint32_t point) {
  return point == 0x2329 ? 0x3008 : point == 0x232a ? 0x3009 : point;
}

static int isolates(unsigned type) {
  return type == BIDI_LRI || type == BIDI_RLI || type == BIDI_FSI;
}

/* The isolate that ends the one at AT, or COUNT. */
static size_t matching(const BidiCharacter *text, size_t at, size_t count) {
  int depth = 1;
  for (at++; at < count; at++) {
    depth += isolates(text[at].type) - (text[at].type == BIDI_PDI);
    if (!depth) {
      break;
    }
  }
  return at;
}

static size_t matching_given(const unsigned char *types, size_t at, size_t count) {
  int depth = 1;
  for (at++; at < count; at++) {
    depth += isolates(types[at]) - (types[at] == BIDI_PDI);
    if (!depth) {
      break;
    }
  }
  return at;
}

/* Rules P2 and P3. */
int bidi_first_strong(const BidiCharacter *text, size_t count) {
  for (size_t i = 0; i < count; i++) {
    if (text[i].type == BIDI_L) {
      return BIDI_LTR;
    }
    if (text[i].type == BIDI_R || text[i].type == BIDI_AL) {
      return BIDI_RTL;
    }
    if (isolates(text[i].type)) {
      i = matching(text, i, count);
    }
  }
  return BIDI_AUTO;
}

typedef struct {
  unsigned char level, override, isolate;
} Status;

/* Rules X1 to X8. The types become what an override makes of them. */
static void explicit_levels(BidiCharacter *text, size_t count, int base) {
  Status stack[DEPTH + 2] = {{(unsigned char)base, 0, 0}};
  int top = 0, over_isolates = 0, over_embeddings = 0, valid = 0;
  for (size_t i = 0; i < count; i++) {
    BidiCharacter *c = &text[i];
    unsigned type = c->type;
    if (type == BIDI_LRE || type == BIDI_LRO || type == BIDI_RLE || type == BIDI_RLO ||
        isolates(type)) {
      const int isolate = isolates(type);
      int rtl = type == BIDI_RLE || type == BIDI_RLO || type == BIDI_RLI;
      if (type == BIDI_FSI) {
        rtl = bidi_first_strong(c + 1, matching(text, i, count) - i - 1) == BIDI_RTL;
      }
      c->level = isolate ? stack[top].level : BIDI_REMOVED;
      if (isolate && stack[top].override) {
        c->type = stack[top].override - 1;
      }
      const int level = rtl ? (stack[top].level + 1) | 1 : (stack[top].level + 2) & ~1;
      if (level <= DEPTH && !over_isolates && !over_embeddings) {
        valid += isolate;
        stack[++top] = (Status){(unsigned char)level,
                                type == BIDI_LRO   ? BIDI_L + 1
                                : type == BIDI_RLO ? BIDI_R + 1
                                                   : 0,
                                (unsigned char)isolate};
      } else if (isolate) {
        over_isolates++;
      } else {
        over_embeddings += !over_isolates;
      }
    } else if (type == BIDI_PDI) {
      if (over_isolates) {
        over_isolates--;
      } else if (valid) {
        over_embeddings = 0;
        while (!stack[top].isolate) {
          top--;
        }
        top--;
        valid--;
      }
      c->level = stack[top].level;
      if (stack[top].override) {
        c->type = stack[top].override - 1;
      }
    } else if (type == BIDI_PDF) {
      if (!over_isolates && over_embeddings) {
        over_embeddings--;
      } else if (!over_isolates && !stack[top].isolate && top) {
        top--;
      }
      c->level = BIDI_REMOVED;
    } else if (type == BIDI_BN) {
      c->level = BIDI_REMOVED;
    } else if (type == BIDI_B) {
      c->level = (unsigned char)base;
    } else {
      c->level = stack[top].level;
      if (stack[top].override) {
        c->type = stack[top].override - 1;
      }
    }
  }
}

/* The characters of an isolating run sequence, by their places in the paragraph. */
typedef struct {
  BidiCharacter *text;
  const size_t *at;
  size_t count;
  unsigned char start, end, own; /* sos, eos and the embedding direction */
} Sequence;

static unsigned char *type_at(const Sequence *s, size_t i) {
  return &s->text[s->at[i]].type;
}

/* Rules W1 to W7. */
static void weak_types(const Sequence *s) {
  unsigned before = s->start, strong = s->start;
  for (size_t i = 0; i < s->count; i++) { /* W1 to W3 */
    unsigned char *type = type_at(s, i);
    if (*type == BIDI_NSM) {
      *type =
          (unsigned char)(isolates(before) || before == BIDI_PDI ? BIDI_ON : before);
    }
    before = *type;
    if (*type == BIDI_L || *type == BIDI_R || *type == BIDI_AL) {
      strong = *type;
    } else if (*type == BIDI_EN && strong == BIDI_AL) {
      *type = BIDI_AN;
    }
  }
  for (size_t i = 0; i < s->count; i++) {
    unsigned char *type = type_at(s, i);
    if (*type == BIDI_AL) {
      *type = BIDI_R;
    }
  }
  for (size_t i = 1; i + 1 < s->count; i++) { /* W4 */
    unsigned char *type = type_at(s, i);
    const unsigned left = *type_at(s, i - 1), right = *type_at(s, i + 1);
    if (left == right && ((*type == BIDI_ES && left == BIDI_EN) ||
                          (*type == BIDI_CS && (left == BIDI_EN || left == BIDI_AN)))) {
      *type = (unsigned char)left;
    }
  }
  for (size_t i = 0; i < s->count; i++) { /* W5 and W6 */
    unsigned char *type = type_at(s, i);
    if (*type == BIDI_ET) {
      size_t end = i;
      while (end < s->count && *type_at(s, end) == BIDI_ET) {
        end++;
      }
      const int number = (i && *type_at(s, i - 1) == BIDI_EN) ||
                         (end < s->count && *type_at(s, end) == BIDI_EN);
      for (; i < end; i++) {
        *type_at(s, i) = number ? BIDI_EN : BIDI_ON;
      }
      i--;
    } else if (*type == BIDI_ES || *type == BIDI_CS) {
      *type = BIDI_ON;
    }
  }
  strong = s->start;
  for (size_t i = 0; i < s->count; i++) { /* W7 */
    unsigned char *type = type_at(s, i);
    if (*type == BIDI_L || *type == BIDI_R) {
      strong = *type;
    } else if (*type == BIDI_EN && strong == BIDI_L) {
      *type = BIDI_L;
    }
  }
}

/* What a letter or number counts as for the neutral characters beside it. */
static unsigned strength(unsigned type) {
  return type == BIDI_L                                         ? BIDI_L
         : type == BIDI_R || type == BIDI_EN || type == BIDI_AN ? BIDI_R
                                                                : BIDI_ON;
}

typedef struct {
  size_t open, close;
} Pair;

static int by_opening(const void *a, const void *b) {
  const Pair *x = a, *y = b;
  return x->open < y->open ? -1 : x->open > y->open;
}

static void set_bracket(const Sequence *s, const unsigned char *given, size_t at,
                        unsigned type) {
  *type_at(s, at) = (unsigned char)type;
  /* Marks on a bracket go with it. */
  for (at++; at < s->count && given[s->at[at]] == BIDI_NSM; at++) {
    *type_at(s, at) = (unsigned char)type;
  }
}

/* Rule N0. GIVEN has the types from before the weak ones were resolved. */
static void brackets(const Sequence *s, const unsigned char *given, Pair *pairs) {
  struct {
    uint32_t close;
    size_t at;
  } open[63];

  size_t depth = 0, count = 0;
  for (size_t i = 0; i < s->count; i++) {
    int opens = 0;
    const uint32_t point = s->text[s->at[i]].point;
    const uint32_t other = *type_at(s, i) == BIDI_ON ? bracket(point, &opens) : 0;
    if (!other) {
      continue;
    }
    if (opens) {
      if (depth == sizeof open / sizeof *open) {
        count = 0;
        break;
      }
      open[depth].close = canonical(other);
      open[depth++].at = i;
      continue;
    }
    for (size_t j = depth; j--;) {
      if (open[j].close == canonical(point)) {
        pairs[count++] = (Pair){open[j].at, i};
        depth = j;
        break;
      }
    }
  }
  if (count > 1) {
    qsort(pairs, count, sizeof *pairs, by_opening);
  }
  for (size_t i = 0; i < count; i++) {
    int own = 0, opposite = 0;
    for (size_t j = pairs[i].open + 1; j < pairs[i].close && !own; j++) {
      const unsigned type = strength(*type_at(s, j));
      own = type == s->own;
      opposite |= type != BIDI_ON && type != s->own;
    }
    unsigned type = s->own;
    if (!own && !opposite) {
      continue;
    }
    if (!own) {
      unsigned context = s->start;
      for (size_t j = pairs[i].open; j--;) {
        if (strength(*type_at(s, j)) != BIDI_ON) {
          context = strength(*type_at(s, j));
          break;
        }
      }
      type = context != s->own ? context : s->own;
    }
    set_bracket(s, given, pairs[i].open, type);
    set_bracket(s, given, pairs[i].close, type);
  }
}

/* Rules N1 and N2. */
static void neutral_types(const Sequence *s) {
  unsigned before = s->start;
  for (size_t i = 0; i < s->count; i++) {
    if (strength(*type_at(s, i)) != BIDI_ON) {
      before = strength(*type_at(s, i));
      continue;
    }
    size_t end = i;
    while (end < s->count && strength(*type_at(s, end)) == BIDI_ON) {
      end++;
    }
    const unsigned after = end < s->count ? strength(*type_at(s, end)) : s->end;
    for (; i < end; i++) {
      *type_at(s, i) = (unsigned char)(before == after ? before : s->own);
    }
    i--;
  }
}

static unsigned char direction(int level) {
  return level & 1 ? BIDI_R : BIDI_L;
}

int bidi_resolve(BidiCharacter *text, size_t count, int base) {
  if (base == BIDI_AUTO) {
    base = bidi_first_strong(text, count) == BIDI_RTL;
  }
  if (!count) {
    return base;
  }
  unsigned char *given = calloc(count, 3), *levels = given + count,
                *taken = levels + count;
  size_t *at = malloc(count * sizeof *at);
  Pair *pairs = malloc((count / 2 + 1) * sizeof *pairs);
  if (!given || !at || !pairs) {
    abort();
  }
  /* The rules look for the first types, too, and for the levels before they change. */
  for (size_t i = 0; i < count; i++) {
    given[i] = text[i].type;
  }
  explicit_levels(text, count, base);
  for (size_t i = 0; i < count; i++) {
    levels[i] = text[i].level;
  }
  for (size_t first = 0; first < count; first++) {
    if (text[first].level == BIDI_REMOVED || taken[first]) {
      continue;
    }
    /* Rules X9 and X10: gather the runs that one isolate after the other joins. */
    const int level = levels[first];
    Sequence s = {.text = text, .at = at, .own = direction(level)};
    int before = base;
    for (size_t i = first; i--;) {
      if (text[i].level != BIDI_REMOVED) {
        before = levels[i];
        break;
      }
    }
    size_t i = first;
    int after = base, open = 0;
    while (i < count) {
      open = 0;
      size_t last = i;
      for (; i < count; i++) {
        if (text[i].level == BIDI_REMOVED) {
          continue;
        }
        if (levels[i] != level) {
          break;
        }
        taken[i] = 1;
        at[s.count++] = last = i;
      }
      after = i < count ? levels[i] : base;
      if (!isolates(given[last])) {
        break;
      }
      const size_t next = matching_given(given, last, count);
      if (next == count) {
        open = 1;
        break;
      }
      i = next;
    }
    after = open ? base : after;
    s.start = direction(before > level ? before : level);
    s.end = direction(after > level ? after : level);
    weak_types(&s);
    brackets(&s, given, pairs);
    neutral_types(&s);
    for (size_t j = 0; j < s.count; j++) { /* I1 and I2 */
      BidiCharacter *c = &text[at[j]];
      c->level = (unsigned char)(level + (level & 1 ? c->type == BIDI_L ||
                                                          c->type == BIDI_EN ||
                                                          c->type == BIDI_AN
                                          : c->type == BIDI_R ? 1
                                          : c->type == BIDI_L ? 0
                                                              : 2));
    }
  }
  for (size_t i = 0; i < count; i++) {
    text[i].type = given[i];
  }
  free(given);
  free(at);
  free(pairs);
  return base;
}
