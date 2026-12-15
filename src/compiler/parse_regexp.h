/* Static checks on the literal's source. A host regexp implementation can
 * accept extra syntax or lack a valid ECMAScript feature, so it cannot be
 * used as a parser for code that may run on another target. */
#include "parse_regexp_unicode.h"

static int regexp_listed(const char *words, const char *value, size_t length) {
  while (*words) {
    size_t n = strcspn(words, " ");
    if (n == length && !memcmp(words, value, length)) {
      return 1;
    }
    words += n + (words[n] == ' ');
  }
  return 0;
}

/* ECMAScript lists the allowed binary properties and aliases explicitly.
 * Other Unicode properties (including binary keys with =Yes) are errors. */
static int regexp_property(Source *source, size_t start, size_t end, int strings) {
  static const char binary[] =
      "ASCII ASCII_Hex_Digit AHex Alphabetic Alpha Any Assigned Bidi_Control Bidi_C "
      "Bidi_Mirrored Bidi_M Case_Ignorable CI Cased Changes_When_Casefolded CWCF "
      "Changes_When_Casemapped CWCM Changes_When_Lowercased CWL "
      "Changes_When_NFKC_Casefolded CWKCF Changes_When_Titlecased CWT "
      "Changes_When_Uppercased CWU Dash Default_Ignorable_Code_Point DI Deprecated "
      "Dep Diacritic Dia Emoji Emoji_Component EComp Emoji_Modifier EMod "
      "Emoji_Modifier_Base EBase Emoji_Presentation EPres Extended_Pictographic "
      "ExtPict Extender Ext Grapheme_Base Gr_Base Grapheme_Extend Gr_Ext Hex_Digit "
      "Hex IDS_Binary_Operator IDSB IDS_Trinary_Operator IDST ID_Continue IDC ID_Start "
      "IDS Ideographic Ideo Join_Control Join_C Logical_Order_Exception LOE Lowercase "
      "Lower Math Noncharacter_Code_Point NChar Pattern_Syntax Pat_Syn "
      "Pattern_White_Space Pat_WS Quotation_Mark QMark Radical Regional_Indicator RI "
      "Sentence_Terminal STerm Soft_Dotted SD Terminal_Punctuation Term "
      "Unified_Ideograph UIdeo Uppercase Upper Variation_Selector VS White_Space space "
      "XID_Continue XIDC XID_Start XIDS";
  static const char sequences[] =
      "Basic_Emoji Emoji_Keycap_Sequence RGI_Emoji_Modifier_Sequence "
      "RGI_Emoji_Flag_Sequence RGI_Emoji_Tag_Sequence RGI_Emoji_ZWJ_Sequence RGI_Emoji";
  const char *key = source->text + start;
  size_t n = end - start;
  const char *equals = memchr(key, '=', n);
  if (equals) {
    size_t length = equals - key;
    const char *values = NULL;
    if (regexp_listed("gc General_Category", key, length)) {
      values = regexp_categories;
    } else if (regexp_listed("sc Script scx Script_Extensions", key, length)) {
      values = regexp_scripts;
    } else {
      source_error(source, start, "TS1524: Unknown Unicode property name.");
    }
    if (!regexp_listed(values, equals + 1, n - length - 1)) {
      source_error(source, start + length + 1,
                   "TS1526: Unknown Unicode property value.");
    }
    return 0;
  }
  if (regexp_listed(sequences, key, n)) {
    if (!strings) {
      source_error(
          source, start,
          "TS1528: String properties require a positive escape in Unicode sets mode.");
    }
    return 1;
  }
  if (!regexp_listed(binary, key, n) && !regexp_listed(regexp_categories, key, n)) {
    source_error(source, start, "TS1529: Unknown Unicode property name or value.");
  }
  return 0;
}

static int regexp_identifier(uint32_t point, int first) {
  size_t lo = 0,
         hi = sizeof regexp_identifier_ranges / sizeof *regexp_identifier_ranges;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    if (point < regexp_identifier_ranges[mid].first) {
      hi = mid;
    } else if (point > regexp_identifier_ranges[mid].last) {
      lo = mid + 1;
    } else {
      return !first || regexp_identifier_ranges[mid].starts_name;
    }
  }
  return 0;
}

