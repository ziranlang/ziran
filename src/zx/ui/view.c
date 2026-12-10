#include "internal.h"
#include "../../ui/layout/internal.h"
#include <stdlib.h>
#include <string.h>

static unsigned long update_count;

unsigned long zx_ui_update_count(void) {
  return update_count;
}

enum Refresh { LAYOUT, REBUILD, RESTYLE };

static void update_frame(double time, enum Refresh refresh) {
  if (refresh != LAYOUT) {
    update_count++;
    ui_pointer_sync(&zx_ui.pointer, zx_ui.bundle,
                    ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle),
                    zx_ui.dialogs.keyboard);
  }
  int sampled = 0;
  for (int pass = 0;; pass++) {
    /* Pointer hit testing can change after layout even when the new state
     * leaves computed styles and the already sampled scene untouched. */
    int keep_scene = sampled && !zx_ui.dialogs.count && !zx_ui.popovers.count;
    ZxRestyle style =
        refresh == RESTYLE ? zx_ui_tree_restyle(keep_scene) : ZX_RESTYLE_REBUILD;
    if (keep_scene && style == ZX_RESTYLE_SAME) {
      break;
    }
    if (refresh == REBUILD || (refresh == RESTYLE && style == ZX_RESTYLE_REBUILD)) {
      ui_bounds_begin(&zx_ui.measurements, zx_ui.scroll_y);
      css_viewport(zx_ui.viewport_w > 0 ? zx_ui.viewport_w : zx_ui.bundle->scene.w,
                   zx_ui.viewport_h > 0 ? zx_ui.viewport_h : zx_ui.bundle->scene.h);
      zx_ui_tree_refresh();
    }
    if (refresh != LAYOUT) {
      zx_ui_motion_refresh(time);
      sampled = 1;
    }
    if (zx_ui.viewport_w > 0) {
      zx_ui.bundle->scene.w = zx_ui.viewport_w;
    }
    if (zx_ui.viewport_h > 0) {
      zx_ui.bundle->scene.h = zx_ui.viewport_h;
    }
    int focus_requested = zx_ui.pending_focus != NULL;
    int focus_changed = ui_dialog_sync(&zx_ui.dialogs, zx_ui.bundle);
    focus_changed |= ui_popover_sync(&zx_ui.popovers, &zx_ui.dialogs, zx_ui.bundle);
    int input_focus_changed = 0;
    if (focus_changed) {
      input_focus_changed = zx_ui.focused_input != NULL;
      zx_ui.reveal_focus = 1;
      int index = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
      zx_ui_input_focus(-1);
      free(zx_ui.dropdown.id);
      zx_ui.dropdown.id = NULL;
      zx_ui.dropdown.open = 0;
      if (index >= 0 && (select_tag(&zx_ui.bundle->node[index], "input") ||
                         select_tag(&zx_ui.bundle->node[index], "textarea"))) {
        zx_ui_input_focus(index);
        input_focus_changed = 1;
      } else if (index >= 0 && select_tag(&zx_ui.bundle->node[index], "select")) {
        select_focus(&zx_ui.dropdown, zx_ui.bundle, index, 0);
      }
    }
    bundle_layout_all(zx_ui.bundle);
    if (zx_ui.pending_focus) {
      /* Detach the request first: handlers dispatched while applying it may
       * immediately schedule the next focus or caret restoration. */
      char *request = zx_ui.pending_focus;
      int request_caret = zx_ui.pending_caret,
          request_has_caret = zx_ui.pending_caret_valid;
      zx_ui.pending_focus = NULL;
      zx_ui.pending_caret_valid = 0;
      for (int i = 0; i < zx_ui.bundle->nnode; i++) {
        if (!strcmp(zx_ui_node_string(&zx_ui.bundle->node[i], SEM_ID), request) &&
            ui_dialog_focusable(zx_ui.bundle, i)) {
          ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, i, 1);
          zx_ui_input_focus(-1);
          free(zx_ui.dropdown.id);
          zx_ui.dropdown.id = NULL;
          zx_ui.dropdown.open = 0;
          if (select_tag(&zx_ui.bundle->node[i], "select")) {
            select_focus(&zx_ui.dropdown, zx_ui.bundle, i, 0);
          } else if (select_tag(&zx_ui.bundle->node[i], "input") ||
                     select_tag(&zx_ui.bundle->node[i], "textarea")) {
            zx_ui_input_focus(i);
            if (request_has_caret) {
              zx_ui_input_apply_caret(request_caret);
            }
          }
          zx_ui.reveal_focus = 1;
          break;
        }
      }
      free(request);
    }
    const char *id =
        zx_ui.bundle->nrootkids
            ? zx_ui_node_string(&zx_ui.bundle->node[zx_ui.bundle->rootkids[0]], SEM_ID)
            : "";
    if (!zx_ui.document_id || strcmp(zx_ui.document_id, id)) {
      free(zx_ui.document_id);
      zx_ui.document_id = strdup(id);
      zx_ui.scroll_y = 0;
      if (!zx_ui.document_id) {
        zx_error("out of memory");
      }
    }
    Node *focused = zx_ui_input_node();
    int select_index = select_focused(&zx_ui.dropdown, zx_ui.bundle);
    int keyboard_focus =
        zx_ui.dialogs.keyboard ? ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle) : -1;
    Node *reveal = focused               ? focused
                   : select_index >= 0   ? &zx_ui.bundle->node[select_index]
                   : keyboard_focus >= 0 ? &zx_ui.bundle->node[keyboard_focus]
                                         : NULL;
    int in_popover = reveal && ui_popover_owns(&zx_ui.popovers, zx_ui.bundle,
                                               (int)(reveal - zx_ui.bundle->node));
    if (reveal && zx_ui.reveal_focus && !zx_ui.bundle->modal_root && !in_popover &&
        layout_scroll_reveal(zx_ui.bundle, (int)(reveal - zx_ui.bundle->node))) {
      bundle_layout_all(zx_ui.bundle);
    }
    int bottom = 0;
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      Node *node = &zx_ui.bundle->node[i];
      AppClip visible = {node->x, node->y, node->w, node->h};
      if (node->clipped) {
        visible = app_clip_intersect(visible, node->clip);
      }
      if (visible.w > 0 && visible.h > 0 && visible.y + visible.h > bottom) {
        bottom = visible.y + visible.h;
      }
    }
    zx_ui.scroll_max =
        bottom > zx_ui.bundle->scene.h ? bottom - zx_ui.bundle->scene.h : 0;
    if (reveal && zx_ui.reveal_focus && !zx_ui.bundle->modal_root && !in_popover) {
      if (reveal->y < zx_ui.scroll_y) {
        zx_ui.scroll_y = reveal->y;
      }
      if (reveal->y + reveal->h > zx_ui.scroll_y + zx_ui.bundle->scene.h) {
        zx_ui.scroll_y = reveal->y + reveal->h - zx_ui.bundle->scene.h;
      }
    }
    int reveal_dialog = zx_ui.reveal_focus && zx_ui.bundle->modal_root && !in_popover;
    int reveal_popover = zx_ui.reveal_focus;
    zx_ui.reveal_focus = 0;
    if (zx_ui.scroll_y < 0) {
      zx_ui.scroll_y = 0;
    }
    if (zx_ui.scroll_y > zx_ui.scroll_max) {
      zx_ui.scroll_y = zx_ui.scroll_max;
    }
    ui_dialog_layout(&zx_ui.dialogs, zx_ui.bundle, zx_ui.scroll_y, reveal_dialog);
    ui_popover_layout(&zx_ui.popovers, &zx_ui.dialogs, zx_ui.bundle, zx_ui.scroll_y,
                      reveal_popover);
    ui_scroll_commit(&zx_ui.scrolling);
    int bounds_changed =
        ui_bounds_commit(&zx_ui.measurements, zx_ui.bundle, zx_ui.scroll_y);
    int old_y = zx_ui.pointer.y;
    zx_ui.pointer.y += zx_ui.scroll_y;
    int states_changed = ui_pointer_sync(
        &zx_ui.pointer, zx_ui.bundle, ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle),
        zx_ui.dialogs.keyboard);
    zx_ui.pointer.y = old_y;
    if (!bounds_changed && !states_changed) {
      break;
    }
    refresh =
        bounds_changed || input_focus_changed || focus_requested ? REBUILD : RESTYLE;
    if (pass == 7) {
      zx_error("measured UI layout did not settle");
    }
  }
  for (int i = 0; i < zx_ui.bundle->scene.ntext; i++) {
    AppText *item = &zx_ui.bundle->scene.text[i];
    item->y -= zx_ui.scroll_y;
    if (item->clip_w > 0) {
      item->clip_y -= zx_ui.scroll_y;
    }
  }
  for (int i = 0; i < zx_ui.bundle->scene.nrect; i++) {
    zx_ui.bundle->scene.rect[i].y -= zx_ui.scroll_y;
  }
  for (int i = 0; i < zx_ui.bundle->scene.nimage; i++) {
    zx_ui.bundle->scene.image[i].y -= zx_ui.scroll_y;
  }
  for (int i = 0; i < zx_ui.bundle->scene.nbutton; i++) {
    zx_ui.bundle->scene.button[i].y -= zx_ui.scroll_y;
  }
  for (int i = 0; i < zx_ui.bundle->scene.npaint; i++) {
    if (zx_ui.bundle->scene.paint[i].clipped) {
      zx_ui.bundle->scene.paint[i].clip.y -= zx_ui.scroll_y;
    }
  }
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    Node *n = &zx_ui.bundle->node[i];
    n->y -= zx_ui.scroll_y;
    if (n->clipped) {
      n->clip.y -= zx_ui.scroll_y;
    }
  }
  zx_ui_input_paint();
  select_paint(&zx_ui.dropdown, zx_ui.bundle);
  ui_dialog_focus_paint(&zx_ui.dialogs, zx_ui.bundle);
  zx_ui.bundle->scene.cursor = ui_pointer_cursor(&zx_ui.pointer, zx_ui.bundle);
  if (platform_apply(&zx_ui.bundle->scene) < 0) {
    zx_error("cannot apply UI scene");
  }
  platform_redraw(&zx_ui.bundle->scene);
}

