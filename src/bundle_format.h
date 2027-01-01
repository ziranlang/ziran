#ifndef BUNDLE_FORMAT_H
#define BUNDLE_FORMAT_H
#include "ui/css/border_types.h"
#include "ui/css/background_types.h"
#include "ui/css/decoration_types.h"

/* Opaque RGB has a zero high byte. Every other color has alpha plus one there. */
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

static inline uint32_t style_argb(unsigned long color) {
  return ((uint32_t)style_background_alpha(color) << 24) | (uint32_t)(color & 0xffffff);
}

/* NORMAL is the scheme of a page that names none: the platform draws its controls as
 * everywhere on the desktop. */
enum {
  TEXT_ALIGN_START,
  TEXT_ALIGN_CENTER,
  TEXT_ALIGN_RIGHT,
  TEXT_ALIGN_LEFT,
  TEXT_ALIGN_END
};

enum {
  UNICODE_BIDI_NORMAL,
  UNICODE_BIDI_EMBED,
  UNICODE_BIDI_ISOLATE,
  UNICODE_BIDI_OVERRIDE,
  UNICODE_BIDI_ISOLATE_OVERRIDE,
  UNICODE_BIDI_PLAINTEXT
};

/* The side that text is aligned to: 0 left, 1 center, 2 right. */
static inline int text_align_side(int align, int rtl) {
  return align == TEXT_ALIGN_CENTER           ? 1
         : align == TEXT_ALIGN_LEFT           ? 0
         : align == TEXT_ALIGN_RIGHT          ? 2
         : (align == TEXT_ALIGN_END) != !!rtl ? 2
                                              : 0;
}

enum { COLOR_SCHEME_NORMAL, COLOR_SCHEME_LIGHT, COLOR_SCHEME_DARK };

enum {
  STYLE_NATIVE_NONE,
  STYLE_NATIVE_AUTO,
  STYLE_NATIVE_PRIMARY,
  STYLE_NATIVE_FLAT,
  STYLE_NATIVE_DANGER,
  STYLE_NATIVE_SWITCH
};

#define BUNDLE_MAX_FONTSTACKS 64
#define BUNDLE_MAX_FONTFAM 8
#define BUNDLE_FONTNAME 64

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
  SEM_FORM,
  SEM_COMMAND,
  SEM_COMMANDFOR,
  SEM_LOW,
  SEM_HIGH,
  SEM_OPTIMUM,
  SEM_AUTOCAPITALIZE,
  SEM_AUTOCORRECT,
  SEM_ENTERKEYHINT,
  SEM_ARIA_DESCRIPTION,
  SEM_ARIA_BUSY,
  SEM_TEXT_SELECTION, /* "number start end all", see zx_ui_input_asked(). */
  SEM_ACCESSIBLE,     /* One element to a screen reader, named by its contents. */
  SEM_CLOSEDBY,
  SEM_INITIAL_FOCUS,  /* See focus_first(). */
  SEM_NATIVE_VIEW,    /* See native_views.h. */
  SEM_EDITOR_OPTIONS, /* "name=value;" for the text field of Android. */
  SEM_KEY_COUNT
};

enum { SEM_STRING = 0, SEM_BOOL, SEM_INT };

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

enum {
  USER_SELECT_NONE,
  USER_SELECT_TEXT,
  USER_SELECT_ALL,
  USER_SELECT_CONTAIN,
  USER_SELECT_INHERIT /* While cascading. */
};

enum {
  TOUCH_AUTO = 0,
  TOUCH_LEFT = 1,
  TOUCH_RIGHT = 2,
  TOUCH_UP = 4,
  TOUCH_DOWN = 8,
  TOUCH_ZOOM = 16,
  TOUCH_NONE = 32,
  TOUCH_MANIPULATION = 64
};

/* The keywords of the CSS cursor property, in the order of their values; "default"
 * is CURSOR_AUTO too. */
