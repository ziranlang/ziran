#ifndef ZIRAN_ZX_UI_H
#define ZIRAN_ZX_UI_H
#include "runtime.h"
void zx_ui_open(ZxRuntime *);
void zx_ui_update(void);
/* Lets a host fill its caches from a page that is not shown. */
struct App;
extern void (*zx_ui_prepared)(const struct App *);
/* Set by hosts with a separately draggable picture window. */
extern void (*zx_ui_picture_drag)(void);
/* Set by a host that can tell that input waits for the program. */
extern int (*zx_ui_input_waiting)(void);

/* Optional host request for the first paged view's immutable resource IDs. */
typedef struct {
  int ids[16], count;
} ZxPagePreloads;

void zx_ui_request_page_preloads(ZxPagePreloads *request);
unsigned long zx_ui_update_count(void);
/* -1 stops scheduling, 0 requests the next display frame, positive values
 * are the delay in milliseconds for unchanged polling callbacks. */
int zx_ui_frame_delay(int unchanged);
int zx_ui_frame_deadline_delay(void);

/* An image-only update leaves layout, focus and accessibility nodes intact. */
enum { ZX_UI_UNCHANGED, ZX_UI_CHANGED, ZX_UI_PIXELS };

int zx_ui_frame(double time);
void zx_ui_click(int x, int y);
void zx_ui_pointer_tap(int x, int y);
void zx_ui_context_menu(int x, int y);
/* The next press belongs to what the window showed at TIME, on the frame clock. */
void zx_ui_press_time(double time);
int zx_ui_pointer_down(int x, int y, const char *type);
/* The host schedules a frame for every captured finger. A lift before that
 * frame can then replace a pending style-only press. */
int zx_ui_touch_down_on_frame(int x, int y);

enum { TOUCH_START, TOUCH_MOVE, TOUCH_END, TOUCH_CANCEL };

/* Whether an element hears of the current contact. */
int zx_ui_touched(void);
void zx_ui_touch(int phase, int x, int y);
void zx_ui_press(int x, int y, const char *type);
void zx_ui_middle_press(int x, int y);
void zx_ui_middle_release(int x, int y);
void zx_ui_secondary_release(int x, int y);
void zx_ui_pointer_move(int x, int y);
void zx_ui_pointer_contacts(const float *points, int count, int changed, int phase);
void zx_ui_pointer_up(int x, int y, int cancelled);
void zx_ui_pointer_leave(void);
int zx_ui_activate(int index);
int zx_ui_range(int index, double value, int direction);
/* Moves the contents of an element by one view of it, forward or back. */
int zx_ui_scroll_view(int index, int direction);
void zx_ui_text(ZxValue);
void zx_ui_text_selection(ZxValue, int anchor, int caret);
void zx_ui_key(unsigned long key, const char *text);
int zx_ui_key_event(unsigned long key, const char *text);
/* A system editor calls this after an unconsumed Enter; textareas return false. */
int zx_ui_form_enter(void);
/* Explicit successful submission, after validation/authentication completes. */
void zx_ui_form_submitted(void);
unsigned zx_ui_form_submission(void);
/* System autofill uses the same validation and input event path as typing. */
int zx_ui_autofill(const char *id, ZxValue value);
int zx_ui_autofill_field(int index);
int zx_ui_dismiss(void);
int zx_ui_back(void);
void zx_ui_scroll(int pixels);
void zx_ui_scroll_delta(int x, int y);
/* A finger that an element holds has moved by DX and DY. Returns whether the element
 * gives it to the contents around it, which then scroll. */
int zx_ui_pointer_yield(int x, int y, int dx, int dy);
/* Contents show light at their ends, as on Android before 12. SCALE is the number of
 * display pixels in a pixel; zero shows none. */
