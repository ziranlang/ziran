#ifndef APP_H
#define APP_H

#define MAX_TEXT 1024
#define MAX_BUTTON 512
#define MAX_RECT 2048

typedef struct AppText {
    char *text;
    int x, y, size;
    int font;
    unsigned char weight, italic;
    unsigned long color;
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
    int nfontstacks;
    int fontstack_len[64];
    char fontstacks[64][8][64];
} App;

#endif