enum {
  CURSOR_AUTO,
  CURSOR_POINTER,
  CURSOR_TEXT,
  CURSOR_COL_RESIZE,
  CURSOR_NOT_ALLOWED,
  CURSOR_NONE,
  CURSOR_CONTEXT_MENU,
  CURSOR_HELP,
  CURSOR_PROGRESS,
  CURSOR_WAIT,
  CURSOR_CELL,
  CURSOR_CROSSHAIR,
  CURSOR_VERTICAL_TEXT,
  CURSOR_ALIAS,
  CURSOR_COPY,
  CURSOR_MOVE,
  CURSOR_NO_DROP,
  CURSOR_GRAB,
  CURSOR_GRABBING,
  CURSOR_E_RESIZE,
  CURSOR_N_RESIZE,
  CURSOR_NE_RESIZE,
  CURSOR_NW_RESIZE,
  CURSOR_S_RESIZE,
  CURSOR_SE_RESIZE,
  CURSOR_SW_RESIZE,
  CURSOR_W_RESIZE,
  CURSOR_EW_RESIZE,
  CURSOR_NS_RESIZE,
  CURSOR_NESW_RESIZE,
  CURSOR_NWSE_RESIZE,
  CURSOR_ROW_RESIZE,
  CURSOR_ALL_SCROLL,
  CURSOR_ZOOM_IN,
  CURSOR_ZOOM_OUT,
  CURSOR_KINDS
};

static inline const char *style_cursor_name(int cursor) {
  static const char *const names[CURSOR_KINDS] = {
      "auto",        "pointer",      "text",          "col-resize", "not-allowed",
      "none",        "context-menu", "help",          "progress",   "wait",
      "cell",        "crosshair",    "vertical-text", "alias",      "copy",
      "move",        "no-drop",      "grab",          "grabbing",   "e-resize",
      "n-resize",    "ne-resize",    "nw-resize",     "s-resize",   "se-resize",
      "sw-resize",   "w-resize",     "ew-resize",     "ns-resize",  "nesw-resize",
      "nwse-resize", "row-resize",   "all-scroll",    "zoom-in",    "zoom-out"};
  return cursor >= 0 && cursor < CURSOR_KINDS ? names[cursor] : "auto";
}

enum {
  STYLE_AUTO = 0,
  STYLE_PX = 1,
  STYLE_PERCENT = 2,
  STYLE_CONTENT = 3,
  STYLE_CALC = 4,
  STYLE_CH = 5,
  STYLE_BORDER_PX = 6,
};

/* The width beside STYLE_AUTO of a box that asks for the size of its content. */
enum { STYLE_FIT_CONTENT = 1 };

enum { BOX_SIZING_CONTENT = 0, BOX_SIZING_BORDER = 1 };

/* object-fit. NONE shows the picture at its own size, SCALE_DOWN as the smaller of
 * NONE and CONTAIN. */
enum { OBJECT_FILL, OBJECT_CONTAIN, OBJECT_COVER, OBJECT_NONE, OBJECT_SCALE_DOWN };

enum {
  STYLE_DISPLAY_DEFAULT = 0,
  STYLE_DISPLAY_BLOCK = 1,
  STYLE_DISPLAY_FLEX = 2,
  STYLE_DISPLAY_NONE = 3,
  STYLE_DISPLAY_GRID = 4,
  STYLE_DISPLAY_LIST_ITEM = 5,
  STYLE_DISPLAY_TABLE = 6,
  STYLE_DISPLAY_TABLE_ROW_GROUP = 7,
  STYLE_DISPLAY_TABLE_HEADER_GROUP = 8,
  STYLE_DISPLAY_TABLE_FOOTER_GROUP = 9,
  STYLE_DISPLAY_TABLE_ROW = 10,
  STYLE_DISPLAY_TABLE_CELL = 11,
  STYLE_DISPLAY_INLINE = 12,
};

struct CssGridTracks;

enum {
  FLEX_ROW = 0,
  FLEX_COLUMN = 1,
  FLEX_ROW_REVERSE = 2,
  FLEX_COLUMN_REVERSE = 3,
};

enum {
  JUSTIFY_START = 0,
  JUSTIFY_CENTER = 1,
  JUSTIFY_END = 2,
  JUSTIFY_SPACE_BETWEEN = 3,
  JUSTIFY_SPACE_AROUND = 4,
  JUSTIFY_SPACE_EVENLY = 5,
};

enum { FLEX_WRAP_NOWRAP = 0, FLEX_WRAP_WRAP = 1, FLEX_WRAP_REVERSE = 2 };

/* An item that starts its own line differs from one that follows its container. */
enum { ALIGN_SELF_AUTO = 0, ALIGN_SELF_START = 4 };

