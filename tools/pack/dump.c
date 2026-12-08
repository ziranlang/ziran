#include <stdio.h>
#include <string.h>

#include "bundle_format.h"
#include "dump.h"
#include "elements.h"

typedef unsigned int u32;

static const char *const elem_names[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};

static const char *tag_name(int id) {
  int n = (int)(sizeof elem_names / sizeof elem_names[0]);
  if (id < 1 || id > n) {
    return "?";
  }
  return elem_names[id - 1];
}

typedef struct {
  const unsigned char *d;
  size_t n, p;
  int ok;
} RBuf;

static int rdu8(RBuf *r) {
  if (r->p >= r->n) {
    r->ok = 0;
    return 0;
  }
  return r->d[r->p++];
}

static int rdu16(RBuf *r) {
  int v;
  if (r->p + 2 > r->n) {
    r->ok = 0;
    return 0;
  }
  v = r->d[r->p] | (r->d[r->p + 1] << 8);
  r->p += 2;
  return v;
}

static u32 rdu32(RBuf *r) {
  u32 v;
  if (r->p + 4 > r->n) {
    r->ok = 0;
    return 0;
  }
  v = (u32)r->d[r->p] | ((u32)r->d[r->p + 1] << 8) | ((u32)r->d[r->p + 2] << 16) |
      ((u32)r->d[r->p + 3] << 24);
  r->p += 4;
  return v;
}

static void rdstr(RBuf *r, char *out, size_t cap) {
  int len = rdu16(r);
  size_t n;

  if (!r->ok) {
    return;
  }
  if (r->p + (size_t)len > r->n) {
    r->ok = 0;
    return;
  }
  n = (size_t)len;
  if (n > cap - 1) {
    n = cap - 1;
  }
  memcpy(out, r->d + r->p, n);
  out[n] = 0;
  r->p += (size_t)len;
}

static void indent(int depth) {
  for (int i = 0; i < depth; i++) {
    fputs("  ", stdout);
  }
}

