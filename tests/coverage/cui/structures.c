#include "scenes.h"

static void graphs(cui_ctx *ui) {
  int selected = 1;
  cui_commit history[] = {{"75a6c91", "Merge", "Ada", "Today", "main", {1, 2}},
                          {"25d810e", "Update", "Grace", "Mon", NULL, {2, -1}},
                          {"af2132b", "Start", "Ada", "Sat", NULL, {-1, -1}}};
#define REV(field, value)                                                              \
  SHOW(cui_commit.field, cui_commit items[] = {history[0], history[1], history[2]};    \
       if (alt) items[0].field = value; cui_commit_graph(ui, "git", items, 3))
  REV(hash, "1020304");
  REV(message, "Integrate");
  REV(author, "Max");
  REV(date, "Yesterday");
  REV(refs, "dev");
  SHOW(cui_commit.parent, cui_commit items[] = {history[0], history[1], history[2]};
       if (alt) items[0].parent[1] = -1; cui_commit_graph(ui, "git", items, 3));
#define HISTORY(field, value)                                                          \
  SHOW(cui_commit_graph_opts.field, cui_commit_graph_opts o = {0};                     \
       if (alt) o.field = value; cui_commit_graph_ex(ui, "git", history, 3, &o))
  HISTORY(width, CUI_PX(480));
  HISTORY(height, 120);
  HISTORY(selected, &selected);
  puts("commit-lanes cui_commit cui_commit_graph cui_commit_graph_ex "
       "cui_commit_graph_opts");
  cui_graph_node nodes[] = {
      {"Build", "Linux"}, {"Test", "Unit"}, {"Publish", "Release"}};
  cui_graph_edge edges[] = {{0, 1}, {1, 2}};
#define NODE(field, value)                                                             \
  SHOW(cui_graph_node.field, cui_graph_node items[] = {nodes[0], nodes[1], nodes[2]};  \
       if (alt) items[1].field = value;                                                \
       cui_graph_view(ui, "graph", items, 3, edges, 2))
  NODE(label, "Verify");
  NODE(detail, "Smoke");
  NODE(tone, CUI_TONE_DANGER);
  SHOW(cui_graph_edge.from, cui_graph_edge link = {alt ? 1 : 0, 2};
       cui_graph_view(ui, "graph", nodes, 3, &link, 1));
  SHOW(cui_graph_edge.to, cui_graph_edge link = {0, alt ? 1 : 2};
       cui_graph_view(ui, "graph", nodes, 3, &link, 1));
#define GRAPH(field, value)                                                            \
  SHOW(cui_graph_opts.field, cui_graph_opts o = {0}; if (alt) o.field = value;         \
       cui_graph_view_ex(ui, "graph", nodes, 3, edges, 2, &o))
  GRAPH(width, CUI_PX(500));
  GRAPH(height, 180);
  GRAPH(top_down, true);
  GRAPH(selected, &selected);
  GRAPH(plain, true);
  puts("graph-layout cui_graph_edge cui_graph_node cui_graph_view cui_graph_view_ex "
       "cui_graph_opts");
  for (int git = 0; git <= 1; git++) {
    selected = -1;
    for (int f = 0; f < 6; f++) {
      cui_input_mouse_move(ui, git ? 165 : 410, git ? 45 : 180);
      if (f >= 2) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2 == 0);
      }
      begin(1000 + git);
      int clicked, activated, hovered;
      if (git) {
        cui_commit_graph_result r =
            cui_commit_graph(ui, "history", history, 3, .selected = &selected);
        clicked = r.clicked;
        activated = r.activated;
        hovered = r.hovered;
      } else {
        cui_graph_result r =
            cui_graph_view(ui, "dep", nodes, 3, edges, 2, .selected = &selected);
        clicked = r.clicked;
        activated = r.activated;
        hovered = r.hovered;
      }
      finish();
      if (f >= 1) {
        assert(hovered == 1);
      }
      assert(clicked == (f == 3 || f == 5 ? 1 : -1));
      assert(activated == (f == 5 ? 1 : -1));
      if (f >= 3) {
        assert(selected == 1);
      }
    }
  }
  puts("graph-pointer cui_commit_graph_result cui_commit_graph_result.clicked "
       "cui_commit_graph_result.activated cui_commit_graph_result.hovered "
       "cui_graph_result cui_graph_result.clicked cui_graph_result.activated "
       "cui_graph_result.hovered");
}

