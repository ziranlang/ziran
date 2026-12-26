/* Publish the native scene through the same ATK application as GTK file dialogs.
 * Only the UI thread touches ZX. ATK references can outlive a layout, so keep
 * owned snapshots and retire removed controls before releasing their parents. */
#include <gtk/gtk.h>
#include "access.h"
#include "../dpi.h"
#include "../../accessibility.h"
#include "../../zx/ui/internal.h"

typedef struct {
  AtkObject base;
  GPtrArray *children;
  AtkStateSet *states;
  char *key;
  int source, index, x, y, w, h, action;
} ZxAccessible;

typedef AtkObjectClass ZxAccessibleClass;
static void actions(AtkActionIface *iface);
static void component(AtkComponentIface *iface);
G_DEFINE_TYPE_WITH_CODE(ZxAccessible, zx_accessible, ATK_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(ATK_TYPE_ACTION, actions)
                            G_IMPLEMENT_INTERFACE(ATK_TYPE_COMPONENT, component))
typedef ZxAccessible ZxFrameAccessible;
typedef AtkObjectClass ZxFrameAccessibleClass;
G_DEFINE_TYPE_WITH_CODE(ZxFrameAccessible, zx_frame_accessible,
                        zx_accessible_get_type(),
                        G_IMPLEMENT_INTERFACE(ATK_TYPE_WINDOW, NULL))

static void zx_frame_accessible_init(ZxFrameAccessible *a) {
  a->source = -1;
}

static void zx_frame_accessible_class_init(ZxFrameAccessibleClass *c) {
  (void)c;
}

static int active;
static AtkObject *root;
static ZxAccessible *frame;
static int revision, focus;
static unsigned scale;
static int (*gtk_count)(AtkObject *);
static AtkObject *(*gtk_child)(AtkObject *, int);

/* Append the Xlib window after GTK's own top-levels, preserving their indices. */
static int root_count(AtkObject *o) {
  return gtk_count(o) + (o == root && frame);
}

static AtkObject *root_child(AtkObject *o, int i) {
  if (o == root && frame && i == gtk_count(o)) {
    return g_object_ref(ATK_OBJECT(frame));
  }
  return gtk_child(o, i);
}

static int count(AtkObject *o) {
  return ((ZxAccessible *)o)->children->len;
}

static AtkObject *child(AtkObject *o, int i) {
  if (i < 0 || i >= count(o)) {
    return NULL;
  }
  return g_object_ref(g_ptr_array_index(((ZxAccessible *)o)->children, i));
}

static int position(AtkObject *o) {
  return (ZxAccessible *)o == frame ? gtk_count(root) : ((ZxAccessible *)o)->index;
}

static AtkStateSet *states(AtkObject *o) {
  return g_object_ref(((ZxAccessible *)o)->states);
}

static void release(GObject *o) {
  ZxAccessible *a = (ZxAccessible *)o;
  g_ptr_array_unref(a->children);
  g_object_unref(a->states);
  g_free(a->key);
  G_OBJECT_CLASS(zx_accessible_parent_class)->finalize(o);
}

static void zx_accessible_init(ZxAccessible *a) {
  a->children = g_ptr_array_new_with_free_func(g_object_unref);
  a->states = atk_state_set_new();
}

static void zx_accessible_class_init(ZxAccessibleClass *c) {
  G_OBJECT_CLASS(c)->finalize = release;
  c->get_n_children = count;
  c->ref_child = child;
  c->ref_state_set = states;
  c->get_index_in_parent = position;
}

static int available(ZxAccessible *a) {
  return a->source >= 0 && revision == a11y_revision() &&
         atk_state_set_contains_state(a->states, ATK_STATE_ENABLED);
}

static int action_count(AtkAction *o) {
  return ((ZxAccessible *)o)->action;
}

static const char *action_name(AtkAction *o, int i) {
  return !i && action_count(o) ? "click" : NULL;
}

