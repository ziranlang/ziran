#ifndef BUNDLE_FORMAT_H
#define BUNDLE_FORMAT_H

/* Opaque RGB has a zero high byte. Animated backgrounds use alpha plus one. */
#define STYLE_TRANSPARENT 0x1000000UL

static inline unsigned style_background_alpha(unsigned long color) {
  unsigned high = (unsigned)(color >> 24) & 255;
  return high ? high - 1 : 255;
}

static inline unsigned long style_background_color(unsigned long rgb, unsigned alpha) {
  if (!alpha) {
    return STYLE_TRANSPARENT;
  }
  return (rgb & 0xffffffUL) | (alpha == 255 ? 0 : (unsigned long)(alpha + 1) << 24);
}

#define ZX_IMAGE_EXTENSION "zx"
#define ZX_APP_MAGIC "ZX01"
#define ZX_APP_VERSION 5
#define ZX_LIBRARY_MAGIC "ZXL1"
#define ZX_LIBRARY_VERSION 2

enum { STYLE_NATIVE_NONE, STYLE_NATIVE_AUTO, STYLE_NATIVE_PRIMARY, STYLE_NATIVE_FLAT };

/* State slot kinds shared by records, the VM and the data layer. */
enum {
  STATE_INT = 0,
  STATE_STR = 1,
};

/* Per-handler string scratch registers. */
#define BUNDLE_SREGS 64
#define BUNDLE_MAX_FONTSTACKS 64
#define BUNDLE_MAX_FONTFAM 8
#define BUNDLE_FONTNAME 64

enum {
  REC_WINDOW = 0x02,
  REC_ELEM = 0x03,
  REC_DATA = 0x04,
  REC_STATE = 0x05,
  REC_HANDLER = 0x06,
  REC_STYLE = 0x07,
  REC_ARRAY = 0x08,
  REC_SEM = 0x09,
  REC_TEXT = 0x0A,
  /* Reserved for app identity and module metadata coordination. */
  REC_APP_ID = 0x0B,
  REC_IMPORT = 0x0C,
  REC_ARRAY_S = 0x10,
  REC_STRPOOL = 0x11,
  REC_FONTS = 0x12,
  REC_EXPORT = 0x0D,
  REC_META = 0x0E,
  REC_ASSET = 0x0F,
  REC_END = 0xFF,
};

enum {
  ASSET_ICON = 1,
  ASSET_SOCIAL_IMAGE = 2,
  IMAGE_PNG = 1,
  IMAGE_JPEG,
  IMAGE_WEBP,
};

enum {
  SEM_ID = 0,
  SEM_ROLE,
  SEM_HREF,
  SEM_FOR,
  SEM_ALT,
  SEM_TITLE,
  SEM_ARIA_LABEL,
  SEM_ARIA_LABELLEDBY,
  SEM_ARIA_DESCRIBEDBY,
  SEM_ARIA_DETAILS,
  SEM_ARIA_DISABLED,
  SEM_ARIA_CHECKED,
  SEM_ARIA_EXPANDED,
  SEM_ARIA_SELECTED,
  SEM_ARIA_REQUIRED,
  SEM_ARIA_HIDDEN,
  SEM_ARIA_CONTROLS,
  SEM_ARIA_OWNS,
  SEM_ARIA_ACTIVEDESCENDANT,
  SEM_VALUE,
  SEM_PLACEHOLDER,
  SEM_NAME,
  SEM_TYPE,
  SEM_TARGET,
  SEM_REL,
  SEM_LANG,
  SEM_LEVEL,
  SEM_VALUENOW,
  SEM_VALUEMIN,
  SEM_VALUEMAX,
  SEM_VALUETEXT,
  SEM_LIVE,
  SEM_CURRENT,
  SEM_PRESSED,
  SEM_ORIENTATION,
  SEM_READONLY,
  SEM_DISABLED,
  SEM_CHECKED,
  SEM_REQUIRED,
  SEM_EACH_COUNT,
  SEM_MAXLENGTH,
  SEM_MINLENGTH,
  SEM_MIN,
  SEM_MAX,
  SEM_STEP,
  SEM_PATTERN,
  SEM_AUTOCOMPLETE,
  SEM_INPUTMODE,
  SEM_MULTIPLE,
  SEM_ACCEPT,
  SEM_AUTOFOCUS,
  SEM_SELECTED,
  SEM_LABEL,
  SEM_TABINDEX,
  SEM_HASPOPUP,
  SEM_KEY_COUNT
};

