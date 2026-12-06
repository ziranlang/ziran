#ifndef APP_H
#define APP_H

#define MAX_TEXT 256
#define MAX_BUTTON 64
#define MAX_RECT 256

typedef struct AppText {
    char *text;
    int x, y, size;
    unsigned long color;
} AppText;

typedef struct AppButton {
    int x, y, w, h;
    int size;
    unsigned long color;
    char *label;
    int event;
    int arg;
    unsigned char radius;
    unsigned char border;
    unsigned long border_color;
    void *owner;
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
} App;

#endif