static gboolean activate(AtkAction *o, int i) {
  ZxAccessible *a = (ZxAccessible *)o;
  return !i && a->action && available(a) && zx_ui_activate(a->source);
}

static void actions(AtkActionIface *iface) {
  iface->get_n_actions = action_count;
  iface->get_name = action_name;
  iface->do_action = activate;
}

static gboolean grab(AtkComponent *o) {
  ZxAccessible *a = (ZxAccessible *)o;
  if (!available(a) || !atk_state_set_contains_state(a->states, ATK_STATE_FOCUSABLE) ||
      !ui_dialog_allows(zx_ui.bundle, a->source)) {
    return FALSE;
  }
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, a->source, 1);
  zx_ui_input_focus(a->base.role == ATK_ROLE_ENTRY ? a->source : -1);
  zx_ui.reveal_focus = 1;
  zx_ui_update();
  return TRUE;
}

static void extents(AtkComponent *o, int *x, int *y, int *w, int *h,
                    AtkCoordType type) {
  ZxAccessible *a = (ZxAccessible *)o;
  *x = *y = 0;
  if (type == ATK_XY_SCREEN && frame) {
    x11_access_origin(x, y);
  }
  if (type == ATK_XY_PARENT && a->base.accessible_parent &&
      a->base.accessible_parent != root) {
    ZxAccessible *p = (ZxAccessible *)a->base.accessible_parent;
    *x = -p->x;
    *y = -p->y;
  }
  *x += a->x;
  *y += a->y;
  *w = a->w;
  *h = a->h;
}

static void component(AtkComponentIface *iface) {
  iface->grab_focus = grab;
  iface->get_extents = extents;
}

static AtkRole role(const A11yNode *n) {
  static const struct {
    const char *name;
    AtkRole role;
  } roles[] = {{"window", ATK_ROLE_FRAME},
               {"button", ATK_ROLE_PUSH_BUTTON},
               {"textbox", ATK_ROLE_ENTRY},
               {"checkbox", ATK_ROLE_CHECK_BOX},
               {"switch", ATK_ROLE_TOGGLE_BUTTON},
               {"radio", ATK_ROLE_RADIO_BUTTON},
               {"link", ATK_ROLE_LINK},
               {"label", ATK_ROLE_LABEL},
               {"image", ATK_ROLE_IMAGE},
               {"img", ATK_ROLE_IMAGE},
               {"heading", ATK_ROLE_HEADING},
               {"list", ATK_ROLE_LIST},
               {"listitem", ATK_ROLE_LIST_ITEM},
               {"listbox", ATK_ROLE_LIST_BOX},
               {"option", ATK_ROLE_LIST_ITEM},
               {"combobox", ATK_ROLE_COMBO_BOX},
               {"slider", ATK_ROLE_SLIDER},
               {"progressbar", ATK_ROLE_PROGRESS_BAR},
               {"dialog", ATK_ROLE_DIALOG},
               {"alert", ATK_ROLE_ALERT},
               {"status", ATK_ROLE_STATUSBAR},
               {"menu", ATK_ROLE_MENU},
               {"menuitem", ATK_ROLE_MENU_ITEM},
               {"tab", ATK_ROLE_PAGE_TAB},
               {"tablist", ATK_ROLE_PAGE_TAB_LIST},
               {"table", ATK_ROLE_TABLE},
               {"row", ATK_ROLE_TABLE_ROW},
               {"cell", ATK_ROLE_TABLE_CELL},
               {"meter", ATK_ROLE_LEVEL_BAR}};

  for (size_t i = 0; i < G_N_ELEMENTS(roles); i++) {
    if (!strcmp(n->role, roles[i].name)) {
      return roles[i].role;
    }
  }
  return n->nkids ? ATK_ROLE_PANEL : ATK_ROLE_STATIC;
}