enum {
  ALIGN_START = 0,
  ALIGN_CENTER = 1,
  ALIGN_END = 2,
  ALIGN_STRETCH = 3,
  /* Items of a row line up their first lines of text; elsewhere this is start. */
  ALIGN_BASELINE = 5,
};

/* Clip shapes shared by styles and paint commands. A circle is inscribed
 * in its box; a rounded box clips its corners with radius arcs. */
enum { APP_SHAPE_NONE = 0, APP_SHAPE_ROUND, APP_SHAPE_CIRCLE, APP_SHAPE_CORNERS };

typedef struct {
  unsigned char kind;
  int x, y, w, h;
  int radius;
  float corners[8]; /* Horizontal, vertical pairs clockwise from top left. */
} AppShape;

/* A list keeps one spacer for all rows that are not built, so a box can be far
 * taller or wider than any screen. */
#define STYLE_SIZE_MAX 20000000

enum {
  CSS_CLIP_NONE,
  CSS_CLIP_CIRCLE,
  CSS_CLIP_INSET,
  CSS_CLIP_RECT,
  CSS_CLIP_XYWH,
  CSS_CLIP_BOX
};

typedef struct {
  unsigned char kind, percent, box, round_percent;
  float round_radius[8];

  union {
    float value[4];

    struct {
      unsigned char radius_mode, center_x_mode, center_y_mode;
      float radius, center_x, center_y;
    } circle;
  } data;
} CssClipPath;

enum {
  CSS_BOX_VIEW,
  CSS_BOX_BORDER,
  CSS_BOX_STROKE,
  CSS_BOX_CONTENT,
  CSS_BOX_FILL,
  CSS_BOX_PADDING,
  CSS_BOX_MARGIN
};

enum { TEXT_SHADOWS = 3 };

typedef struct {
  uint32_t fill, stroke;
  float width;
  unsigned char fill_set,
      stroke_set; /* Unset follows currentColor, even on descendants. */
  unsigned short shadow_count;

  struct {
    short x, y, blur;
    unsigned short alpha;
    uint32_t color;
  } shadow[TEXT_SHADOWS]; /* the first one is on top */
} CssTextPaint;

