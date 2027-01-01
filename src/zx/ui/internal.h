#ifndef ZIRAN_ZX_UI_INTERNAL_H
#define ZIRAN_ZX_UI_INTERNAL_H

/* Private to the optional native UI adapter. ZX execution includes none of this. */
#include "../ui.h"
#include "../frames.h"
#include "../../bundle_internal.h"
#include "../../elements.h"
#include "../../platform.h"
#include "../../ui/css/css.h"
#include "../../ui/text_input.h"
#include "../../ui/select.h"
#include "../../ui/choice.h"
#include "../../ui/range.h"
#include "../../ui/fields.h"
#include "../../ui/bounds.h"
#include "../../ui/dialog.h"
#include "../../ui/popover.h"
#include "../../ui/pointer.h"
#include "../../ui/tree.h"
#include "../../ui/scroll.h"

typedef struct {
  int active, snapping, vertical, x, y, end_x, end_y, from, to;
  double started, duration;
  AppFollow follow;
  int tracking;
} PageGesture;

/* A frame callback can move an element without styling it again. Its values stay
 * in force until the element is built anew. */
typedef struct {
  unsigned char moved, faded, transform_set;
  float transform[6], percent[4], opacity;
} FrameStyle;

typedef struct {
  Bundle *bundle;
  ZxRuntime *runtime;
  ZxValue events;
  ZxUiFrames frames;
  PlatformWindowOptions window_options;
  int window_state; /* PlatformState bits. */
  int close_event, close_requested, close_accepted;
  int several_windows; /* Another start of the app opens a window of its own. */
  int measures_text;   /* The platform is open, so its fonts can be asked. */
  size_t stylesheet_count;

  TextInput editor;
  TextRun *editor_runs;
  unsigned key_window;

  struct {
    unsigned serial;
    char *id;
    int caret;
  } window_inputs[APP_PANELS + 1];

  char *focused_input, *pending_focus, *paste_target, *editor_display, *editor_compose;
  int selecting, editor_scroll, editor_scroll_y, editor_told_x, editor_told_y,
      editor_upstream, editor_preferred_x;
  int selection_valid, selection_anchor, selection_caret;
  double editor_refresh_at;
  size_t editor_lines;  /* Lines in the last painted editor. */
  int editor_text_only; /* The last input handler only stored the new text. */
  /* A handler fired outside the input path left state dirty; the next frame
   * must rebuild before the host may go idle. */
  int refresh_pending;
  int frame_timing; /* opt-in frame diagnostics */
  int hidden;       /* the page is in the background: nothing is drawn */
  int preparing;    /* a page is built that nobody sees yet */
  int interrupted;  /* somebody touched the window meanwhile: leave that page */
  double frame_interval, visible_rebuild_ms;
  double frame_phase; /* when the display last took a picture, or 0: see zx_ui_run */
  double paint_at;    /* most recent retained animation update */
  double pointer_at;  /* the latest press or release */
  int html_input;     /* web pages: focus, Escape and touch scrolling follow HTML */
  unsigned form_submission;
  unsigned selection_request_token;
  int selection_asked;
  int pending_caret, pending_caret_valid, pending_caret_token;

  SelectMenu dropdown;
  ChoiceState choices;
  RangeState ranges;
  FieldState fields;
  UiBounds measurements;
  DialogState dialogs;
  PopoverState popovers;
  UiPointer pointer;
  UiScroll scrolling;
  struct PendingScroll *pending_scrolls;
  const char *pointer_type;
  int pointer_button;
  int press_style_pending;
  double press_style_at;
  unsigned long press_style_revision;

  enum { BACKDROP_IDLE, BACKDROP_HELD, BACKDROP_CANCELLED } backdrop;

  PageGesture page;
  AppFollow press_finger;
  ZxPagePreloads *page_preloads;

  int scroll_y, scroll_max, viewport_w, viewport_h, reveal_focus;
  int document_paints; /* Only the document moves, leaving overlays in place. */
  char *document_id;

  /* The latest frame, and the moment the finished scene shows. */
  double frame_time, scene_time;
} ZxUiState;

/* The size of a window that states none. */
enum { DEFAULT_WIDTH = 400, DEFAULT_HEIGHT = 300 };

extern ZxUiState zx_ui;
extern CssFontFace zx_ui_font_face;
int zx_ui_is_site(void);
int zx_ui_site_resource(const char *base, const char *url, CssResource *out);
int zx_ui_page_frame(double time);
int zx_ui_pan_frame(double time);
int zx_ui_panning(void);
int zx_ui_edge_active(const char *id);
void zx_ui_pan_stop(const ScrollBox *);
/* Draws the contents of a box at PLACE before the program hears of it, if the last
 * picture will do. Returns 0 if not. The other one tells the program. */
