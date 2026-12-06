#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "platform/font8x8.h"
#include "../../platform.h"
#include "platform/android/platform.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ziran", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "ziran", __VA_ARGS__)

static struct android_app *app_state;
static ANativeWindow *window;
static int scene_w = 320;
static int scene_h = 200;
static int scene_scale = 1;
static int off_x;
static int off_y;
static int buf_w;
static int buf_h;
static int poll_events;
static int click_x;
static int click_y;

static int text_scale(int size) {
    if (size <= 10) return 1;
    if (size <= 18) return 2;
    if (size <= 28) return 3;
    return 4;
}

int platform_text_width(int font, int size, int weight, int italic,
                        const char *s) {
    (void)font;
    (void)weight;
    (void)italic;
    return (int)strlen(s) * 8 * text_scale(size);
}

int platform_text_height(int font, int size, int weight, int italic) {
    (void)font;
    (void)weight;
    (void)italic;
    return 8 * text_scale(size);
}

static uint32_t pixel(unsigned long rgb) {
    uint32_t r = (rgb >> 16) & 0xFF;
    uint32_t g = (rgb >> 8) & 0xFF;
    uint32_t b = rgb & 0xFF;

    return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static void fill_rect(uint32_t *p, int stride, int x, int y, int w, int h,
                      uint32_t color) {
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > buf_w) w = buf_w - x;
    if (y + h > buf_h) h = buf_h - y;
    if (w <= 0 || h <= 0) return;

    for (int row = 0; row < h; row++) {
        uint32_t *line = p + (size_t)(y + row) * (size_t)stride + (size_t)x;
        for (int col = 0; col < w; col++) line[col] = color;
    }
}

static int round_inset(int row, int h, int r) {
    int dy;
    int dx;

    if (r <= 0) return 0;
    if (row < r) dy = r - 1 - row;
    else if (row >= h - r) dy = row - (h - r);
    else return 0;
    dx = r - (int)sqrt((double)(r * r - dy * dy));
    return dx < 0 ? 0 : dx;
}

static void fill_round_rect(uint32_t *p, int stride, int x, int y, int w, int h,
                            int radius, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (radius <= 0) {
        fill_rect(p, stride, x, y, w, h, color);
        return;
    }
    for (int row = 0; row < h; row++) {
        int inset = round_inset(row, h, radius);
        fill_rect(p, stride, x + inset, y + row, w - 2 * inset, 1, color);
    }
}

static void stroke_round_rect(uint32_t *p, int stride, int x, int y, int w,
                              int h, int radius, int thickness,
                              uint32_t color) {
    if (w <= 0 || h <= 0 || thickness <= 0) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (thickness > w) thickness = w;
    if (thickness > h) thickness = h;
    for (int row = 0; row < h; row++) {
        int inset = round_inset(row, h, radius);
        if (row < thickness || row >= h - thickness) {
            fill_rect(p, stride, x + inset, y + row, w - 2 * inset, 1, color);
        } else {
            fill_rect(p, stride, x + inset, y + row, thickness, 1, color);
            fill_rect(p, stride, x + w - inset - thickness, y + row,
                      thickness, 1, color);
        }
    }
}

static void draw_glyph(uint32_t *p, int stride, int x, int y, int px,
                       uint32_t color, unsigned char c) {
    const unsigned char *glyph;

    if (c < 32 || c > 127) c = '?';
    glyph = font8x8_basic[c];
    for (int row = 0; row < 8; row++) {
        unsigned char bits = glyph[row];
        for (int col = 0; col < 8; col++) {
            if (bits & (1u << col))
                fill_rect(p, stride, x + col * px, y + row * px, px, px, color);
        }
    }
}

static void draw_text(uint32_t *p, int stride, int x, int y, int size,
                      unsigned long rgb, const char *s) {
    int px = text_scale(size) * scene_scale;
    uint32_t color = pixel(rgb);

    if (px < 1) px = 1;
    for (; *s; s++) {
        draw_glyph(p, stride, x, y, px, color, (unsigned char)*s);
        x += 8 * px;
    }
}

static void on_app_cmd(struct android_app *app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW:
        window = app->window;
        if (window &&
            ANativeWindow_setBuffersGeometry(window, 0, 0,
                                             WINDOW_FORMAT_RGBA_8888) != 0)
            LOGE("cannot set RGBA buffers");
        poll_events |= PlatformExpose;
        break;
    case APP_CMD_TERM_WINDOW:
        window = NULL;
        break;
    case APP_CMD_WINDOW_REDRAW_NEEDED:
    case APP_CMD_WINDOW_RESIZED:
    case APP_CMD_CONTENT_RECT_CHANGED:
    case APP_CMD_GAINED_FOCUS:
        poll_events |= PlatformExpose;
        break;
    case APP_CMD_DESTROY:
        poll_events |= PlatformQuit;
        break;
    default:
        break;
    }
}