typedef struct {
  const struct CssWidth *width_expression;
  float aspect_ratio;
  unsigned char margin_auto, html, inline_box, object_fit;
  unsigned char contain_size;     /* A picture's own size does not count. */
  signed char object_x, object_y; /* Percentage offset from center. */
  short margin[4];
  short padding[4];
  int width, height; /* Up to STYLE_SIZE_MAX. */
  short gap;
  unsigned long bg;
  unsigned long color;
  unsigned long border_color;
  unsigned int flags;
  float size;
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
  unsigned char user_select;    /* USER_SELECT_*; inherited. */
  unsigned char writing_mode, text_direction; /* Computed logical axes. */
  unsigned char unicode_bidi;                 /* UNICODE_BIDI_* */
  unsigned char overflow_x, overflow_y;
  unsigned char scrollbar_width;   /* SCROLLBAR_* */
  unsigned char scrollbar_colored; /* scrollbar-color names the thumb and the track */
  unsigned char scrollbar_alpha[2];
  unsigned scrollbar_color[2]; /* 0xRRGGBB of the thumb and the track */
  short outline, outline_offset;
  unsigned long outline_color;
  unsigned char radius;
  unsigned char border;
  float line_height, letter_spacing;
  /* A multiple of the font size, or a fixed height. LINE_HEIGHT_PERCENT is a multiple
   * that the computed style makes a fixed height. */
  unsigned char line_height_relative, text_align; /* TEXT_ALIGN_* */
  unsigned char white_space, text_overflow, overflow_wrap, word_break;
  unsigned char balanced;  /* text-wrap-style: balance */
  unsigned char paragraph; /* PARAGRAPH_ bits of a text that is set as on Android. */
  short min_height, max_height;
  BoxShadows shadows;
  unsigned long accent;
  unsigned char native_appearance;
  unsigned char touch_action; /* TOUCH_* or combined pan and zoom permissions. */
  const struct CssGradient *background_gradient;
  const struct CssMotionSpec *motion;
  const struct CssAnimationFrames *animation_frames;
  unsigned long long animation_important;
  float opacity;
  unsigned char opacity_set;
  /* Runtime CSS edges; legacy serialized uniform-border fields stay unchanged. */
  unsigned char edge_width[4], edge_width_set, edge_color_set;
  unsigned long edge_color[4];
  /* Out-of-flow positioning. inset holds top, right, bottom, left; the mode
   * byte distinguishes auto from pixels and percentages. */
  unsigned char position;
  short inset[4];
  unsigned char inset_mode[4];
  short z_index;
  unsigned char z_index_set;
  /* Flex item placement: row/column gaps, per-item cross alignment and
   * visual order. Zero values mean the defaults (no wrap, auto align). */
  short row_gap, column_gap;
  unsigned char wrap;
  unsigned char align_self;
  unsigned char align_content;
  short order;
  /* Text presentation and painting gates. */
  unsigned char text_transform;
  unsigned char visibility;
  unsigned char decoration;
  unsigned long decoration_color;
  unsigned char decoration_set;
  /* text-underline-offset, inherited: UNDERLINE_OFFSET_* says whether the value is
   * pixels or a multiple of the font size. */
  float underline_offset;
  unsigned char underline_offset_mode;
  /* Grid placement: interned track lists and per-item lines (auto = 0). */
  const struct CssGridTracks *grid_columns, *grid_rows;
  const struct CssGridTracks *grid_auto_columns, *grid_auto_rows;
  unsigned char grid_flow;
  short grid_column[2], grid_row[2];
  unsigned char justify_items, justify_self;
  CssBorder border_css;
  CssBackground background_css;
  unsigned char decoration_color_set;
  CssOutline outline_css;
  CssShadowValues shadow_css;
  /* Paint transform and basic-shape clip. The matrix holds CSS column
   * order a b c d e f, so x' = a x + c y + e and y' = b x + d y + f.
   * Origin and circle fields keep their unit mode: zero means the CSS
   * default (50%), one pixels and two a percentage of the reference box. */
  unsigned char transform_set, transform_box;
  float transform[6];
  /* Two columns map percentages of box width and height into x and y. */
  float translate_percent[4];
  /* The translate, rotate and scale properties: x and y pixels, degrees, x and y
   * factors. INDIVIDUAL_* bits say which are set; they apply before transform. */
  float individual[5];
  unsigned char individual_set;
  unsigned char origin_x_mode, origin_y_mode;
  float origin_x, origin_y;
  /* CSS 2 rect() offsets in border-box coordinates. Bit 4 distinguishes
   * rect(auto,auto,auto,auto) from no clip. Low bits mark explicit edges. */
  unsigned char clip_rect;
  short clip_edge[4];
  CssClipPath clip_path;
  /* Runtime list presentation; serialized legacy style fields stay unchanged. */
  unsigned char list_type, list_position;
  unsigned char field_sizing;
  unsigned char border_collapse;
  float word_spacing;
  const char *background_image;
  unsigned long fill;
  unsigned char fill_set;
  unsigned char box_sizing;
  unsigned char color_scheme;
  unsigned short line_clamp; /* how many lines a block shows, or 0 for all */
  unsigned char clamp_kind, old_box, old_vertical, flow_root;
  /* The font that text in the element has: its own, that of its kind of element or
   * an ancestor's. Zero size in a style that no element has. */
  float text_size;
  unsigned char text_font, text_weight, text_italic;
  /* Axes and features of a font, see css/font.h, and its family without them. */
  unsigned char font_setting, text_family;
  /* The size comes from px or rem, and the family is monospace alone: see css_page. */
  unsigned char size_fixed, monospace;
  CssTextPaint text_paint;
  const struct AppFilter *filter;
  unsigned char blend, isolated; /* A BLEND_ mode of ui/effect.h, or 0. */
} Style;

static inline unsigned long style_text_fill(const Style *style, unsigned long color) {
  return style->text_paint.fill_set ? style->text_paint.fill : color;
}

enum { LINE_HEIGHT_PERCENT = 2 };

enum {
  PARAGRAPH_ON = 1,
  PARAGRAPH_BARE = 2, /* Without the room the font wants around its letters. */
  PARAGRAPH_SIMPLE = 4,
  PARAGRAPH_HYPHENS = 8,
  PARAGRAPH_HYPHENS_FULL = 16,
  /* A line that is too long loses its beginning or its middle. */
  PARAGRAPH_HEAD = 32,
  PARAGRAPH_MIDDLE = 64
};

