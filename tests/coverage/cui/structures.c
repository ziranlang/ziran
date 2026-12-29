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

void structures(void) {
  hierarchy();
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  graphs(engine.ui);
  zx_cui_engine_close(&engine);
}