static void state(ZxAccessible *a, AtkStateType type, int on) {
  if (on ? atk_state_set_add_state(a->states, type)
         : atk_state_set_remove_state(a->states, type)) {
    atk_object_notify_state_change(ATK_OBJECT(a), type, !!on);
  }
}

static void retire(ZxAccessible *a) {
  a->source = a->index = -1;
  a->action = 0;
  for (guint i = 0; i < a->children->len; i++) {
    retire(g_ptr_array_index(a->children, i));
  }
  g_ptr_array_set_size(a->children, 0);
  atk_object_set_parent(ATK_OBJECT(a), NULL);
  atk_state_set_clear_states(a->states);
  state(a, ATK_STATE_DEFUNCT, 1);
}

static void remove_last(ZxAccessible *a) {
  int i = a->children->len - 1;
  ZxAccessible *old = g_ptr_array_steal_index(a->children, i);
  g_signal_emit_by_name(a, "children-changed::remove", i, old, NULL);
  retire(old);
  g_object_unref(old);
}

static void sync_node(ZxAccessible *a, const A11yNode *n) {
  AtkObject *o = ATK_OBJECT(a);
  const char *name = n->name ? n->name : "";
  if (g_strcmp0(o->name, name)) {
    atk_object_set_name(o, name);
  }
  const char *desc = n->description ? n->description : "";
  if (g_strcmp0(o->description, desc)) {
    atk_object_set_description(o, desc);
  }
  a->x = dpi_pixels(n->x, scale);
  a->y = dpi_pixels(n->y, scale);
  a->w = dpi_pixels(n->w, scale);
  a->h = dpi_pixels(n->h, scale);
  unsigned f = n->flags;
  a->action =
      !!(f & A11Y_CLICKABLE) || o->role == ATK_ROLE_ENTRY || o->role == ATK_ROLE_LINK;
  int enabled = !(f & (A11Y_DISABLED | A11Y_INERT));
  state(a, ATK_STATE_ENABLED, enabled);
  state(a, ATK_STATE_SENSITIVE, enabled);
  state(a, ATK_STATE_VISIBLE, 1);
  state(a, ATK_STATE_SHOWING,
        a->x + a->w > 0 && a->y + a->h > 0 && a->x < frame->w && a->y < frame->h);
  state(a, ATK_STATE_FOCUSABLE, f & A11Y_FOCUSABLE);
  state(a, ATK_STATE_CHECKED, f & A11Y_CHECKED);
  state(a, ATK_STATE_SELECTED, f & A11Y_SELECTED);
  state(a, ATK_STATE_REQUIRED, f & A11Y_REQUIRED);
  state(a, ATK_STATE_EXPANDABLE, f & A11Y_EXPANDABLE);
  state(a, ATK_STATE_EXPANDED, f & A11Y_EXPANDED);
  state(a, ATK_STATE_INDETERMINATE, f & A11Y_MIXED);
  state(a, ATK_STATE_BUSY, f & A11Y_BUSY);
  state(a, ATK_STATE_PRESSED,
        n->id && ui_node_flag(&zx_ui.bundle->node[n->source], SEM_PRESSED));
  state(a, ATK_STATE_FOCUSED, n->id && n->source == focus);
  for (int i = 0; i < n->nkids; i++) {
    const A11yNode *kid = a11y_node(n->kids[i]);
    AtkRole kind = role(kid);
    ZxAccessible *c = i < count(o) ? g_ptr_array_index(a->children, i) : NULL;
    if (c && (c->source != kid->source || c->base.role != kind ||
              g_strcmp0(c->key, kid->id_attr))) {
      while (count(o) > i) {
        remove_last(a);
      }
      c = NULL;
    }
    if (!c) {
      c = g_object_new(zx_accessible_get_type(), NULL);
      c->source = kid->source;
      c->index = i;
      c->key = g_strdup(kid->id_attr);
      atk_object_set_role(ATK_OBJECT(c), kind);
      atk_object_set_parent(ATK_OBJECT(c), o);
      g_ptr_array_add(a->children, c);
      sync_node(c, kid);
      g_signal_emit_by_name(o, "children-changed::add", i, c, NULL);
    } else {
      sync_node(c, kid);
    }
  }
  while (count(o) > n->nkids) {
    remove_last(a);
  }
}