typedef struct RegexpName {
  struct RegexpName *next;
  size_t at, length, depth;
  int separate;
  uint32_t points[];
} RegexpName;

static uint32_t regexp_codepoint(Source *source, size_t start, const unsigned char *s,
                                 size_t *index, size_t length) {
  uint32_t point = s[(*index)++];
  if (point >= 128) {
    int extra = point < 0xe0 ? 1 : point < 0xf0 ? 2 : 3;
    point &= 0x7f >> (extra + 1);
    for (int j = 0; j < extra; j++) {
      if (*index == length || (s[*index] & 0xc0) != 0x80) {
        source_error(source, start, "TS1127: Invalid character.");
      }
      point = (point << 6) | (s[(*index)++] & 63);
    }
  }
  return point;
}

/* Compare captures and their forward references by code point, including
 * escaped names and supplementary characters written as surrogate pairs. */
static size_t regexp_name(Source *source, size_t start, size_t end, RegexpName **list) {
  const char *text = source->text;
  size_t close = start;
  while (close < end && text[close] != '>') {
    if (text[close] == '\\' && (close + 1 == end || text[close + 1] != 'u')) {
      source_error(source, close, "TS1514: Invalid escape in capturing group name.");
    }
    close++;
  }
  if (close == start || close == end) {
    source_error(source, start, "TS1514: Expected a capturing group name.");
  }
  size_t length;
  const unsigned char *s =
      (const unsigned char *)source_unescape(source, start, close, &length);
  RegexpName *name =
      source_alloc(source->arena, sizeof *name + length * sizeof(uint32_t));
  name->at = start;
  name->next = *list;
  *list = name;
  for (size_t i = 0; i < length;) {
    uint32_t point = regexp_codepoint(source, start, s, &i, length);
    if (point >= 0xdc00 && point <= 0xdfff && name->length) {
      uint32_t high = name->points[name->length - 1];
      if (high >= 0xd800 && high <= 0xdbff) {
        name->length--;
        point = 0x10000 + (high - 0xd800) * 1024 + point - 0xdc00;
      }
    }
    name->points[name->length++] = point;
  }
  for (size_t i = 0; i < name->length; i++) {
    if (!regexp_identifier(name->points[i], !i)) {
      source_error(source, start, "TS1514: Invalid capturing group name.");
    }
  }
  return close + 1;
}

static size_t regexp_modifiers_end(Source *source, size_t i, size_t end) {
  unsigned flags = 0;
  int minus = 0;
  while (i < end && source->text[i] != ':') {
    char c = source->text[i];
    if (c == '-' && !minus) {
      minus = 1;
    } else {
      unsigned bit = c == 'i' ? 1 : c == 'm' ? 2 : c == 's' ? 4 : 0;
      if (!bit || (flags & bit)) {
        source_error(source, i,
                     bit ? "TS1500: Duplicate regular expression flag."
                         : "TS1509: Invalid subpattern flag.");
      }
      flags |= bit;
    }
    i++;
  }
  if (!flags || i == end) {
    source_error(source, i,
                 "TS1504: Expected regular expression modifiers and a colon.");
  }
  return i + 1;
}

static int regexp_same_name(const RegexpName *a, const RegexpName *b) {
  return a->length == b->length &&
         !memcmp(a->points, b->points, a->length * sizeof(uint32_t));
}

/* Decimal and named backreferences may precede their capture. Count actual
 * groups, ignoring escaped parentheses and the contents of character classes. */
static size_t regexp_count_groups(const char *s, size_t start, size_t end, int sets,
                                  int *named) {
  size_t count = 0, depth = 0;
  for (size_t i = start; i < end; i++) {
    if (s[i] == '\\') {
      i++;
    } else if (s[i] == '[' && (!depth || sets)) {
      depth++;
    } else if (s[i] == ']' && depth) {
      depth--;
    } else if (!depth && s[i] == '(' && i + 1 < end) {
      if (s[i + 1] != '?') {
        count++;
      } else if (i + 3 < end && s[i + 2] == '<' && s[i + 3] != '=' && s[i + 3] != '!') {
        count++;
        *named = 1;
      }
    }
  }
  return count;
}