static void dump_style(RBuf *r, int id) {
  u32 flags;
  short margin[4], padding[4];
  int width_mode = 0, height_mode = 0, width = 0, height = 0;
  u32 bg = 0, color = 0, border_color = 0;
  int size = 0, display = 0, direction = 0, justify = 0, align = 0;
  int gap = 0, grow = 0, radius = 0, border = 0, font = 0, weight = 0, italic = 0;

  flags = rdu32(r);
  if (!r->ok) {
    return;
  }
  if (flags & ~BUNDLE_STYLE_FLAGS) {
    r->ok = 0;
    return;
  }
  if (flags & STYLE_MARGIN) {
    for (int i = 0; i < 4; i++) {
      margin[i] = (short)rdu16(r);
    }
  }
  if (flags & STYLE_PADDING) {
    for (int i = 0; i < 4; i++) {
      padding[i] = (short)rdu16(r);
    }
  }
  if (flags & STYLE_WIDTH) {
    width_mode = rdu8(r);
    width = (short)rdu16(r);
  }
  if (flags & STYLE_HEIGHT) {
    height_mode = rdu8(r);
    height = (short)rdu16(r);
  }
  if (flags & STYLE_BG) {
    bg = rdu32(r);
  }
  if (flags & STYLE_COLOR) {
    color = rdu32(r);
  }
  if (flags & STYLE_SIZE) {
    size = rdu8(r);
  }
  if (flags & STYLE_DISPLAY) {
    display = rdu8(r);
  }
  if (flags & STYLE_DIRECTION) {
    direction = rdu8(r);
  }
  if (flags & STYLE_JUSTIFY) {
    justify = rdu8(r);
  }
  if (flags & STYLE_ALIGN) {
    align = rdu8(r);
  }
  if (flags & STYLE_GAP) {
    gap = (short)rdu16(r);
  }
  if (flags & STYLE_GROW) {
    grow = rdu8(r);
  }
  if (flags & STYLE_RADIUS) {
    radius = rdu8(r);
  }
  if (flags & STYLE_BORDER) {
    border = rdu8(r);
  }
  if (flags & STYLE_BORDER_COLOR) {
    border_color = rdu32(r);
  }
  if (flags & STYLE_FONT) {
    font = rdu8(r);
  }
  if (flags & STYLE_WEIGHT) {
    weight = rdu8(r);
  }
  if (flags & STYLE_ITALIC) {
    italic = rdu8(r);
  }
  printf("STYLE #%d flags=0x%08x", id, flags);
  if (flags & STYLE_MARGIN) {
    printf(" margin=%d,%d,%d,%d", margin[0], margin[1], margin[2], margin[3]);
  }
  if (flags & STYLE_PADDING) {
    printf(" padding=%d,%d,%d,%d", padding[0], padding[1], padding[2], padding[3]);
  }
  if (flags & STYLE_WIDTH) {
    printf(" width=%d/%d", width, width_mode);
  }
  if (flags & STYLE_HEIGHT) {
    printf(" height=%d/%d", height, height_mode);
  }
  if (flags & STYLE_BG) {
    printf(" bg=#%06x", bg);
  }
  if (flags & STYLE_COLOR) {
    printf(" color=#%06x", color);
  }
  if (flags & STYLE_SIZE) {
    printf(" size=%d", size);
  }
  if (flags & STYLE_DISPLAY) {
    printf(" display=%d", display);
  }
  if (flags & STYLE_DIRECTION) {
    printf(" direction=%d", direction);
  }
  if (flags & STYLE_JUSTIFY) {
    printf(" justify=%d", justify);
  }
  if (flags & STYLE_ALIGN) {
    printf(" align=%d", align);
  }
  if (flags & STYLE_GAP) {
    printf(" gap=%d", gap);
  }
  if (flags & STYLE_GROW) {
    printf(" grow=%d", grow);
  }
  if (flags & STYLE_RADIUS) {
    printf(" radius=%d", radius);
  }
  if (flags & STYLE_BORDER) {
    printf(" border=%d", border);
  }
  if (flags & STYLE_BORDER_COLOR) {
    printf(" border_color=#%06x", border_color);
  }
  if (flags & STYLE_FONT) {
    printf(" font=%d", font);
  }
  if (flags & STYLE_WEIGHT) {
    printf(" weight=%d", weight);
  }
  if (flags & STYLE_ITALIC) {
    printf(" italic=%d", italic);
  }
  printf("\n");
}

static const char *const sem_names[SEM_KEY_COUNT] = {"id",
                                                     "role",
                                                     "href",
                                                     "for",
                                                     "alt",
                                                     "title",
                                                     "aria-label",
                                                     "aria-labelledby",
                                                     "aria-describedby",
                                                     "aria-details",
                                                     "aria-disabled",
                                                     "aria-checked",
                                                     "aria-expanded",
                                                     "aria-selected",
                                                     "aria-required",
                                                     "aria-hidden",
                                                     "aria-controls",
                                                     "aria-owns",
                                                     "aria-activedescendant",
                                                     "value",
                                                     "placeholder",
                                                     "name",
                                                     "type",
                                                     "target",
                                                     "rel",
                                                     "lang",
                                                     "level",
                                                     "valuenow",
                                                     "valuemin",
                                                     "valuemax",
                                                     "valuetext",
                                                     "live",
                                                     "current",
                                                     "pressed",
                                                     "orientation",
                                                     "readonly",
                                                     "disabled",
                                                     "checked",
                                                     "required",
                                                     "each-count",
                                                     "maxlength",
                                                     "minlength",
                                                     "min",
                                                     "max",
                                                     "step",
                                                     "pattern",
                                                     "autocomplete",
                                                     "inputmode",
                                                     "multiple",
                                                     "accept",
                                                     "autofocus",
                                                     "selected",
                                                     "label",
                                                     "tabindex",
                                                     "aria-haspopup"};

