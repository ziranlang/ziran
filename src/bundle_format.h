#ifndef BUNDLE_FORMAT_H
#define BUNDLE_FORMAT_H

#define BUNDLE_MAGIC "TAO1"
#define BUNDLE_VERSION 1

enum {
    REC_WINDOW = 0x02,
    REC_ELEM = 0x03,
    REC_STATE = 0x05,
    REC_HANDLER = 0x06,
    REC_STYLE = 0x07,
    REC_END = 0xFF,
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
};

enum {
    STYLE_AUTO = 0,
    STYLE_PX = 1,
    STYLE_PERCENT = 2,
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

typedef struct {
    short margin[4];
    short padding[4];
    short width;
    short height;
    short gap;
    unsigned long bg;
    unsigned long color;
    unsigned long border_color;
    unsigned short flags;
    unsigned char size;
    unsigned char width_mode;
    unsigned char height_mode;
    unsigned char display;
    unsigned char direction;
    unsigned char justify;
    unsigned char align;
    unsigned char grow;
    unsigned char radius;
    unsigned char border;
} TaoStyle;

enum {
    OP_PUSH = 0x01,
    OP_LOAD = 0x02,
    OP_ADD = 0x03,
    OP_SUB = 0x04,
    OP_STORE = 0x05,
    OP_INC = 0x06,
    OP_PRINT = 0x07,
    OP_END = 0xFF,
};

enum {
    EVENT_ENTRY = 0xFF,
};

enum {
    BUNDLE_MAX_NODE = 256,
    BUNDLE_MAX_KIDS = 32,
    BUNDLE_MAX_STATE = 32,
    BUNDLE_MAX_HANDLERS = 32,
    BUNDLE_MAX_CODE = 256,
    BUNDLE_MAX_SLOTS = 16,
    BUNDLE_MAX_STR = 16384,
    BUNDLE_MAX_DEPTH = 64,
    BUNDLE_MAX_STYLE = 256,
};

#endif