/* Compare decimal strings directly, so very large bounds do not overflow. */
static size_t regexp_quantifier(Source *source, size_t at, size_t end, int unicode) {
  const char *s = source->text;
  size_t minimum = at + 1, i = minimum;
  while (i < end && isdigit((unsigned char)s[i])) {
    i++;
  }
  size_t comma = i, maximum = i;
  if (i < end && s[i] == ',') {
    maximum = ++i;
    while (i < end && isdigit((unsigned char)s[i])) {
      i++;
    }
  }
  if (minimum == comma || i == end || s[i] != '}') {
    if (unicode) {
      source_error(source, at, "TS1505: Incomplete quantifier.");
    }
    return 0;
  }
  if (maximum < i) {
    while (minimum < comma && s[minimum] == '0') {
      minimum++;
    }
    while (maximum < i && s[maximum] == '0') {
      maximum++;
    }
    size_t a = comma - minimum, b = i - maximum;
    if (a > b || (a == b && memcmp(s + minimum, s + maximum, a) > 0)) {
      source_error(source, at, "TS1506: Numbers out of order in quantifier.");
    }
  }
  return i + 1;
}

/* Legacy escapes can represent a character, an octal escape or an identity
 * escape depending on what follows. Leave uncertain endpoints to the runtime. */
enum { REGEXP_CLASS_SET = -2, REGEXP_UNKNOWN_CHARACTER = -1 };

/* MayContainStrings is a union for juxtaposed atoms, an intersection for
 * &&, and depends only on the left operand for --. Keep nested sets separate. */
typedef struct {
  char operation;
  unsigned char negative, strings, has_operand, range, completed_range;
  int previous;
  size_t previous_start;
} RegexpClass;

static void regexp_class_operand(Source *source, size_t at, RegexpClass *set,
                                 int unicode, int sets, int character, int strings) {
  if (set->range) {
    if (unicode && character == REGEXP_CLASS_SET) {
      source_syntax_diagnostic(source, at,
                               "TS1516: Character class cannot bound a range.");
    }
    if (character >= 0 && set->previous > character) {
      source_syntax_diagnostic(source, set->previous_start,
                               "TS1517: Range out of order in character class.");
    }
    set->range = 0;
    set->completed_range = 1;
    set->operation = '+';
    return;
  }
  if (set->has_operand) {
    if (sets && (set->operation == '&' || set->operation == '-')) {
      source_error(source, at, "TS1519: Mixed character class operators.");
    }
    set->operation = '+';
  }
  if (set->operation == '&') {
    set->strings &= strings;
  } else if (set->operation != '-') {
    set->strings |= strings;
  }
  set->previous_start = at;
  set->previous = character;
  set->completed_range = 0;
  set->has_operand = 1;
}