enum {
  LIST_DISC = 0,
  LIST_NONE,
  LIST_CIRCLE,
  LIST_SQUARE,
  LIST_DECIMAL,
  LIST_DECIMAL_LEADING_ZERO,
  LIST_LOWER_ALPHA,
  LIST_UPPER_ALPHA,
  LIST_LOWER_ROMAN,
  LIST_UPPER_ROMAN,
  LIST_DISCLOSURE_CLOSED,
  LIST_DISCLOSURE_OPEN
};

enum { DETAILS_CLOSED = 1, DETAILS_OPEN };

enum { OPENER_OWN = 1, OPENER_GIVEN };

enum { LIST_OUTSIDE = 0, LIST_INSIDE };

enum {
  TEXT_TRANSFORM_NONE = 0,
  TEXT_TRANSFORM_UPPERCASE,
  TEXT_TRANSFORM_LOWERCASE,
  TEXT_TRANSFORM_CAPITALIZE
};

enum { VISIBILITY_VISIBLE = 0, VISIBILITY_HIDDEN };

enum { UNDERLINE_OFFSET_AUTO = 0, UNDERLINE_OFFSET_PX, UNDERLINE_OFFSET_EM };

enum { INDIVIDUAL_TRANSLATE = 1, INDIVIDUAL_ROTATE = 2, INDIVIDUAL_SCALE = 4 };

/* The lines of a text, and above them the way they look. */
enum {
  DECORATION_UNDERLINE = 1,
  DECORATION_LINE_THROUGH = 2,
  DECORATION_OVERLINE = 1 << 5,
  DECORATION_LINES =
      DECORATION_UNDERLINE | DECORATION_LINE_THROUGH | DECORATION_OVERLINE,
  DECORATION_DOUBLE = 1 << 2,
  DECORATION_DOTTED = 2 << 2,
  DECORATION_DASHED = 3 << 2,
  DECORATION_WAVY = 4 << 2,
  DECORATION_STYLES = 7 << 2
};

enum {
  POSITION_STATIC = 0,
  POSITION_RELATIVE,
  POSITION_ABSOLUTE,
  POSITION_FIXED,
  POSITION_STICKY
};

enum {
  WHITE_SPACE_NORMAL,
  WHITE_SPACE_NOWRAP,
  WHITE_SPACE_PRE,
  WHITE_SPACE_PRE_WRAP,
  WHITE_SPACE_PRE_LINE
};

enum { TEXT_OVERFLOW_CLIP, TEXT_OVERFLOW_ELLIPSIS };

/* line-clamp ends the last line with an ellipsis. The older -webkit-line-clamp does it
 * too, but only in a box with an old display value and orientation, as in browsers. */
enum { CLAMP_ELLIPSIS, CLAMP_BARE, CLAMP_OLD };

enum { OVERFLOW_WRAP_NORMAL, OVERFLOW_WRAP_BREAK_WORD, OVERFLOW_WRAP_ANYWHERE };

enum { WORD_BREAK_NORMAL, WORD_BREAK_ALL, WORD_BREAK_KEEP_ALL, WORD_BREAK_WORD };

enum {
  OVERFLOW_VISIBLE,
  OVERFLOW_CLIP,
  OVERFLOW_INHERIT,
  OVERFLOW_HIDDEN,
  OVERFLOW_AUTO,
  OVERFLOW_SCROLL
};

enum { SCROLLBAR_AUTO, SCROLLBAR_NONE, SCROLLBAR_THIN };

enum { EVENT_ENTRY = 0xFFFF };

enum {
#ifdef __EMSCRIPTEN__
  /* Tables of this length take all their memory at once in a browser. */
  BUNDLE_MAX_NODE = 8192,
#else
  /* Native working scenes use the complete child-index range. A supported
   * 480 by 120 terminal can have a distinct styled span in every cell. */
  BUNDLE_MAX_NODE = 65536,
#endif
  BUNDLE_MAX_SEM = 16,
  BUNDLE_MAX_DEPTH = 64,
  BUNDLE_MAX_STYLE = BUNDLE_MAX_NODE,
};

#endif