static int reverse(void *user, int a, int b) {
  assert(user);
  return b - a;
}

static void hierarchy(void) {
  // A has children B,C and is followed by D. Move C relative to D.
  const cui_tree_node initial[] = {{-1, 1, 3, CUI_TREE_OPEN},
                                   {0, -1, 2, 0},
                                   {0, -1, -1, CUI_TREE_SELECTED},
                                   {-1, -1, -1, 0}};
  const int modes[] = {CUI_TREE_DROP_BEFORE, CUI_TREE_DROP_INSIDE, CUI_TREE_DROP_AFTER};
  for (int i = 0; i < 3; i++) {
    cui_tree_node tree[4];
    memcpy(tree, initial, sizeof tree);
    int move = 2;
    int root = cui_tree_move(tree, 4, 0, &move, 1, 3, modes[i]);
    assert(root == 0 && tree[1].next_sibling == -1 && tree[0].first_child == 1);
    assert(tree[2].parent == (i == 1 ? 3 : -1));
    assert(tree[2].next_sibling == (i == 0 ? 3 : -1));
    assert(tree[0].next_sibling == (i == 0 ? 2 : 3));
    assert(tree[3].next_sibling == (i == 2 ? 2 : -1));
    assert(tree[3].first_child == (i == 1 ? 2 : -1));
    assert(tree[2].flags & CUI_TREE_SELECTED);
  }
  cui_tree_node tree[4];
  memcpy(tree, initial, sizeof tree);
  assert(cui_tree_sort(tree, 4, 0, reverse, tree) == 3);
  assert(tree[3].next_sibling == 0 && tree[0].first_child == 2 &&
         tree[2].next_sibling == 1 && tree[1].next_sibling == -1);
  puts("reparent cui_tree_sort cui_tree_move cui_tree_node cui_tree_node.first_child "
       "cui_tree_node.next_sibling cui_tree_node.parent cui_tree_node.flags "
       "CUI_TREE_DROP_BEFORE CUI_TREE_DROP_INSIDE CUI_TREE_DROP_AFTER");
}

static void grids(cui_ctx *ui);

void structures(void) {
  hierarchy();
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  graphs(engine.ui);
  grids(engine.ui);
  zx_cui_engine_close(&engine);
}

static const cui_grid_column columns[] = {
    {.title = "Files", .width = 210, .sortable = true},
    {.title = "Size", .width = 170, .align = CUI_TEXT_RIGHT}};

static int grid(cui_ctx *ui, const cui_grid_column *cols, const cui_grid_opts *o) {
  int first = -1, last = -1, hit = -1;
  assert(cui_data_grid_begin_ex(ui, "grid", cols, 2, 25, &first, &last, o));
  assert(first >= 0 && first < last && last <= 25);
  for (int i = first; i < last; i++) {
    if (cui_data_grid_row(ui, i)) {
      hit = i;
    }
    cui_data_grid_cell_text(ui, i % 2 ? "Notes" : "Images");
    cui_data_grid_cell(ui);
    cui_textf(ui, "%d", 10 + i);
  }
  cui_data_grid_end(ui);
  return hit;
}