int zx_ui_scroll_first(ScrollBox *, int down, int place);
int zx_ui_scroll_tell(void);
/* Set to 1 around a movement to draw it before the program hears of it. Then it is 2,
 * and zx_ui_scroll_tell has to follow. */
extern int zx_ui_draw_first;
void zx_ui_pan_reset(void);
void zx_ui_pan_dispose(void);
/* Moves BOX to GOAL in the time and the way of an animated scrollTo on Android. INT_MAX
 * stands for the end of its contents. */
void zx_ui_pan_move(ScrollBox *, int down, int goal);
/* Moves boxes to the place that their rules newly ask for. */
void zx_ui_scroll_start(void);
/* Whether the rules leave out this report of a moved box. */
int zx_ui_scroll_silent(ScrollBox *, double now);
/* A box whose rules say so keeps its first row in sight in place: note it before a new
 * tree, and move the box after the layout. Returns whether it moved. */
void zx_ui_scroll_note(void);
int zx_ui_scroll_hold(ScrollBox *);
/* Tells the elements around the element with the focus that it goes. */
void zx_ui_focus_leaves(void);
/* A contact begins, before the press that it may be. TYPE has to outlive it. */
void zx_ui_touch_begin(int x, int y, const char *type);
/* Asks the elements around a contact which one answers to it, before it presses. */
void zx_ui_respond(int phase, int x, int y);
/* Whether the element that answers to the contact keeps it from a list. */
int zx_ui_responder_holds(void);
int zx_ui_gives_way(const Node *node);
/* Sets the place of a box along one axis, tells of it and draws it. */
int zx_ui_scroll_box(ScrollBox *, int down, int place);
/* Puts the light at the ends of contents into the scene. */
void zx_ui_place_glow(App *);
/* Puts the bars of moving lists into the scene. */
void zx_ui_place_bars(App *);

/* Which bars show: none, Android's (1) or Chrome's on the desktop, DARK or not. */
enum { ZX_UI_DESK_BARS = 2 };

/* The pointer presses a desktop bar, drags its thumb and lets go. Each returns whether
 * a bar took it. */
int zx_ui_bar_press(int x, int y);
int zx_ui_bar_drag(int x, int y);
int zx_ui_bar_release(void);
void zx_ui_place_fades(App *);
/* Whether a finger on an element moves something along one axis. */
int zx_ui_pan_dragging(void);
int zx_ui_pan_takes(int index, int vertical);
/* Moves what a finger holds, BOX or whatever is under it. Returns whether a wheel
 * handler took it. */
int zx_ui_pan_by(int x, int y, const ScrollBox *);
/* Returns ZX_UI_UNCHANGED, ZX_UI_PIXELS or ZX_UI_CHANGED. */
int zx_ui_scroll_target(int hit, int x, int y, int px, int py, int handled);
/* A step of the wheel at TIME, X across and Y down, which Shift turns across, moves its
 * box at once: the program hears of it, and it is drawn with the next frame or by
 * zx_ui_wheel_show. A step that GLIDES is a notch: the program hears of it at TIME, and
 * the frames from then on move the box. Steps within 100 ms of each other move the box
 * that the first one chose. */
void zx_ui_wheel_turn(int x, int y, int glides, double time);
/* End the current gesture when the input surface changes. */
void zx_ui_wheel_cancel(void);
/* Moves a gliding notch on to TIME. */
void zx_ui_wheel_glide(double time);
int zx_ui_wheel_glides(void);
int zx_ui_wheel_waits(void);
int zx_ui_wheel_show(void);
ZxValue zx_ui_scroll_payload(const ScrollBox *);
/* Selecting text that user-select allows. */
void zx_ui_text_press(int hit, int x, int y);
void zx_ui_text_drag(int x, int y);
void zx_ui_text_release(void);
int zx_ui_text_key(unsigned long key);
#ifdef PLATFORM_MENUS
/* The menus that a right click at X and Y gives: that of the focused field, and that of
 * the selection or of the text of element HIT. */
void zx_ui_input_menu(int x, int y);
void zx_ui_text_menu(int hit, int x, int y);
#endif
/* A finger tapped at X and Y: the selection goes, unless this ends the long press that
 * made it. In a React Native program only a tap on a text does that, as on Android. */