void zx_ui_edge_glow(float scale);
/* The contents stretch there instead, as on Android since 12. */
void zx_ui_edge_stretch(int on);
/* Lists show a bar while they move, as on Android. DARK is the theme of the system. */
void zx_ui_scrollbars(int shown, int dark);
/* The number of display pixels in one pixel of the layout, 1 unless a host says so. */
void zx_ui_pan_density(float);
/* The next movement is that of the finger GESTURE, which then is at X and Y, in pixels
 * of the display. The window can go on with it while the program is busy. */
void zx_ui_pan_finger(int gesture, float x, float y);
/* How long turning a page and scrolling for the program take, as a part of the usual
 * time. Android has a setting for it. */
void zx_ui_motion_scale(float);
/* A finger drags the contents under it by this many pixels. */
void zx_ui_pan(int dx, int dy);
/* It lets go of them at this speed, in display pixels a second in the direction in
 * which they scroll. Below SLOWEST it rests. DENSITY is display pixels per pixel. */
void zx_ui_pan_end(double speed_x, double speed_y, double slowest, double density);
/* A finger touches the page. Returns whether it holds gliding contents, so that it is a
 * drag from the start and no press. */
int zx_ui_pan_touch(int x, int y);
/* A wheel turned by X and Y. Its handlers see both; without SCROLL nothing else
 * happens. Returns whether a handler took it. */
int zx_ui_wheel_delta(int x, int y, int scroll);
void zx_ui_scroll_input(int pixels);
/* Apply scroll state during a handler; the host refreshes after dispatch. */
int zx_ui_scroll_by(ZxRuntime *, int pixels);
int zx_ui_scroll_element_by(ZxRuntime *, const char *id, int pixels);
/* Moves an element's contents to a place. An axis without one stays where it is. */
int zx_ui_scroll_element_to(ZxRuntime *, const char *id, const int *x, const int *y);
/* The same in a visible motion. */
int zx_ui_scroll_element_glide(ZxRuntime *, const char *id, const int *x, const int *y);
void zx_ui_resize(int width, int height);
void zx_ui_selection(int anchor, int caret);
/* Selecting text with a finger, for hosts with handles and a menu of their own. A long
 * press at X and Y selects a word; returns 0 where no text can be selected. */
int zx_ui_text_hold(int x, int y);
/* The finger of that long press moves on and takes further words with it. */
void zx_ui_text_pull(int x, int y);
/* A finger moves the first or the LAST end by its handle, for the first time if TAKEN.
 */
void zx_ui_text_grip(int last, int x, int y, int taken);
/* For both ends: x, top and bottom of its line in the window, and 1 if it shows,
 * 0 before and 2 after what shows of its list.
 * Returns 0 without a selection. */
int zx_ui_text_ends(int places[8]);
void zx_ui_text_select_all(void);
void zx_ui_text_clear(void);
/* The selected text or NULL. Free it. */
char *zx_ui_text_selected(void);
/* Pending focus caret request for system editors: token changes on each request. */
void zx_ui_input_caret_request(int *token, int *caret);
void zx_ui_input_selection_request(int *token, int *anchor, int *caret);
const char *zx_ui_focused_input(void);
/* Each node above the platform editor, in scene order. Valid until relayout. */
size_t zx_ui_input_overlay_count(void);
int zx_ui_input_overlay(size_t index);
/* A queued native editor sync can run before the next scene rebuild. */
const char *zx_ui_pending_text(void);
const char *zx_ui_input_tag(void);
void zx_ui_close(void);
int zx_ui_run(ZxRuntime *);
/* Let modules read the window size before the window opens. They get the default size
 * first and the real one with the first frame. */
void zx_ui_prepare(ZxRuntime *);
/* The time in ms until the next script timer, or -1 without one. With RUN, one timer
 * that is due runs first and the result is 0. */
extern double (*zx_ui_timers)(ZxRuntime *, int run);
/* Give a runtime without an HTML document its script timers. */
void zx_ui_timers_install(ZxRuntime *);
#endif