enum { SEM_STRING = 0, SEM_BOOL, SEM_INT, SEM_CODE };

enum {
  NODE_ELEMENT = 0,
  NODE_TEXT = 1,
};

enum {
  STYLE_MARGIN = 1 << 0,
  STYLE_PADDING = 1 << 1,
  STYLE_WIDTH = 1 << 2,
  STYLE_HEIGHT = 1 << 3,
  STYLE_BG = 1 << 4,
  STYLE_COLOR = 1 << 5,
  STYLE_SIZE = 1 << 6,
  STYLE_DISPLAY = 1 << 7,
  STYLE_DIRECTION = 1 << 8,
  STYLE_JUSTIFY = 1 << 9,
  STYLE_ALIGN = 1 << 10,
  STYLE_GAP = 1 << 11,
  STYLE_GROW = 1 << 12,
  STYLE_RADIUS = 1 << 13,
  STYLE_BORDER = 1 << 14,
  STYLE_BORDER_COLOR = 1 << 15,
  STYLE_FONT = 1 << 16,
  STYLE_WEIGHT = 1 << 17,
  STYLE_ITALIC = 1 << 18,
  STYLE_MIN_WIDTH = 1 << 19,
  STYLE_MAX_WIDTH = 1 << 20,
  STYLE_CURSOR = 1 << 21,
  STYLE_SHRINK = 1 << 22,
  STYLE_OUTLINE = 1 << 23,
  STYLE_OUTLINE_OFFSET = 1 << 24,
  STYLE_LINE_HEIGHT = 1u << 25,
  STYLE_LETTER_SPACING = 1u << 26,
  STYLE_TEXT_ALIGN = 1u << 27,
  STYLE_SHADOW = 1u << 28,
  STYLE_MIN_HEIGHT = 1u << 29,
  STYLE_MAX_HEIGHT = 1u << 30,
  STYLE_ACCENT = 1u << 31,
};

/* Style fields encoded by the current retained scene format. Checked ZX UI
 * modules compute the extended fields directly instead of serializing them. */
enum {
  BUNDLE_STYLE_FLAGS = STYLE_MARGIN | STYLE_PADDING | STYLE_WIDTH | STYLE_HEIGHT |
                       STYLE_BG | STYLE_COLOR | STYLE_SIZE | STYLE_DISPLAY |
                       STYLE_DIRECTION | STYLE_JUSTIFY | STYLE_ALIGN | STYLE_GAP |
                       STYLE_GROW | STYLE_RADIUS | STYLE_BORDER | STYLE_BORDER_COLOR |
                       STYLE_FONT | STYLE_WEIGHT | STYLE_ITALIC
};

enum {
  CURSOR_AUTO,
  CURSOR_POINTER,
  CURSOR_TEXT,
  CURSOR_COL_RESIZE,
  CURSOR_NOT_ALLOWED,
  CURSOR_NONE
};

enum {
  STYLE_AUTO = 0,
  STYLE_PX = 1,
  STYLE_PERCENT = 2,
  STYLE_CONTENT = 3,
};

enum {
  STYLE_DISPLAY_DEFAULT = 0,
  STYLE_DISPLAY_BLOCK = 1,
  STYLE_DISPLAY_FLEX = 2,
  STYLE_DISPLAY_NONE = 3,
};

enum {
  FLEX_ROW = 0,
  FLEX_COLUMN = 1,
};

enum {
  JUSTIFY_START = 0,
  JUSTIFY_CENTER = 1,
  JUSTIFY_END = 2,
  JUSTIFY_SPACE_BETWEEN = 3,
  JUSTIFY_SPACE_AROUND = 4,
};

enum {
  ALIGN_START = 0,
  ALIGN_CENTER = 1,
  ALIGN_END = 2,
  ALIGN_STRETCH = 3,
};

/* Three CSS shadow layers: ARGB is used only for shadow compositing. */
typedef struct {
  short x, y, blur, spread;
  unsigned int color;
} BoxShadow;

typedef struct {
  unsigned char count;
  BoxShadow layers[3];
} BoxShadows;