void x11_access_update(unsigned dpi) {
  if (!zx_ui.bundle || !zx_ui.bundle->has_window) {
    return;
  }
  int current = active ? ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle) : -1;
  if (frame && revision == a11y_revision() && focus == current && scale == dpi) {
    return;
  }
  if (!root) {
    if (!gtk_init_check(NULL, NULL) || !(root = atk_get_root())) {
      return;
    }
    AtkObjectClass *cls = ATK_OBJECT_GET_CLASS(root);
    gtk_count = cls->get_n_children;
    gtk_child = cls->ref_child;
    cls->get_n_children = root_count;
    cls->ref_child = root_child;
  }
  if (a11y_build(zx_ui.bundle) < 0) {
    return;
  }
  revision = a11y_revision();
  focus = current;
  scale = dpi;
  int opened = !frame;
  if (opened) {
    frame = g_object_new(zx_frame_accessible_get_type(), NULL);
    atk_object_set_role(ATK_OBJECT(frame), ATK_ROLE_FRAME);
    atk_object_set_parent(ATK_OBJECT(frame), root);
  }
  sync_node(frame, a11y_node(0));
  if (opened) {
    g_signal_emit_by_name(root, "children-changed::add", gtk_count(root), frame, NULL);
  }
}

void x11_access_focus(int value, unsigned dpi) {
  if (active == value) {
    return;
  }
  active = value;
  if (frame) {
    state(frame, ATK_STATE_ACTIVE, active);
    g_signal_emit_by_name(frame, active ? "activate" : "deactivate");
  }
  x11_access_update(dpi);
}

void x11_access_close(void) {
  active = 0;
  if (!root) {
    return;
  }
  AtkObjectClass *cls = ATK_OBJECT_GET_CLASS(root);
  cls->get_n_children = gtk_count;
  cls->ref_child = gtk_child;
  if (frame) {
    g_signal_emit_by_name(root, "children-changed::remove", gtk_count(root), frame,
                          NULL);
    retire(frame);
    g_clear_object(&frame);
  }
  root = NULL;
}

/* Merge the AT-SPI bus and timer sources into the window wait. No periodic wake
 * or separate dispatcher thread is needed when the scene is idle. */
int x11_access_poll(struct pollfd *watch, int count, int timeout) {
  GMainContext *ctx = g_main_context_default();
  if (!root || !g_main_context_acquire(ctx)) {
    return poll(watch, count, timeout);
  }
  GPollFD local[24], *fds = local;
  int priority, delay, n, capacity = (int)G_N_ELEMENTS(local) - count;
  g_assert(capacity >= 0);
  g_main_context_prepare(ctx, &priority);
  while ((n = g_main_context_query(ctx, priority, &delay, fds, capacity)) > capacity) {
    if (fds != local) {
      g_free(fds);
    }
    capacity = n;
    fds = g_new(GPollFD, n + count);
  }
  if (delay >= 0 && (timeout < 0 || delay < timeout)) {
    timeout = delay;
  }
  for (int i = 0; i < count; i++) {
    fds[n + i] = (GPollFD){watch[i].fd, watch[i].events, 0};
  }
  int ready = g_poll(fds, n + count, timeout);
  int result = 0;
  if (ready >= 0) {
    for (int i = 0; i < count; i++) {
      watch[i].revents = fds[n + i].revents;
      result += !!watch[i].revents;
    }
    if (g_main_context_check(ctx, priority, fds, n)) {
      g_main_context_dispatch(ctx);
    }
  }
  if (fds != local) {
    g_free(fds);
  }
  g_main_context_release(ctx);
  return result;
}