static void dump_sem(RBuf *r) {
  int count = rdu8(r);

  for (int i = 0; i < count && r->ok; i++) {
    int key = rdu8(r), type = rdu8(r);
    if (key < 0 || key >= SEM_KEY_COUNT) {
      r->ok = 0;
      return;
    }
    if (type == SEM_STRING) {
      char value[256];
      rdstr(r, value, sizeof value);
      printf(" %s=\"%s\"", sem_names[key], value);
    } else if (type == SEM_BOOL) {
      printf(" %s=%s", sem_names[key], rdu8(r) ? "true" : "false");
    } else if (type == SEM_INT) {
      printf(" %s=%d", sem_names[key], (int)rdu32(r));
    } else if (type == SEM_CODE) {
      int len = rdu16(r);
      printf(" %s.code=[", sem_names[key]);
      for (int j = 0; j < len && r->ok; j++) {
        printf("%s%02x", j ? " " : "", rdu8(r));
      }
      printf("]");
    } else {
      r->ok = 0;
      return;
    }
  }
}

static void dump_child(RBuf *r, int depth);

static void dump_slots(RBuf *r) {
  int count = rdu16(r);
  if (count > BUNDLE_MAX_SLOTS) {
    r->ok = 0;
    return;
  }
  if (!count) {
    return;
  }
  printf(" slots=[");
  for (int i = 0; i < count && r->ok; i++) {
    int flags = rdu8(r), slot = rdu16(r);
    printf("%s%d:%d", i ? "," : "", slot, flags);
    if (flags & 4) {
      int length = rdu16(r);
      printf(".code=[");
      for (int k = 0; k < length && r->ok; k++) {
        printf("%s%02x", k ? " " : "", rdu8(r));
      }
      printf("]");
    }
  }
  printf("]");
}

static void dump_elem(RBuf *r, int depth) {
  int rectag = rdu8(r);
  int id, style_id, sem_tag, nk;
  char text[256];

  if (!r->ok || rectag != REC_ELEM || depth >= BUNDLE_MAX_DEPTH) {
    r->ok = 0;
    return;
  }
  id = rdu8(r);
  style_id = rdu16(r);
  rdstr(r, text, sizeof text);
  indent(depth);
  printf("ELEM %s style=%d", tag_name(id), style_id);
  if (text[0]) {
    printf(" text=\"%s\"", text);
  }
  dump_slots(r);
  int events = rdu8(r);
  if (events > 4) {
    r->ok = 0;
    return;
  }
  for (int i = 0; i < events && r->ok; i++) {
    int kind = rdu8(r), event = rdu16(r), iter = rdu8(r);
    printf(" event[%d]=%d", kind, event);
    if (iter) {
      printf(" arg=iterator");
    } else {
      printf(" arg=%d", (int)rdu32(r));
    }
  }
  if (rdu8(r)) {
    int wl = rdu16(r);
    for (int i = 0; i < wl; i++) {
      (void)rdu8(r);
    }
    printf(" when=%d", wl);
  }
  sem_tag = rdu8(r);
  if (sem_tag == REC_SEM) {
    dump_sem(r);
  } else if (sem_tag != 0) {
    r->ok = 0;
  }
  nk = rdu16(r);
  printf(" kids=%d\n", nk);
  if (!r->ok) {
    return;
  }
  for (int i = 0; i < nk; i++) {
    dump_child(r, depth + 1);
  }
}

static void dump_child(RBuf *r, int depth) {
  int rectag = rdu8(r);
  int style_id;
  char text[256];

  if (!r->ok) {
    return;
  }
  if (rectag == REC_ELEM) {
    r->p--;
    dump_elem(r, depth);
    return;
  }
  if (rectag != REC_TEXT) {
    r->ok = 0;
    return;
  }
  style_id = rdu16(r);
  rdstr(r, text, sizeof text);
  indent(depth);
  printf("TEXT style=%d \"%s\"", style_id, text);
  dump_slots(r);
  printf("\n");
}

