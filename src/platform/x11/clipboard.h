#ifndef ZIRAN_X11_CLIPBOARD_H
#define ZIRAN_X11_CLIPBOARD_H
#include <X11/Xlib.h>
void x11_clipboard_open(Display *, Window);
int x11_clipboard_event(const XEvent *);
void x11_clipboard_close(void);
void x11_call(void (*run)(void *), void *payload);
const char *x11_clipboard_pasted(void);
void x11_clipboard_requested(void);
const char *platform_clipboard_read_sync(void);
int platform_clipboard_write_html(const char *text, const char *html);
int platform_primary_write(const char *text);
const char *platform_primary_read_sync(void);
const char *platform_clipboard_paste(const char **data, size_t *length, int *format);
int platform_file_offer(const char *uris, const char *copied, int cut);
const char *platform_file_read(int *format);
int platform_file_drag(const char *uris);
void platform_file_enable_drops(void);
char *platform_file_drop(int *x, int *y);
/* Direct saves: the source names a file and writes it where the window says. */
void platform_file_enable_saves(void);
int platform_file_save(const char *uri);
/* Local intent: 0 copy, 1 move, 2 symbolic link. The text is a file name for 3, a
 * direct save that waits for platform_file_save, and 4, one that failed. */
char *platform_file_drop_kind(int *x, int *y, int *action);
char *platform_file_drop_action(int *x, int *y, int *move);
int x11_drag_own(const char *uris);
void x11_drag_clear(void);
const char *x11_drag_read(Time time);
#endif