static void grids(cui_ctx *ui) {
  cui_input_mouse_move(ui, -1, -1);
  bool selected[25] = {false, true};
  cui_table_sort sort = {0, true};
#define OPTION(field, value)                                                           \
  SHOW(cui_grid_opts.field, cui_grid_opts o = {.selected = selected, .sort = &sort};   \
       if (alt) o.field = value; grid(ui, columns, &o))
  OPTION(width, CUI_PX(520));
  OPTION(height, CUI_PX(160));
  OPTION(row_height, 28);
  OPTION(selected, NULL);
  OPTION(sort, NULL);
  OPTION(striped, true);
  OPTION(hide_checkboxes, true);
#define COLUMN(field, value)                                                           \
  SHOW(cui_grid_column.field, cui_grid_column cols[] = {columns[0], columns[1]};       \
       if (alt) cols[0].field = value;                                                 \
       cui_grid_opts o = {.width = CUI_PX(310), .sort = &sort}; grid(ui, cols, &o))
  COLUMN(title, "Directory");
  COLUMN(width, 160);
  COLUMN(align, CUI_TEXT_CENTER);
  COLUMN(priority, 1);
  cui_input_mouse_move(ui, 207, 18);
  COLUMN(fixed, true);
  puts("grid-display cui_grid_column cui_grid_opts cui_data_grid_begin_ex "
       "cui_data_grid_cell cui_data_grid_cell_text cui_data_grid_end");
  for (int mode = 0; mode < 3; mode++) {
    cui_grid_column cols[] = {columns[0], columns[1]};
    cols[0].sortable = mode > 0;
    cols[0].descending_first = mode == 2;
    sort = (cui_table_sort){-1, false};
    int anchor = -1, cursor = -1;
    for (int f = 0; f < 7; f++) {
      cui_input_mouse_move(ui, 80, f < 3 ? 20 : f < 5 ? 60 : 180);
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2);
      }
      cui_input_key(ui, CUI_KEY_NONE, false, f >= 5 ? CUI_MOD_SHIFT : 0);
      begin(1200 + mode);
      cui_grid_opts o = {
          .sort = &sort, .selected = selected, .anchor = &anchor, .cursor = &cursor};
      int hit = grid(ui, cols, &o);
      finish();
      if (f >= 2) {
        assert(sort.column == (mode ? 0 : -1) && sort.descending == (mode == 2));
      }
      assert(hit == (f == 4 ? 0 : f == 6 ? 3 : -1));
      if (f >= 4) {
        assert(anchor == 0 && cursor == (f == 6 ? 3 : 0));
        for (int i = 0; i < 25; i++) {
          assert(selected[i] == (i <= cursor));
        }
      }
    }
  }
  cui_input_key(ui, CUI_KEY_NONE, false, 0);
  puts("grid-select cui_grid_column.sortable cui_grid_column.descending_first "
       "cui_grid_opts.cursor cui_grid_opts.anchor cui_data_grid_row");
  cui_table_column cols[] = {{.title = "Files", .width = CUI_PX(180)},
                             {.title = "Size", .align = CUI_TEXT_RIGHT}};
#define TABLE(field, value)                                                            \
  SHOW(                                                                                \
      cui_table_opts.field, cui_table_opts o = {0}; if (alt) o.field = value;          \
      if (cui_table_begin_ex(ui, "tab", cols, 2, &o)) {                                \
        for (int i = 0; i < 8; i++) {                                                  \
          cui_table_row(ui, false);                                                    \
          cui_table_cell_text(ui, "List");                                             \
          cui_table_cell_textf(ui, "%d", i);                                           \
        }                                                                              \
        cui_table_end(ui);                                                             \
      })
  TABLE(height, CUI_PX(180));
  TABLE(striped, true);
  TABLE(compact, true);
  TABLE(plain, true);
  SHOW(
      cui_table_column.title, cols[0].title = alt ? "Folders" : "Files";
      cui_table(ui, "tab", cols, 2) {
        cui_table_row(ui, false);
        cui_table_cell_text(ui, "Item");
        cui_table_cell_textf(ui, "%d", 4);
      });
  SHOW(
      cui_table_column.align, cols[1].align = alt ? CUI_TEXT_LEFT : CUI_TEXT_RIGHT;
      cui_table(ui, "tab", cols, 2) {
        cui_table_row(ui, false);
        cui_table_cell_text(ui, "Item");
        cui_table_cell_textf(ui, "%d", 4);
      });
  puts("table-cells cui_table_cell_text cui_table_cell_textf");
}