static void dump_state(RBuf *r, int tag) {
  int slot = rdu8(r), kind = rdu8(r);
  printf("%s slot=%d init=", tag == REC_DATA ? "DATA" : "STATE", slot);
  if (kind == STATE_INT) {
    printf("%d", (int)rdu32(r));
  } else if (kind == STATE_STR) {
    char value[256];
    rdstr(r, value, sizeof value);
    printf("\"%s\"", value);
  } else {
    r->ok = 0;
  }
  if (tag == REC_DATA) {
    char key[256];
    rdstr(r, key, sizeof key);
    printf(" key=\"%s\"", key);
  }
  printf("\n");
}

static int read_file(const char *file, unsigned char *buf, size_t cap, size_t *len) {
  FILE *f = fopen(file, "rb");
  size_t n;

  if (!f) {
    perror(file);
    return -1;
  }
  n = fread(buf, 1, cap, f);
  if (ferror(f) || n == cap) {
    if (n == cap) {
      fprintf(stderr, "%s: file too large\n", file);
    }
    fclose(f);
    return -1;
  }
  fclose(f);
  *len = n;
  return 0;
}

int dump_file(const char *file) {
  unsigned char buf[512 * 1024];
  char meta_key[BUNDLE_MAX_META_KEY + 1] = {0};
  char meta_value[BUNDLE_MAX_META_VALUE + 1] = {0};
  size_t len = 0;

  if (read_file(file, buf, sizeof buf, &len) < 0) {
    return 1;
  }
  int library = len >= 8 && memcmp(buf, ZX_LIBRARY_MAGIC, 4) == 0;
  if (len < 8 || (!library && memcmp(buf, ZX_APP_MAGIC, 4) != 0)) {
    fprintf(stderr, "%s: not a ziran bundle\n", file);
    return 1;
  }
  if (buf[4] != (library ? ZX_LIBRARY_VERSION : ZX_APP_VERSION)) {
    fprintf(stderr, "%s: unsupported bundle version %u\n", file, buf[4]);
    return 1;
  }
  printf("ziran %s version %u\n", library ? "library" : "bundle", buf[4]);
  {
    RBuf r;
    r.d = buf;
    r.n = len;
    r.p = 8;
    r.ok = 1;
    while (r.ok && r.p < r.n) {
      int tag = rdu8(&r);
      if (tag == REC_END) {
        printf("END\n");
        break;
      }
      if (tag == REC_WINDOW) {
        int w = rdu16(&r);
        int h = rdu16(&r);
        u32 bg = rdu32(&r);
        char title[256];
        rdstr(&r, title, sizeof title);
        printf("WINDOW %dx%d bg=#%06x title=\"%s\"\n", w, h, bg, title);
      } else if (tag == REC_ELEM) {
        r.p--;
        dump_elem(&r, 0);
      } else if (tag == REC_TEXT) {
        r.p--;
        dump_child(&r, 0);
      } else if (tag == REC_STATE) {
        dump_state(&r, tag);
      } else if (tag == REC_ARRAY) {
        int base = rdu16(&r);
        int count = rdu16(&r);
        printf("ARRAY base=%d count=%d\n", base, count);
      } else if (tag == REC_STYLE) {
        static int style_id;
        dump_style(&r, style_id++);
      } else if (tag == REC_DATA) {
        dump_state(&r, tag);
      } else if (tag == REC_ARRAY_S) {
        int base = rdu16(&r), count = rdu16(&r);
        char prefix[256], value[256];
        rdstr(&r, prefix, sizeof prefix);
        rdstr(&r, value, sizeof value);
        printf("ARRAY_S base=%d count=%d prefix=\"%s\" init=\"%s\"\n", base, count,
               prefix, value);
      } else if (tag == REC_APP_ID) {
        char id[256];
        rdstr(&r, id, sizeof id);
        printf("APP_ID %s\n", id);
      } else if (tag == REC_IMPORT) {
        char alias[256], id[256];
        rdstr(&r, alias, sizeof alias);
        rdstr(&r, id, sizeof id);
        printf("IMPORT %s = %s\n", alias, id);
      } else if (tag == REC_META) {
        int count = rdu8(&r);
        printf("META count=%d\n", count);
        for (int i = 0; i < count && r.ok; i++) {
          int key_len = rdu8(&r), value_len;
          if (key_len > BUNDLE_MAX_META_KEY) {
            r.ok = 0;
          }
          if (!r.ok) {
            break;
          }
          memset(meta_key, 0, sizeof meta_key);
          memset(meta_value, 0, sizeof meta_value);
          for (int j = 0; j < key_len; j++) {
            meta_key[j] = (char)rdu8(&r);
          }
          value_len = rdu8(&r);
          if (value_len > BUNDLE_MAX_META_VALUE) {
            r.ok = 0;
          }
          if (!r.ok) {
            break;
          }
          for (int j = 0; j < value_len; j++) {
            meta_value[j] = (char)rdu8(&r);
          }
          printf("  %s=\"%s\"\n", meta_key, meta_value);
        }
      } else if (tag == REC_ASSET) {
        int id = rdu8(&r), format = rdu8(&r), length = (int)rdu32(&r);
        const char *kind = id == ASSET_ICON           ? "icon"
                           : id == ASSET_SOCIAL_IMAGE ? "social"
                                                      : "?";
        const char *type = format == IMAGE_PNG    ? "png"
                           : format == IMAGE_JPEG ? "jpeg"
                           : format == IMAGE_WEBP ? "webp"
                                                  : "?";
        printf("ASSET %s format=%s bytes=%d\n", kind, type, length);
        for (int j = 0; j < length && r.ok; j++) {
          (void)rdu8(&r);
        }
      } else if (tag == REC_STRPOOL) {
        int count = rdu16(&r);
        printf("STRPOOL count=%d\n", count);
        for (int i = 0; i < count && r.ok; i++) {
          char value[256] = {0};
          rdstr(&r, value, sizeof value);
          printf("  %d: %s\n", i, value);
        }
      } else if (tag == REC_FONTS) {
        int count = rdu16(&r);
        printf("FONTS count=%d\n", count);
        if (count > BUNDLE_MAX_FONTSTACKS) {
          r.ok = 0;
        }
        for (int i = 0; i < count && r.ok; i++) {
          int families = rdu8(&r);
          printf("  %d:", i);
          if (families > BUNDLE_MAX_FONTFAM) {
            r.ok = 0;
          }
          for (int k = 0; k < families && r.ok; k++) {
            char family[BUNDLE_FONTNAME];
            rdstr(&r, family, sizeof family);
            printf(" \"%s\"", family);
          }
          printf("\n");
        }
      } else if (tag == REC_EXPORT) {
        char name[256] = {0};
        rdstr(&r, name, sizeof name);
        int pub = rdu8(&r);
        int params = rdu8(&r);
        int arity = rdu8(&r);
        int l = rdu16(&r);
        printf("EXPORT %s public=%d params=%d arity=%d code=[", name, pub, params,
               arity);
        for (int i = 0; i < l && r.ok; i++) {
          printf("%s%02x", i ? " " : "", rdu8(&r));
        }
        printf("]\n");
      } else if (tag == REC_HANDLER) {
        int ev = rdu16(&r);
        int l = rdu16(&r);
        printf("HANDLER event=%d code=[", ev);
        for (int i = 0; i < l && r.ok; i++) {
          printf("%s%02x", i ? " " : "", rdu8(&r));
        }
        printf("]\n");
      } else {
        fprintf(stderr, "unknown record tag 0x%02x at %zu\n", tag, r.p);
        return 1;
      }
    }
    if (!r.ok) {
      return 1;
    }
  }
  return 0;
}