static int32_t on_input(struct android_app *app, AInputEvent *event) {
    (void)app;

    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
        int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            float fx = AMotionEvent_getX(event, 0);
            float fy = AMotionEvent_getY(event, 0);
            click_x = ((int)fx - off_x) / scene_scale;
            click_y = ((int)fy - off_y) / scene_scale;
            poll_events |= PlatformClick;
        }
        return 1;
    }
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_DOWN &&
            AKeyEvent_getKeyCode(event) == AKEYCODE_BACK) {
            poll_events |= PlatformQuit;
            return 1;
        }
    }
    return 0;
}

void platform_android_set_app(struct android_app *app) {
    app_state = app;
    app->onAppCmd = on_app_cmd;
    app->onInputEvent = on_input;
}

void platform_android_a11y_transform(int *scale, int *x, int *y) {
    if (scale) *scale = scene_scale;
    if (x) *x = off_x;
    if (y) *y = off_y;
}

int platform_open(const App *a) {
    scene_w = a->w > 0 ? a->w : 1;
    scene_h = a->h > 0 ? a->h : 1;
    window = app_state ? app_state->window : NULL;
    if (window)
        ANativeWindow_setBuffersGeometry(window, 0, 0,
                                         WINDOW_FORMAT_RGBA_8888);
    return 1;
}

int platform_apply(const App *a) {
    (void)a;
    return 0;
}

void platform_redraw(const App *a) {
    ANativeWindow_Buffer buf;
    uint32_t *p;
    int stride;

    if (!window) return;
    if (ANativeWindow_lock(window, &buf, NULL) != 0) return;
    if (buf.format != WINDOW_FORMAT_RGBA_8888 &&
        buf.format != WINDOW_FORMAT_RGBX_8888) {
        LOGE("unsupported window format %d", buf.format);
        ANativeWindow_unlockAndPost(window);
        return;
    }
    if (!buf.bits || buf.width <= 0 || buf.height <= 0) {
        ANativeWindow_unlockAndPost(window);
        return;
    }

    p = buf.bits;
    stride = buf.stride;
    buf_w = buf.width;
    buf_h = buf.height;
    scene_scale = buf_w / scene_w;
    {
        int sy = buf_h / scene_h;
        if (sy < scene_scale) scene_scale = sy;
    }
    if (scene_scale < 1) scene_scale = 1;
    off_x = (buf_w - scene_w * scene_scale) / 2;
    off_y = (buf_h - scene_h * scene_scale) / 2;

    fill_rect(p, stride, 0, 0, buf_w, buf_h, pixel(a->bg));

    for (int i = 0; i < a->nrect; i++) {
        const AppRect *r = &a->rect[i];
        int radius = r->radius * scene_scale;
        int border = r->border * scene_scale;
        int x = off_x + r->x * scene_scale;
        int y = off_y + r->y * scene_scale;
        int w = r->w * scene_scale;
        int h = r->h * scene_scale;
        if (r->color)
            fill_round_rect(p, stride, x, y, w, h, radius, pixel(r->color));
        if (border)
            stroke_round_rect(p, stride, x, y, w, h, radius, border,
                              pixel(r->border_color));
    }
    for (int i = 0; i < a->ntext; i++) {
        const AppText *t = &a->text[i];
        draw_text(p, stride, off_x + t->x * scene_scale,
                  off_y + t->y * scene_scale, t->size, t->color, t->text);
    }
    for (int i = 0; i < a->nbutton; i++) {
        const AppButton *b = &a->button[i];
        int bw = b->w * scene_scale;
        int bh = b->h * scene_scale;
        int bx = off_x + b->x * scene_scale;
        int by = off_y + b->y * scene_scale;
        int radius = b->radius * scene_scale;
        int border = b->border * scene_scale;

        fill_round_rect(p, stride, bx, by, bw, bh, radius, pixel(b->color));
        if (border)
            stroke_round_rect(p, stride, bx, by, bw, bh, radius, border,
                              pixel(b->border_color));
        if (b->label) {
            int px = text_scale(b->size) * scene_scale;
            int tw = (int)strlen(b->label) * 8 * px;
            int th = 8 * px;
            draw_text(p, stride, bx + (bw - tw) / 2, by + (bh - th) / 2,
                      b->size, 0xFFFFFF, b->label);
        }
    }
    ANativeWindow_unlockAndPost(window);
}

int platform_poll(int timeout_ms, int *x, int *y) {
    poll_events = 0;
    if (!app_state) return 0;

    for (;;) {
        int events = 0;
        int ident = ALooper_pollOnce(poll_events ? 0 : timeout_ms, NULL,
                                     &events, NULL);
        if (ident == ALOOPER_POLL_TIMEOUT) break;
        if (ident < 0) break;
        if (ident == LOOPER_ID_MAIN) {
            app_state->cmdPollSource.process(app_state,
                                             &app_state->cmdPollSource);
        } else if (ident == LOOPER_ID_INPUT) {
            app_state->inputPollSource.process(app_state,
                                               &app_state->inputPollSource);
        }
        if (poll_events) break;
        if (app_state->destroyRequested) {
            poll_events |= PlatformQuit;
            break;
        }
    }
    if (poll_events & PlatformClick) {
        if (x) *x = click_x;
        if (y) *y = click_y;
    }
    return poll_events;
}

void platform_close(void) {
    window = NULL;
    app_state = NULL;
}
