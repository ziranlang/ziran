/* Focused retained frame, geometry dependency and ownership regression test. */
#include "../src/bundle_internal.h"
#include "../src/ui/scene3d_internal.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bundle_fatal(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  abort();
}

static Bundle *bundle;

static int add(const char *tag, int parent) {
  int at = bundle->nnode++;
  Node *node = &bundle->node[at];
  node->scene3d = scene3d_create(tag);
  assert(node->scene3d);
  node->parent = parent;
  node->event = node->context_event = node->wheel_event = 0xffff;
  for (int i = 0; i < 6; i++) {
    node->pointer_event[i] = 0xffff;
  }
  if (parent >= 0) {
    Node *owner = &bundle->node[parent];
    owner->nkids++;
    bundle_link_children(bundle);
  }
  return at;
}

static Scene3dNode *at(int i) {
  return bundle->node[i].scene3d;
}

static void attribute(int i, const char *attach, const double *data, size_t count,
                      int size) {
  Scene3dNode *next = scene3d_create("bufferAttribute");
  scene3d_text(next, "attach", attach);
  scene3d_number(next, "itemSize", size);
  scene3d_numbers(next, "array", data, count);
  scene3d_update(at(i), next);
}

static void identity(double m[16]) {
  memset(m, 0, sizeof(double) * 16);
  m[0] = m[5] = m[10] = m[15] = 1;
}