typedef struct {
  short margin[4];
  short padding[4];
  short width;
  short height;
  short gap;
  unsigned long bg;
  unsigned long color;
  unsigned long border_color;
  unsigned int flags;
  unsigned char size;
  unsigned char font;
  unsigned char weight;
  unsigned char italic;
  unsigned char width_mode;
  unsigned char height_mode;
  unsigned char display;
  unsigned char direction;
  unsigned char justify;
  unsigned char align;
  float grow, shrink;
  short basis;
  unsigned char basis_mode;
  short min_width, max_width;
  unsigned char min_width_mode, max_width_mode, cursor;
  unsigned char pointer_events; /* auto=0, none=1; inherit=2 while cascading */
  unsigned char overflow_x, overflow_y;
  short outline, outline_offset;
  unsigned long outline_color;
  unsigned char radius;
  unsigned char border;
  float line_height, letter_spacing;
  unsigned char line_height_relative, text_align;
  unsigned char white_space, text_overflow;
  short min_height, max_height;
  BoxShadows shadows;
  unsigned long accent;
  unsigned char native_appearance;
  const struct CssMotionSpec *motion;
  const struct CssAnimationFrames *animation_frames;
  unsigned long long animation_important;
  float opacity;
  unsigned char opacity_set;
} Style;

enum { WHITE_SPACE_NORMAL, WHITE_SPACE_NOWRAP };

enum { TEXT_OVERFLOW_CLIP, TEXT_OVERFLOW_ELLIPSIS };

enum {
  OVERFLOW_VISIBLE,
  OVERFLOW_CLIP,
  OVERFLOW_INHERIT,
  OVERFLOW_HIDDEN,
  OVERFLOW_AUTO,
  OVERFLOW_SCROLL
};

enum {
  OP_PUSH = 0x01,
  OP_LOAD = 0x02,
  OP_ADD = 0x03,
  OP_SUB = 0x04,
  OP_STORE = 0x05,
  OP_INC = 0x06,
  OP_PRINT = 0x07,
  OP_JMP = 0x08,
  OP_JZ = 0x09,
  OP_LT = 0x0a,
  OP_LE = 0x0b,
  OP_GT = 0x0c,
  OP_GE = 0x0d,
  OP_EQ = 0x0e,
  OP_NE = 0x0f,
  OP_MUL = 0x10,
  OP_DIV = 0x11,
  OP_MOD = 0x12,
  OP_NOT = 0x13,
  OP_NEG = 0x14,
  OP_TODAY = 0x15,
  OP_LAND = 0x16,
  OP_LOR = 0x17,
  OP_ARG = 0x18,
  OP_LOADX = 0x19,
  OP_STOREX = 0x1a,
  OP_ARGX = 0x1b,
  OP_CALLX = 0x1c,
  OP_LLOAD = 0x1d,
  OP_LSTORE = 0x1e,
  OP_ITER = 0x1f,
  OP_PUSHSTR = 0x20,
  OP_SSET = 0x21,
  OP_SLOAD = 0x22,
  OP_SSTORE = 0x23,
  OP_SCAT = 0x24,
  OP_SNUM = 0x25,
  OP_SLEN = 0x26,
  OP_SCHAR = 0x27,
  OP_SSLICE = 0x28,
  OP_SFIND = 0x29,
  OP_SRFIND = 0x2a,
  OP_SCMP = 0x2b,
  OP_SLOADX = 0x2c,
  OP_SSTOREX = 0x2d,
  OP_CALLXS = 0x2e,
  OP_SRET = 0x2f,
  OP_SARGX = 0x30,
  OP_SLLOAD = 0x31,
  OP_SLSTORE = 0x32,
  OP_END = 0xFF,
};

enum {
  EVENT_ENTRY = 0xFFFF,
};

enum {
  /* Options are semantic scene nodes too; match the existing style capacity. */
  BUNDLE_MAX_NODE = 1024,
  BUNDLE_MAX_KIDS = 128,
  BUNDLE_MAX_SEM = 16,
  BUNDLE_MAX_STATE = 4096,
  BUNDLE_MAX_HANDLERS = 1024,
  BUNDLE_MAX_CODE = 1024,
  BUNDLE_MAX_SLOTS = 64,
  BUNDLE_MAX_STR = 65536,
  BUNDLE_MAX_STRLIT = 512,
  BUNDLE_MAX_DEPTH = 64,
  BUNDLE_MAX_STYLE = 1024,
  BUNDLE_MAX_WHEN = 32768,
  BUNDLE_MAX_META = 64,
  BUNDLE_MAX_META_KEY = 64,
  BUNDLE_MAX_META_VALUE = 256,
  BUNDLE_MAX_ASSET = 192 * 1024,
  BUNDLE_MAX_APP_ID = 128,
};

#endif
