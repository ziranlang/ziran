#ifndef APP_H
#define APP_H
#include <stddef.h>

#define MAX_TEXT 1024
#define MAX_BUTTON 512
#define MAX_RECT 2048
#define MAX_IMAGE 512

typedef struct AppImage {
    const unsigned char *bytes;
    size_t length;
    const char *mime;
    int resource;
    int tinted;
    unsigned long tint;
    int sx, sy, sw, sh;
    int x, y, w, h;
} AppImage;

typedef struct AppText {
    char *text;
    int x, y, size;
    int font;
    unsigned char weight, italic;
    unsigned long color;
    int clip_x, clip_y, clip_w, clip_h, password;
} AppText;

typedef struct AppButton {
    int x, y, w, h;
    int size;
    int font;
    unsigned char weight, italic;
    unsigned long color;
    char *label;
    int event;
    int arg;
    unsigned char radius;
    unsigned char border;
    unsigned long border_color;
    void *owner;
    unsigned char kind; /* 0 click, 1 drag-start, 2 drop, 3 input focus */
    int iter;
} AppButton;

typedef struct AppRect {
    int x, y, w, h;
    unsigned long color;
    unsigned char radius;
    unsigned char border;
    unsigned long border_color;
} AppRect;

typedef struct App {
    char *title;
    int w, h;
    unsigned long bg;
    int ntext;
    AppText text[MAX_TEXT];
    int nbutton;
    AppButton button[MAX_BUTTON];
    int nrect;
    AppRect rect[MAX_RECT];
    int nimage;
    AppImage image[MAX_IMAGE];
    int nfontstacks;
    int fontstack_len[64];
    char fontstacks[64][8][64];
    struct {
        int visible, x, y, w, h, size, font, weight, italic, scroll;
        const char *text;
        size_t cursor, anchor;
        unsigned long bg;
    } editor;
} App;

#endif