int main(void) {
  bundle = calloc(1, sizeof *bundle);
  assert(bundle);
  int root = add("threeCanvas", -1), mesh = add("mesh", root);
  bundle->node[mesh].event = 1;
  int geo = add("boxGeometry", mesh);
  scene3d_layout(bundle, root, 13, 21, 200, 160);
  assert(scene3d_hit(bundle, mesh, 113, 101));
  Scene3dDraw *draws = at(root)->scene.draws;
  int *pickable = at(root)->draw_pickable;
  float *positions = at(geo)->geometry.positions;
  uint64_t key = at(geo)->geometry.key;
  for (int i = 0; i < 12; i++) {
    scene3d_update(at(root), scene3d_create("threeCanvas"));
    scene3d_update(at(geo), scene3d_create("boxGeometry"));
    assert(!scene3d_refresh(bundle, root));
    assert(at(geo)->geometry.positions == positions);
    assert(at(root)->scene.draws == draws && at(root)->draw_pickable == pickable);
    assert(bundle->scene.nimage == 1 && bundle->scene.npaint == 1);
    assert(bundle->scene.nbutton == 1);
    assert(bundle->scene.image[0].x == 13 && bundle->scene.image[0].y == 21);
  }
  Scene3dNode *scaled = scene3d_create("threeCanvas");
  scene3d_number(scaled, "dpr", .625);
  scene3d_update(at(root), scaled);
  assert(scene3d_refresh(bundle, root));
  assert(!scene3d_refresh(bundle, root));
  AppImage *image = &bundle->scene.image[0];
  /* The hash kept for this frame is the one its contents give. */
  assert(image->scene3d->hashed == image->scene3d);
  Scene3d copied = *image->scene3d;
  assert(scene3d_frame_hash(image->scene3d) == scene3d_frame_hash(&copied));
  /* The browser empties a copy while textures load. It is another frame. */
  copied.draw_count = 0;
  assert(scene3d_frame_hash(image->scene3d) != scene3d_frame_hash(&copied));
  assert(image->scene_dpr == .625f && image->scene3d->dpr == .625f);
  assert(image->w == 200 && image->h == 160 && image->x == 13 && image->y == 21);
  assert(image->scene3d->width == 200 && image->scene3d->height == 160);
  assert(scene3d_hit(bundle, mesh, 113, 101));
  scene3d_update(at(root), scene3d_create("threeCanvas"));
  assert(scene3d_refresh(bundle, root) && image->scene_dpr == 0);
  /* A change of sampling or cutout coverage draws again. Antialiasing that is
   * off wins over a sample count. */
  Scene3dNode *sampled = scene3d_create("threeCanvas");
  scene3d_number(sampled, "samples", 4);
  scene3d_update(at(root), sampled);
  assert(scene3d_refresh(bundle, root) && image->scene_multisample);
  assert(!scene3d_refresh(bundle, root));
  sampled = scene3d_create("threeCanvas");
  scene3d_number(sampled, "samples", 4);
  scene3d_number(sampled, "antialias", 0);
  scene3d_update(at(root), sampled);
  assert(scene3d_refresh(bundle, root) && !image->scene_multisample);
  assert(image->scene_single_sample);
  scene3d_update(at(root), scene3d_create("threeCanvas"));
  assert(scene3d_refresh(bundle, root) && !image->scene_multisample);
  Scene3dNode *next = scene3d_create("boxGeometry");
  scene3d_argument_number(next, 0, 2);
  scene3d_update(at(geo), next);
  assert(!at(geo)->geometry_ready);
  assert(scene3d_refresh(bundle, root));
  assert(at(geo)->geometry.key != key);
  next = scene3d_create("mesh");
  scene3d_number(next, "position-x", 100);
  scene3d_update(at(mesh), next);
  /* Same cached coordinates must miss, even before an explicit refresh. */
  assert(!scene3d_hit(bundle, mesh, 113, 101));

  scene3d_update(at(mesh), scene3d_create("skinnedMesh"));
  double pose[16];
  identity(pose);
  scene3d_numbers(at(mesh), "boneMatrices", pose, 16);
  scene3d_update(at(geo), scene3d_create("bufferGeometry"));
  int pos = add("bufferAttribute", geo), joints = add("bufferAttribute", geo);
  int weights = add("bufferAttribute", geo);
  double triangle[] = {-1, -1, 0, 1, -1, 0, 0, 1, 0};
  double skin_index[12] = {0}, skin_weight[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
  attribute(pos, "attributes-position", triangle, 9, 3);
  attribute(joints, "attributes-skinIndex", skin_index, 12, 4);
  attribute(weights, "attributes-skinWeight", skin_weight, 12, 4);
  scene3d_refresh(bundle, root);
  positions = at(geo)->geometry.positions;
  attribute(pos, "attributes-position", triangle, 9, 3);
  scene3d_refresh(bundle, root);
  assert(positions == at(geo)->geometry.positions);
  next = scene3d_create("skinnedMesh");
  pose[12] = 2;
  scene3d_numbers(next, "boneMatrices", pose, 16);
  scene3d_update(at(mesh), next);
  scene3d_refresh(bundle, root);
  assert(at(geo)->geometry.positions[0] == 1);
  triangle[0] = -2;
  attribute(pos, "attributes-position", triangle, 9, 3);
  scene3d_refresh(bundle, root);
  assert(at(geo)->geometry.positions[0] == 0);
  /* A changed attribute constructor array overrides its property array. */
  next = scene3d_create("bufferAttribute");
  scene3d_text(next, "attach", "attributes-position");
  triangle[0] = -3;
  scene3d_argument_numbers(next, 0, triangle, 9);
  scene3d_argument_number(next, 1, 3);
  scene3d_update(at(pos), next);
  scene3d_refresh(bundle, root);
  assert(at(geo)->geometry.positions[0] == -1);
  /* Inputs can differ only after a long equal start. */
  double last = skin_weight[11];
  skin_weight[11] = .5;
  attribute(weights, "attributes-skinWeight", skin_weight, 12, 4);
  uint64_t before = at(geo)->geometry.key;
  scene3d_refresh(bundle, root);
  assert(at(geo)->geometry.key != before);
  skin_weight[11] = last;
  attribute(weights, "attributes-skinWeight", skin_weight, 12, 4);
  scene3d_refresh(bundle, root);
  /* Direct setters also invalidate retained geometry, even with the same
   * source pointer, length and unchanged first coordinates. */
  triangle[8] = 4;
  scene3d_argument_numbers(at(pos), 0, triangle, 9);
  assert(scene3d_refresh(bundle, root));
  assert(at(geo)->geometry.positions[8] == 4);
  attribute(pos, "attributes-position", triangle, 9, 3);
  scene3d_refresh(bundle, root);
  triangle[8] = 0;
  scene3d_numbers(at(pos), "array", triangle, 9);
  assert(scene3d_refresh(bundle, root));
  assert(at(geo)->geometry.positions[8] == 0);

  next = scene3d_create("instancedMesh");
  double matrices[32];
  identity(matrices);
  identity(matrices + 16);
  matrices[28] = 3;
  scene3d_numbers(next, "instanceMatrix", matrices, 32);
  scene3d_number(next, "count", 1);
  scene3d_update(at(mesh), next);
  scene3d_refresh(bundle, root);
  assert(at(root)->scene.draw_count == 1);
  next = scene3d_create("instancedMesh");
  scene3d_numbers(next, "instanceMatrix", matrices, 32);
  double colors[] = {1, 0, 0, 0, 1, 0};
  scene3d_numbers(next, "instanceColor", colors, 6);
  scene3d_update(at(mesh), next);
  scene3d_refresh(bundle, root);
  assert(at(root)->scene.draw_count == 2);
  assert(at(root)->scene.draws[1].world[12] == 3);
  assert(at(root)->scene.draws[1].tint[1] == 1);

  /* Immutable sources represent loaded geometry, including baked morphs. */
  Scene3dGeometry source = {.vertex_count = 3};
  source.positions = calloc(9, sizeof(float));
  assert(source.positions);
  next = scene3d_create("bufferGeometry");
  scene3d_geometry_share(next, &source);
  scene3d_update(at(geo), next);
  bundle->node[geo].nkids = 0;
  scene3d_refresh(bundle, root);
  assert(*source.references == 2);
  next = scene3d_create("bufferGeometry");
  scene3d_geometry_share(next, &source);
  scene3d_update(at(geo), next);
  assert(*source.references == 2 && at(geo)->geometry.positions == source.positions);
  Scene3dGeometry morph = {.vertex_count = 3};
  morph.positions = calloc(9, sizeof(float));
  morph.positions[0] = 7;
  next = scene3d_create("bufferGeometry");
  scene3d_geometry_share(next, &morph);
  scene3d_update(at(geo), next);
  assert(*source.references == 1 && *morph.references == 2);
  scene3d_geometry_clear(&source);
  scene3d_geometry_clear(&morph);
  scene3d_refresh(bundle, root);
  assert(at(geo)->geometry.positions[0] == 7);
  scene3d_update(at(geo), scene3d_create("bufferGeometry"));
  scene3d_refresh(bundle, root);
  assert(at(root)->scene.draw_count == 0);
  assert(bundle->scene.nimage == 1 && bundle->scene.npaint == 1);
  for (int i = 0; i < bundle->nnode; i++) {
    scene3d_dispose(at(i));
  }
  free(bundle);
  puts("scene3d retained: passed");
  return 0;
}