void zx_ui_update_frame(double time, int refresh) {
  update_frame(time, refresh ? REBUILD : LAYOUT);
}

void zx_ui_update(void) {
  update_frame(zx_frame_clock(), REBUILD);
}

void zx_ui_update_pointer(void) {
  update_frame(zx_frame_clock(), RESTYLE);
}

int zx_ui_scroll_by(ZxRuntime *r, int pixels) {
  if (r != zx_ui.runtime || !zx_ui.bundle) {
    return 0;
  }
  double next = (double)zx_ui.scroll_y + pixels;
  zx_ui.scroll_y = next < 0                  ? 0
                   : next > zx_ui.scroll_max ? zx_ui.scroll_max
                                             : (int)next;
  return 1;
}

static void scroll_target(int hit, int x, int y, int px, int py) {
  ui_scroll_wheel(zx_ui.bundle, hit, &x, &y);
  if (y && !ui_popover_scroll(&zx_ui.popovers, zx_ui.bundle, px, py, y) &&
      !ui_dialog_scroll(&zx_ui.dialogs, y)) {
    zx_ui_scroll_by(zx_ui.runtime, y);
  }
  zx_ui_update();
}

void zx_ui_scroll_delta(int x, int y) {
  if (select_scroll(&zx_ui.dropdown, y) || (y && zx_ui_wheel(y))) {
    zx_ui_update();
    return;
  }
  int hit = zx_ui.pointer.valid
                ? ui_pointer_hit(zx_ui.bundle, zx_ui.pointer.x, zx_ui.pointer.y)
                : ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  scroll_target(hit, x, y, zx_ui.pointer.x, zx_ui.pointer.y);
}

void zx_ui_scroll_focus(int pixels) {
  int hit = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  int x = hit >= 0 ? zx_ui.bundle->node[hit].x : 0,
      y = hit >= 0 ? zx_ui.bundle->node[hit].y : 0;
  scroll_target(hit, 0, pixels, x, y);
}

void zx_ui_scroll(int pixels) {
  if (platform_modifiers() & PlatformShift) {
    zx_ui_scroll_delta(pixels, 0);
  } else {
    zx_ui_scroll_delta(0, pixels);
  }
}

void zx_ui_resize(int width, int height) {
  if (width <= 0 || height <= 0 ||
      (width == zx_ui.viewport_w && height == zx_ui.viewport_h)) {
    return;
  }
  zx_ui.viewport_w = width;
  zx_ui.viewport_h = height;
  zx_ui.reveal_focus = 1;
  zx_ui_update();
}