static void regexp_validate(Node *node) {
  Source *source = node->source;
  const char *s = source->text;
  size_t start = node->start + 1, end = start + node->text_length;
  int sets = strchr(node->a->text, 'v') != NULL;
  int unicode = sets || strchr(node->a->text, 'u');
  RegexpName *groups = NULL, *references = NULL;
  size_t depth = 0;
  int named = 0, can_repeat = 0;
  size_t captures = regexp_count_groups(s, start, end, sets, &named);
  size_t nesting = 0;
  unsigned char *assertion = source_alloc(source->arena, end - start + 1);
  RegexpClass single;
  RegexpClass *classes =
      sets ? source_alloc(source->arena, (end - start + 1) * sizeof *classes) : &single;
  for (size_t i = start; i < end;) {
    size_t at = i;
    char c = s[i++];
    if (c == '\\' && i < end) {
      char escape = s[i++];
      int character = escape && strchr("dDsSwW", escape) ? REGEXP_CLASS_SET
                                                         : REGEXP_UNKNOWN_CHARACTER;
      int strings = 0;
      if (unicode && (escape == 'p' || escape == 'P')) {
        if (i == end || s[i] != '{') {
          source_error(source, at, "TS1531: Expected a braced Unicode property.");
        }
        size_t from = ++i;
        while (i < end && s[i] != '}') {
          i++;
        }
        if (i == end) {
          source_error(source, at, "TS1531: Unterminated Unicode property.");
        }
        strings = regexp_property(source, from, i++, sets && escape == 'p');
        character = REGEXP_CLASS_SET;
      } else if (sets && depth && escape == 'q') {
        if (i == end || s[i++] != '{') {
          source_error(source, at, "TS1521: Expected a braced string disjunction.");
        }
        character = REGEXP_CLASS_SET;
        size_t count = 0;
        while (i < end && s[i] != '}') {
          if (s[i] == '|') {
            strings |= count != 1;
            count = 0;
            i++;
            continue;
          }
          count++;
          if (s[i] == '\\' && i + 1 < end) {
            size_t slash = i++;
            if (s[i] == 'u' || s[i] == 'x') {
              if (s[i] == 'u' && i + 1 < end && s[i + 1] == '{') {
                i += 2;
                source_braced_escape(source, &i, end, end, 0);
                continue;
              }
              i += s[i] == 'u' ? 4 : 2;
              source_unescape(source, slash, i < end ? i + 1 : end, NULL);
            } else if (s[i] == 'c' && i + 1 < end && isalpha((unsigned char)s[i + 1])) {
              i++;
            }
          } else {
            while (i + 1 < end && ((unsigned char)s[i + 1] & 0xc0) == 0x80) {
              i++;
            }
          }
          i++;
        }
        if (i >= end) {
          source_error(source, at, "TS1521: Unterminated string disjunction.");
        }
        strings |= count != 1;
        i++;
      } else if (escape == 'k' && !depth && (unicode || named)) {
        if (i == end || s[i] != '<') {
          source_error(source, at, "TS1510: Expected a named backreference.");
        }
        i = regexp_name(source, i + 1, end, &references);
      } else if (unicode && escape == 'u' && i < end && s[i] == '{') {
        i++;
        int point = source_braced_escape(source, &i, end, end, 0);
        if (point >= 0) {
          character = point;
        }
      } else if (unicode && escape == '0' && i < end && isdigit((unsigned char)s[i])) {
        source_error(source, at, "TS1487: Octal escape sequences are not allowed.");
      } else if (unicode && escape >= '1' && escape <= '9') {
        size_t index = escape - '0';
        while (i < end && isdigit((unsigned char)s[i]) && index <= captures) {
          index = index * 10 + s[i++] - '0';
        }
        if (depth || index > captures) {
          source_error(source, at, "TS1533: Invalid decimal backreference.");
        }
      } else if (unicode && escape == 'c') {
        if (i == end || !isalpha((unsigned char)s[i])) {
          source_error(source, at, "TS1512: Expected an ASCII control letter.");
        }
        i++;
      } else if (unicode && (escape == 'u' || escape == 'x')) {
        size_t limit = i + (escape == 'u' ? 4 : 2);
        source_unescape(source, at, limit < end ? limit : end, NULL);
        i = limit;
      } else if (unicode &&
                 !(escape && strchr("^$\\.*+?()[]{}|/bfnrtv0dDsSwW", escape)) &&
                 !(escape == 'B' && !depth) && !(depth && escape == '-') &&
                 !(depth && sets && escape && strchr("&!#%,:;<=>@`~", escape))) {
        source_error(source, at, "TS1535: Invalid Unicode regular expression escape.");
      }
      if (depth) {
        regexp_class_operand(source, at, &classes[depth - 1], unicode, sets, character,
                             strings);
      }
      can_repeat = escape != 'b' && escape != 'B';
      continue;
    }
    if (c == '[' && (!depth || sets)) {
      RegexpClass *set = &classes[depth++];
      *set = (RegexpClass){.negative = i < end && s[i] == '^'};
      i += set->negative;
      continue;
    }
    if (depth) {
      RegexpClass *set = &classes[depth - 1];
      if (c == ']') {
        if (set->negative && set->strings) {
          source_error(source, at, "TS1518: String in a negated character class.");
        }
        depth--;
        if (depth) {
          regexp_class_operand(source, at, &classes[depth - 1], unicode, sets,
                               REGEXP_CLASS_SET, set->strings);
        }
        can_repeat = 1;
      } else if (sets && (c == '&' || c == '-') && i < end && s[i] == c) {
        if (!set->has_operand || i + 1 >= end || s[i + 1] == ']' ||
            (c == '&' && s[i + 1] == '&')) {
          source_error(source, at, "TS1520: Expected a class set operand.");
        }
        if (set->operation && set->operation != c) {
          source_error(source, at, "TS1519: Mixed character class operators.");
        }
        i++;
        set->has_operand = 0;
        set->operation = c;
      } else if (c == '-' && set->has_operand && i < end && s[i] != ']' &&
                 !set->completed_range && !set->range) {
        if (unicode && set->previous == REGEXP_CLASS_SET) {
          source_syntax_diagnostic(source, set->previous_start,
                                   "TS1516: Character class cannot bound a range.");
        }
        if (sets && (set->operation == '&' || set->operation == '-')) {
          source_error(source, at, "TS1519: Mixed character class operators.");
        }
        set->range = 1;
      } else if (sets && c && i < end && c == s[i] && strchr("!#$%*+,.:;<=>?@^`~", c)) {
        source_error(source, at,
                     "TS1522: Reserved double punctuator in a Unicode set.");
      } else if (sets && c && strchr("(){}/|-", c)) {
        source_error(source, at, "TS1508: Escape this character inside a Unicode set.");
      } else {
        int point = (unsigned char)c;
        if (point >= 128) {
          i = at;
          point = (int)regexp_codepoint(source, at, (const unsigned char *)s, &i, end);
          if (!unicode && point > 0xffff) {
            point = REGEXP_UNKNOWN_CHARACTER;
          }
        }
        regexp_class_operand(source, at, set, unicode, sets, point, 0);
      }
      continue;
    }
    if (c == '(') {
      assertion[nesting++] = 0;
      can_repeat = 0;
      if (i == end || s[i] != '?') {
        continue;
      }
      i++;
      if (i < end && s[i] == '<') {
        i++;
        if (i < end && (s[i] == '=' || s[i] == '!')) {
          assertion[nesting - 1] = 1;
          i++;
        } else {
          i = regexp_name(source, i, end, &groups);
          groups->depth = nesting - 1;
          for (RegexpName *other = groups->next; other; other = other->next) {
            if (!other->separate && regexp_same_name(groups, other)) {
              source_error(source, groups->at,
                           "TS1515: Named captures must be mutually exclusive.");
            }
          }
        }
      } else if (i < end && (s[i] == ':' || s[i] == '=' || s[i] == '!')) {
        assertion[nesting - 1] = unicode && s[i] != ':';
        i++;
      } else {
        i = regexp_modifiers_end(source, i, end);
      }
      can_repeat = 0;
    } else if (c == ')' || c == '|') {
      if (c == ')' && !nesting) {
        source_syntax_diagnostic(
            source, at, "TS1508: Unmatched parenthesis in regular expression.");
        continue;
      }
      can_repeat = 0;
      if (c == ')') {
        nesting--;
        can_repeat = !assertion[nesting];
      }
      /* A bar separates names only while they share the enclosing group. */
      for (RegexpName *name = groups; name; name = name->next) {
        if (nesting < name->depth) {
          name->depth = nesting;
          name->separate = 0;
        }
        if (c == '|' && nesting == name->depth) {
          name->separate = 1;
        }
      }
    } else if (c == '?' || c == '*' || c == '+' || c == '{') {
      if (c == '{') {
        size_t next = regexp_quantifier(source, at, end, unicode);
        if (!next) {
          can_repeat = 1;
          continue;
        }
        i = next;
      }
      if (!can_repeat) {
        source_error(source, at, "TS1507: Nothing available for repetition.");
      }
      if (i < end && s[i] == '?') {
        i++;
      }
      can_repeat = 0;
    } else if (unicode && (c == '}' || c == ']')) {
      source_syntax_diagnostic(source, at,
                               "TS1508: Unexpected regular expression delimiter.");
    } else {
      can_repeat = c != '^' && c != '$';
    }
  }
  if (nesting) {
    source_syntax_diagnostic(source, end, "TS1005: ')' expected.");
  }
  if (depth) {
    source_error(source, start, "TS1161: Unterminated regular expression literal.");
  }
  for (RegexpName *ref = references; ref; ref = ref->next) {
    RegexpName *group = groups;
    while (group && !regexp_same_name(group, ref)) {
      group = group->next;
    }
    if (!group) {
      source_error(source, ref->at, "TS1532: Unknown named capturing group.");
    }
  }
}