void zx_ui_text_tap(int x, int y);
int zx_ui_dispatch_click(int index, int x, int y, int detail);
int zx_ui_dispatch_context_menu(int index, int x, int y, int touch);
ZxValue zx_ui_pointer_packet(int x, int y, int button, const char *type);
/* Tells where a point of the window lies in the box of a node. */
ZxValue zx_ui_node_box(const Node *node, int x, int y);
/* The properties of the element behind a node. Events hold those of the element that
 * the host found as `element` and those of the one that listens as `listener`. */
ZxValue zx_ui_element_props(int index);
void zx_ui_name_element(ZxValue packet, const char *name, int index);
void zx_ui_offset(ZxValue packet, const char *const names[2], int node, int x, int y);
int zx_ui_pointer_hover(int target, int moving, int *invoked);

/* Property conversion and node metadata. */
typedef struct {
  const char *name;
  int key;
} ZxUiField;

typedef struct {
  uint32_t buckets[128];
  int ready;
} ZxUiFieldIndex;

typedef struct {
  size_t next, length;
  uint32_t mask;
} ZxUiFields;

const ZxUiField *zx_ui_next_field(ZxUiFields *cursor, ZxValue props,
                                  ZxUiFieldIndex *index, const ZxUiField *fields,
                                  size_t count);
ZxValue zx_ui_get(ZxValue value, const char *key);
/* Counts what a build reads that its elements do not hold themselves. */
extern unsigned long zx_ui_reads;
ZxValue zx_ui_evaluate(ZxValue value);
void zx_ui_evaluations_open(void);
void zx_ui_evaluations_close(void);
size_t zx_ui_evaluations_enter(void);
void zx_ui_evaluations_leave(size_t previous);
int zx_ui_numeric(ZxValue props, const char *name, int initial);
char *zx_ui_text_value(ZxValue value);
unsigned long zx_ui_color(ZxValue value, unsigned long initial);
void zx_ui_sem(Node *node, int key, ZxValue value);
void zx_ui_semantics(Node *node, ZxValue props);
const char *zx_ui_node_string(const Node *node, int key);
int zx_ui_node_flag(const Node *node, int key);
int zx_ui_key_is(ZxValue key, const char *name);
int zx_ui_tag(ZxValue name);
void zx_ui_svg_properties(Node *node, const char *name, ZxValue props);
void zx_ui_image_properties(Node *node, ZxValue props);
int zx_ui_image_resource(ZxValue source, AppImage *image);
void zx_ui_scene3d_properties(Node *node, const char *name, ZxValue props, int reuse);
void zx_ui_bind_events(Node *node, ZxValue props, int index);

ZxValue zx_ui_pinch_handler(void);
void zx_ui_pinch_reconcile(ZxValue handler, int closing);

/* Reactive tree lifetime. */
void zx_ui_tree_clear(void);
void zx_ui_tree_release(void);
/* Gives memory to the tables of the first COUNT elements, or ends the program:
 * out of memory. */
void zx_ui_tree_fit(int count);

/* Addresses for a table of SIZE bytes, or NULL. Only zx_ui_commit gives them
 * memory, which reads as zero, so a table is charged for what it holds: Windows
 * charges a process for all the memory it was given, used or not. An entry
 * written without memory faults on every system but the web, whose tables have
 * memory at once. */
void *zx_ui_reserve(size_t size);
/* Gives memory to the bytes from FROM up to TO of a reserved table; 0 when
 * there is none. */
int zx_ui_commit(void *from, void *to);
void zx_ui_release(void *table, size_t size);
int zx_ui_text_frame(int index, ZxValue result);
int zx_ui_scroll_frame(int index, ZxValue result);
int zx_ui_present_scroll_frame(void);
void zx_ui_scroll_asked(int layout);
void zx_ui_tree_refresh(void);
void zx_ui_tree_build(int remeasure);
int zx_ui_tree_building(void);
/* Runs or forgets the scroll commands that waited for the tree. */
void zx_ui_scroll_pending(int apply);
void zx_ui_invalidate_regions(int index);
int zx_ui_scene3d_frame(int index, ZxValue result);
int zx_ui_refresh_targets(ZxValue targets);
void zx_ui_update_targets(void);
int zx_ui_bindings_frame(int index, ZxValue result);
/* Moves or fades one element in the finished scene, without layout if possible. */
int zx_ui_transform_frame(int index, ZxValue result);
/* Read a transform and an opacity. Returns 0 without either. */
double zx_ui_display_frame(double after, double tick);
int zx_ui_frame_style(ZxValue source, FrameStyle *out);

/* Where moving elements will be next. SOURCE gives all places in "ahead" or adds
 * later ones in "aheadMore"; "aheadOwners" has a bit for each value that drives it,
 * which platform_hold can stop. Without places the element has none. Returns whether
 * it had or has any. */
int zx_ui_ahead_read(int index, ZxValue source);
void zx_ui_ahead_rebuild(void);
void zx_ui_ahead_keep(int previous, int index);
void zx_ui_ahead_publish(App *scene);
/* The contents that glide on from the moment of the scene. Returns how many. */
int zx_ui_pan_ahead(const AppSlide **slides);
/* Moves gliding contents to where the person saw them at TIME. */
void zx_ui_pan_seen(double time);
void zx_ui_ahead_touch(double time);
void zx_ui_ahead_dispose(void);
/* Hand the finished scene to the window. */
void zx_ui_redraw(void);
/* Builds what VIEW shows without showing it, so that its first visit finds styles,
 * texts and pictures ready. VIEW returns the function that goes back; it hears whether
 * the page was finished. Returns 0, without calling VIEW, soon after a touch and when
 * the window holds something a second build could lose. */
int zx_ui_build_ahead(ZxValue view, double time);
/* Whether the page built ahead has to make way for input. */
int zx_ui_interrupted(void);
/* Host element handles: refs, lookups, view transitions and image errors.
 * Refs detach at the start of the build that drops them, so a replacement
 * cleans up before the next attach runs. */
void zx_ui_refs_begin(void);
void zx_ui_refs_refresh(int id);
void zx_ui_refs_end(void);
void zx_ui_ref_attach(int id, ZxValue ref);
void zx_ui_transition_watch(int id, ZxValue handler, ZxValue name);
void zx_ui_view_transition_begin(ZxValue types);
int zx_ui_view_transition_end(ZxValue types);
ZxValue zx_ui_active_element(void);
int zx_ui_notify_scroll(int index);
ZxValue zx_ui_lookup_element(ZxRuntime *r, const char *query, int by_id);
void zx_ui_dispatch_image_errors(void);

typedef enum { ZX_RESTYLE_REBUILD, ZX_RESTYLE_SAME, ZX_RESTYLE_CHANGED } ZxRestyle;

ZxRestyle zx_ui_tree_restyle(int keep_scene);
void zx_ui_update_pointer(void);
void zx_ui_update_pan(void);
void zx_ui_present_page(Node *node);
void zx_ui_update_frame(double time, int refresh);
void zx_ui_motion_refresh(double time);
void zx_ui_motion_restyle(double time);
void zx_ui_motion_apply_edits(double time);
void zx_ui_motion_invalidate(int index);
int zx_ui_motion_restore_needed(int index);
int zx_ui_motion_sample(double time);
int zx_ui_motion_pending(void);
void zx_ui_motion_dispose(void);

/* Text editing and editor scene construction. */
Node *zx_ui_input_node(void);
const CssNode *zx_ui_css_node(int index);
const Style *zx_ui_document_style(int body);
unsigned zx_ui_node_window(int index);
int zx_ui_route_key(unsigned serial);
void zx_ui_input_focus(int index);
void zx_ui_input_focus_at(int index, int caret);
void zx_ui_input_selection(Node *node);
void zx_ui_input_asked(void);
void zx_ui_input_insert(const char *typed);
int zx_ui_input_key(unsigned long key, const char *typed);
void zx_ui_input_position(const AppButton *button, int x, int y, int extend,
                          int clicks);
void zx_ui_input_paint(void);
void zx_ui_input_follow(void);
void zx_ui_input_reveal_line(Node *node, AppClip *box);

/* Shared control actions used by keyboard and pointer input. */
void zx_ui_select_commit(int option);
/* The choices of the focused list of several changed. */
void zx_ui_select_picked(void);
SelectMode zx_ui_select_mode(void);
int zx_ui_choice_activate(Node *node);
/* zx_ui_activate for a click on a label: the focus it moves shows no ring. */
int zx_ui_activate_pointer(int index);
int zx_ui_dismiss_dialog(int beside);
/* Opens or closes the details element of a summary; 0 for other elements. */
int zx_ui_unfold(int index);
int zx_ui_form_button(int index);
int zx_ui_form_submit(int index);
void zx_ui_range_publish(Node *node, double value, int input, int change);
int zx_ui_wheel(int x, int y, int hit);
void zx_ui_scroll_page(int direction);
void zx_ui_popover_outside(int x, int y);

#endif
