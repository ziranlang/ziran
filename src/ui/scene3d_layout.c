/*
 * Flattens a threeCanvas subtree into a Scene3d frame and answers picking
 * queries with the same matrices the renderer draws with.
 */
#include "scene3d_internal.h"
#include "scene3d_math.h"

#include "../bundle_internal.h"
#include "tree.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  Bundle *bundle;
  Scene3dNode *root;
  int x, y, width, height;
  int managed_colors;
  int has_camera;
  int camera_orthographic;
  double camera_world[16];
  double camera_fov, camera_near, camera_far, camera_zoom;
} Layout;

static float srgb_to_linear(float value) {
  return value < 0.04045f ? value * 0.0773993808f
                          : powf(value * 0.9478672986f + 0.0521327014f, 2.4f);
}

static void resolve_color(const Layout *layout, const Scene3dColorInput *input,
                          float out[3]) {
  for (int i = 0; i < 3; i++) {
    out[i] = layout->managed_colors && !input->linear ? srgb_to_linear(input->rgb[i])
                                                      : input->rgb[i];
  }
}

static int interactive(const Node *node) {
  if (node->event != 0xffff || node->context_event != 0xffff ||
      node->wheel_event != 0xffff) {
    return 1;
  }
  for (int i = 0; i < 6; i++) {
    if (node->pointer_event[i] != 0xffff) {
      return 1;
    }
  }
  return 0;
}

static void rotation_basis(double basis[9], const double m[16]) {
  for (int column = 0; column < 3; column++) {
    double axis[3] = {m[column * 4], m[column * 4 + 1], m[column * 4 + 2]};
    if (!vec3_normalize(axis)) {
      axis[0] = axis[1] = axis[2] = 0;
      axis[column] = 1;
    }
    for (int row = 0; row < 3; row++) {
      basis[column * 3 + row] = axis[row];
    }
  }
}

/* Object3D.lookAt: orient in world space, then remove the parent's rotation. */
static void local_matrix(double out[16], const Scene3dTransform *transform,
                         const double parent[16], int camera) {
  if (!transform->has_look_at) {
    mat4_compose(out, transform->position, transform->rotation, transform->scale);
    return;
  }
  double world_position[3], world_basis[9], parent_basis[9], local_basis[9];
  vec3_transform_point(world_position, parent, transform->position);
  basis_look_at(world_basis, world_position, transform->look_at, camera);
  rotation_basis(parent_basis, parent);
  for (int column = 0; column < 3; column++) {
    for (int row = 0; row < 3; row++) {
      double sum = 0;
      for (int k = 0; k < 3; k++) {
        sum += parent_basis[row * 3 + k] * world_basis[column * 3 + k];
      }
      local_basis[column * 3 + row] = sum;
    }
  }
  mat4_compose_basis(out, transform->position, local_basis, transform->scale);
}

static void add_light(Layout *layout, Scene3dNode *node, const double world[16]) {
  Scene3d *scene = &layout->root->scene;
  if (scene->light_count == layout->root->light_capacity) {
    size_t capacity =
        layout->root->light_capacity ? layout->root->light_capacity * 2 : 8;
    Scene3dLight *lights = realloc(scene->lights, capacity * sizeof *lights);
    if (!lights) {
      scene3d_fail("cannot allocate 3D lights");
    }
    scene->lights = lights;
    layout->root->light_capacity = capacity;
  }
  Scene3dLight *light = &scene->lights[scene->light_count++];
  memset(light, 0, sizeof *light);

  static const int kinds[] = {
      [Scene3dAmbientLight] = Scene3dLightAmbient,
      [Scene3dDirectionalLight] = Scene3dLightDirectional,
      [Scene3dPointLight] = Scene3dLightPoint,
      [Scene3dSpotLight] = Scene3dLightSpot,
      [Scene3dHemisphereLight] = Scene3dLightHemisphere,
  };
  light->kind = kinds[node->kind];

  Scene3dColorInput color = node->color, ground = node->ground;
  double intensity = node->intensity, distance = node->distance, decay = node->decay;
  double angle = node->angle, penumbra = node->penumbra;
  const Scene3dArgument *args = node->args;
  int colors = node->kind == Scene3dHemisphereLight ? 2 : 1;
  for (int i = 0; i < colors; i++) {
    if (args[i].set) {
      if (!args[i].is_text ||
          !scene3d_css_color(args[i].text, i ? ground.rgb : color.rgb)) {
        scene3d_fail("%s args need a color first", scene3d_tag_name(node->kind));
      }
      (i ? &ground : &color)->linear = 0;
    }
  }
  double *numbers[] = {&intensity, &distance,
                       node->kind == Scene3dSpotLight ? &angle : &decay, &penumbra,
                       &decay};
  int limit = node->kind == Scene3dSpotLight    ? 5
              : node->kind == Scene3dPointLight ? 3
                                                : 1;
  for (int i = 0; i < SCENE3D_MAX_ARGS - colors; i++) {
    const Scene3dArgument *a = &args[colors + i];
    if (!a->set) {
      continue;
    }
    if (i >= limit || a->is_text || a->numbers) {
      scene3d_fail("%s has an unsupported constructor argument",
                   scene3d_tag_name(node->kind));
    }
    *numbers[i] = a->number;
  }

  resolve_color(layout, &color, light->color);
  resolve_color(layout, &ground, light->ground);
  light->intensity = (float)intensity;
  light->distance = (float)distance;
  light->decay = (float)decay;
  light->cone_cos = (float)cos(angle);
  light->penumbra_cos = (float)cos(angle * (1 - penumbra));

  double origin[3] = {0, 0, 0}, position[3];
  vec3_transform_point(position, world, origin);
  for (int i = 0; i < 3; i++) {
    light->position[i] = (float)position[i];
  }
  double direction[3] = {position[0], position[1], position[2]};
  if (!vec3_normalize(direction)) {
    direction[1] = 1;
  }
  for (int i = 0; i < 3; i++) {
    light->direction[i] = (float)direction[i];
  }
}

static void resolve_material(Layout *layout, Scene3dNode *node) {
  Scene3dMaterial *material = &node->material;
  resolve_color(layout, &node->color, material->color);
  if (node->emissive.set) {
    resolve_color(layout, &node->emissive, material->emissive);
  } else {
    material->emissive[0] = material->emissive[1] = material->emissive[2] = 0;
  }
  for (size_t i = 0; i < material->uniform_count; i++) {
    Scene3dUniform *uniform = &material->uniforms[i];
    if (uniform->source) {
      scene3d_uniform_refresh(uniform);
    } else if (uniform->color) {
      Scene3dColorInput raw = {.linear = 0};
      memcpy(raw.rgb, uniform->raw, sizeof raw.rgb);
      resolve_color(layout, &raw, uniform->values);
    }
  }
  if (material->kind == Scene3dMaterialShader ||
      material->kind == Scene3dMaterialRawShader) {
    material->vertex_shader =
        node->vertex_shader ? node->vertex_shader
                            : "void main() {\n"
                              "  gl_Position = projectionMatrix * modelViewMatrix * "
                              "vec4(position, 1.0);\n"
                              "}\n";
    material->fragment_shader = node->fragment_shader
                                    ? node->fragment_shader
                                    : "void main() {\n"
                                      "  gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0);\n"
                                      "}\n";
    if (material->kind == Scene3dMaterialRawShader &&
        (!node->vertex_shader || !node->fragment_shader)) {
      scene3d_fail("rawShaderMaterial needs vertexShader and fragmentShader");
    }
  }
}

static const char *default_attach(int kind) {
  return scene3d_is_geometry(kind)   ? "geometry"
         : scene3d_is_material(kind) ? "material"
                                     : NULL;
}

static void add_draw(Layout *layout, int index, const double world[16],
                     const Scene3dGeometry *geometry, const Scene3dMaterial *material,
                     const float *tint, int primitive, int pickable) {
  Scene3dNode *root = layout->root;
  Scene3d *scene = &root->scene;
  if (scene->draw_count == root->draw_capacity) {
    size_t capacity = root->draw_capacity ? root->draw_capacity * 2 : 32;
    Scene3dDraw *draws = realloc(scene->draws, capacity * sizeof *draws);
    int *pick = realloc(root->draw_pickable, capacity * sizeof *pick);
    if (!draws || !pick) {
      scene3d_fail("cannot allocate 3D draws");
    }
    scene->draws = draws;
    root->draw_pickable = pick;
    root->draw_capacity = capacity;
  }
  Scene3dDraw *draw = &scene->draws[scene->draw_count];
  root->draw_pickable[scene->draw_count] = pickable;
  scene->draw_count++;
  mat4_to_float(draw->world, world);
  draw->geometry = geometry;
  draw->material = material;
  for (int i = 0; i < 3; i++) {
    draw->tint[i] = tint ? tint[i] : 1;
  }
  draw->primitive = primitive;
  draw->billboard = layout->bundle->node[index].scene3d->kind == Scene3dSprite;
  draw->render_order = layout->bundle->node[index].scene3d->render_order;
  draw->node = index;
}

static void register_target(Layout *layout, int index) {
  Bundle *b = layout->bundle;
  Node *node = &b->node[index];
  node->x = layout->x;
  node->y = layout->y;
  node->w = layout->width;
  node->h = layout->height;
  int at = -1;
  for (int i = 0; i < b->scene.nbutton; i++) {
    if (b->scene.button[i].owner == b && b->scene.button[i].kind == 10 &&
        b->scene.button[i].arg == index) {
      at = i;
      break;
    }
  }
  if (at < 0) {
    if (b->scene.nbutton >= MAX_BUTTON) {
      scene3d_fail("too many interactive 3D objects");
    }
    app_room(&b->scene, APP_ROOM_BUTTON, b->scene.nbutton + 1);
    at = b->scene.nbutton++;
  }
  b->scene.button[at] = (AppButton){.x = layout->x,
                                    .y = layout->y,
                                    .w = layout->width,
                                    .h = layout->height,
                                    .event = node->event,
                                    .arg = index,
                                    .owner = b,
                                    .kind = 10};
}

/* Keep exact input bytes, rather than a hash: a collision must never retain
 * an old pose or attribute buffer. No dependency stores a borrowed pointer. */
typedef struct {
  const unsigned char *retained; /* The last inputs while they still match. */
  size_t retained_size;
  unsigned char *data; /* Written from the first difference on. */
  size_t size, capacity;
} GeometryInputs;

/* The retained bytes end or differ here. Copy the ones that matched. */
static void input_differs(GeometryInputs *inputs) {
  inputs->capacity = inputs->retained_size > 512 ? inputs->retained_size : 512;
  if (inputs->capacity < inputs->size) {
    inputs->capacity = inputs->size;
  }
  inputs->data = malloc(inputs->capacity);
  if (!inputs->data) {
    scene3d_fail("cannot allocate 3D geometry inputs");
  }
  if (inputs->size) {
    memcpy(inputs->data, inputs->retained, inputs->size);
  }
}

static void input_bytes(GeometryInputs *inputs, const void *data, size_t size) {
  if (!size) {
    return;
  }
  if (size > SIZE_MAX - inputs->size) {
    scene3d_fail("3D geometry inputs are too large");
  }
  if (!inputs->data) {
    if (size <= inputs->retained_size - inputs->size &&
        !memcmp(inputs->retained + inputs->size, data, size)) {
      inputs->size += size;
      return;
    }
    input_differs(inputs);
  }
  size_t needed = inputs->size + size;
  if (needed > inputs->capacity) {
    size_t capacity = needed > SIZE_MAX / 2 ? needed : needed * 2;
    unsigned char *next = realloc(inputs->data, capacity);
    if (!next) {
      scene3d_fail("cannot allocate 3D geometry inputs");
    }
    inputs->data = next;
    inputs->capacity = capacity;
  }
  memcpy(inputs->data + inputs->size, data, size);
  inputs->size = needed;
}

#define INPUT(value) input_bytes(inputs, &(value), sizeof(value))

static void input_array(GeometryInputs *inputs, const void *data, size_t count,
                        size_t size) {
  int present = data != NULL;
  INPUT(present);
  INPUT(count);
  if (present) {
    if (count > SIZE_MAX / size) {
      scene3d_fail("3D geometry inputs are too large");
    }
    input_bytes(inputs, data, count * size);
  }
}

static void input_node(GeometryInputs *inputs, const Scene3dNode *node) {
  INPUT(node->kind);
  size_t length = node->attach ? strlen(node->attach) + 1 : 0;
  input_array(inputs, node->attach, length, 1);
  for (int i = 0; i < SCENE3D_MAX_ARGS; i++) {
    const Scene3dArgument *a = &node->args[i];
    INPUT(a->set);
    INPUT(a->is_text);
    INPUT(a->number);
    length = a->text ? strlen(a->text) + 1 : 0;
    input_array(inputs, a->text, length, 1);
  }
  INPUT(node->item_size);
  INPUT(node->numeric_revision);
}

static void prepare_geometry(Bundle *b, int index, int primitive) {
  Node *node = &b->node[index];
  Scene3dNode *s = node->scene3d;
  Scene3dNode *mesh = b->node[node->parent].scene3d;
  /* Shared geometry is already resolved (including baked morph targets).
   * Its immutable source is replaced by update, never rebuilt from children. */
  if (s->geometry.references) {
    s->primitive = primitive;
    return;
  }
  GeometryInputs value = {.retained = s->geometry_inputs,
                          .retained_size =
                              s->geometry_inputs ? s->geometry_inputs_size : 0},
                 *inputs = &value;
  INPUT(primitive);
  INPUT(mesh->kind);
  input_array(inputs, mesh->bone_matrices, mesh->bone_count * 16,
              sizeof *mesh->bone_matrices);
  input_node(inputs, s);
  INPUT(node->nkids);
  for (int k = 0; k < node->nkids; k++) {
    Scene3dNode *attribute = b->node[node->kids[k]].scene3d;
    if (!attribute || attribute->kind != Scene3dBufferAttribute ||
        s->kind != Scene3dBufferGeometry) {
      scene3d_fail("geometry children must be bufferAttribute elements");
    }
    input_node(inputs, attribute);
  }
  /* A shorter description can match the start of the retained one. */
  if (!value.data && value.size != value.retained_size) {
    input_differs(inputs);
  }
  if (value.data) {
    if (s->geometry_inputs) {
      scene3d_geometry_clear(&s->geometry);
      s->geometry_ready = 0;
    }
    free(s->geometry_inputs);
    s->geometry_inputs = value.data;
    s->geometry_inputs_size = value.size;
  }
  s->primitive = primitive;
}

#undef INPUT

static void traverse(Layout *layout, int index, const double parent[16], int pickable);

/* primitive is what the owning object draws, or -1 when it draws nothing. */
static void traverse_children(Layout *layout, int index, const double world[16],
                              int pickable, int primitive) {
  int mesh = primitive >= 0;
  Node *node = &layout->bundle->node[index];
  const Scene3dGeometry *geometry = NULL;
  const Scene3dMaterial *material = NULL;

  for (int k = 0; k < node->nkids; k++) {
    int child = node->kids[k];
    Scene3dNode *s = layout->bundle->node[child].scene3d;
    if (!s) {
      scene3d_fail("%s children must be three elements",
                   scene3d_tag_name(node->scene3d->kind));
    }
    if (scene3d_is_geometry(s->kind) || scene3d_is_material(s->kind)) {
      const char *attach = s->attach ? s->attach : default_attach(s->kind);
      if (!mesh) {
        scene3d_fail("%s must be inside a mesh, line or points object",
                     scene3d_tag_name(s->kind));
      }
      if (strcmp(attach, default_attach(s->kind))) {
        scene3d_fail("unsupported attach %s for %s", attach, scene3d_tag_name(s->kind));
      }
      if (scene3d_is_geometry(s->kind)) {
        if (geometry) {
          scene3d_fail("a mesh takes one geometry");
        }
        prepare_geometry(layout->bundle, child, primitive);
        scene3d_geometry_build(layout->bundle, child, s);
        geometry = &s->geometry;
      } else {
        if (material) {
          scene3d_fail("a mesh takes one material");
        }
        if (layout->bundle->node[child].nkids) {
          scene3d_fail("%s does not take children", scene3d_tag_name(s->kind));
        }
        resolve_material(layout, s);
        material = &s->material;
      }
      continue;
    }
    traverse(layout, child, world, pickable);
  }

  if (node->scene3d->kind == Scene3dSprite) {
    scene3d_geometry_sprite(node->scene3d);
    geometry = &node->scene3d->geometry;
  }
  if (mesh && geometry && geometry->vertex_count) {
    static const Scene3dMaterial default_material = {.kind = Scene3dMaterialBasic,
                                                     .color = {1, 1, 1},
                                                     .opacity = 1,
                                                     .depth_test = 1,
                                                     .depth_write = 1,
                                                     .tone_mapped = 1,
                                                     .fog = 1,
                                                     .roughness = 1,
                                                     .emissive_intensity = 1,
                                                     .size = 1,
                                                     .line_width = 1,
                                                     .size_attenuation = 1};
    if (!material) {
      material = &default_material;
    }
    const Scene3dNode *owner = node->scene3d;
    if (owner->kind == Scene3dInstancedMesh) {
      /* One draw per instance, each with its own matrix below this object. */
      size_t count = owner->instance_matrix_count;
      if (owner->has_instance_limit && owner->instance_limit < count) {
        count = owner->instance_limit;
      }
      for (size_t i = 0; i < count; i++) {
        double placed[16];
        mat4_multiply(placed, world, owner->instance_matrices + i * 16);
        add_draw(layout, index, placed, geometry, material,
                 i < owner->instance_color_count ? owner->instance_colors + i * 3
                                                 : NULL,
                 primitive, pickable);
      }
      pickable = pickable && count;
    } else {
      add_draw(layout, index, world, geometry, material, NULL, primitive, pickable);
    }
    if (pickable) {
      register_target(layout, index);
    }
  }
}

static void scene_setting(Layout *layout, Scene3dNode *node) {
  Scene3d *scene = &layout->root->scene;
  const char *attach = node->attach ? node->attach : "";
  if (node->kind == Scene3dColor) {
    if (strcmp(attach, "background") || !node->args[0].set || !node->args[0].is_text ||
        node->args[1].set) {
      scene3d_fail("color needs attach=\"background\" and one color argument");
    }
    Scene3dColorInput input = {.linear = 0};
    if (!scene3d_css_color(node->args[0].text, input.rgb)) {
      scene3d_fail("invalid background color %s", node->args[0].text);
    }
    resolve_color(layout, &input, scene->background);
    scene->has_background = 1;
    return;
  }
  if (strcmp(attach, "fog") || !node->args[0].set || !node->args[0].is_text) {
    scene3d_fail("fog needs attach=\"fog\" and args [color, near, far]");
  }
  Scene3dColorInput input = {.linear = 0};
  if (!scene3d_css_color(node->args[0].text, input.rgb)) {
    scene3d_fail("invalid fog color %s", node->args[0].text);
  }
  resolve_color(layout, &input, scene->fog_color);
  for (int i = 1; i < 3; i++) {
    if (node->args[i].set && (node->args[i].is_text || node->args[i].numbers)) {
      scene3d_fail("fog near and far must be numbers");
    }
  }
  scene->fog_near = node->args[1].set ? (float)node->args[1].number : 1;
  scene->fog_far = node->args[2].set ? (float)node->args[2].number : 1000;
  scene->has_fog = 1;
}

static void traverse(Layout *layout, int index, const double parent[16], int pickable) {
  Node *node = &layout->bundle->node[index];
  Scene3dNode *s = node->scene3d;
  node->x = node->y = node->w = node->h = 0;
  if (!s || s->kind == Scene3dRoot) {
    scene3d_fail("threeCanvas children must be three elements");
  }
  if (s->kind == Scene3dColor || s->kind == Scene3dFog) {
    if (node->nkids) {
      scene3d_fail("%s does not take children", scene3d_tag_name(s->kind));
    }
    scene_setting(layout, s);
    return;
  }
  if (!scene3d_is_object(s->kind)) {
    scene3d_fail("%s must be inside a mesh, line or points object",
                 scene3d_tag_name(s->kind));
  }
  if (s->attach) {
    scene3d_fail("%s does not support attach", scene3d_tag_name(s->kind));
  }
  if (!s->visible) {
    return;
  }

  double local[16], world[16];
  local_matrix(local, &s->transform, parent,
               scene3d_is_camera(s->kind) || scene3d_is_light(s->kind));
  mat4_multiply(world, parent, local);
  pickable |= interactive(node);

  if (scene3d_is_camera(s->kind)) {
    if (s->args[0].set && s->kind == Scene3dOrthographicCamera) {
      scene3d_fail("orthographicCamera args are not supported; it fills the canvas");
    }
    if (s->kind == Scene3dPerspectiveCamera) {
      for (int i = 0; i < SCENE3D_MAX_ARGS; i++) {
        if (s->args[i].set && (i > 3 || s->args[i].is_text || s->args[i].numbers)) {
          scene3d_fail("perspectiveCamera args are [fov, aspect, near, far]");
        }
      }
      s->fov = s->args[0].set ? s->args[0].number : s->fov;
      s->near = s->args[2].set ? s->args[2].number : s->near;
      s->far = s->args[3].set ? s->args[3].number : s->far;
    }
    if (s->make_default && !layout->has_camera) {
      layout->has_camera = 1;
      layout->camera_orthographic = s->kind == Scene3dOrthographicCamera;
      memcpy(layout->camera_world, world, sizeof world);
      layout->camera_fov = s->fov;
      layout->camera_near = s->near;
      layout->camera_far = s->far;
      layout->camera_zoom = s->zoom;
    }
  } else if (scene3d_is_light(s->kind)) {
    add_light(layout, s, world);
  }
  traverse_children(layout, index, world, pickable, scene3d_primitive(s->kind));
}

/* Turn each sprite's quad to the camera, as three.js does in its sprite
 * vertex shader: scale by the object's world scale, rotate around the view
 * axis and anchor the chosen center on the object's position. */
static void face_camera(const Layout *layout, Scene3dDraw *draw) {
  const Scene3dNode *sprite = layout->bundle->node[draw->node].scene3d;
  const Scene3dMaterial *material = draw->material;
  const double *camera = layout->camera_world;
  double axes[3][3], position[3], scale[2];
  for (int axis = 0; axis < 3; axis++) {
    for (int i = 0; i < 3; i++) {
      axes[axis][i] = camera[axis * 4 + i];
    }
    vec3_normalize(axes[axis]);
  }
  for (int i = 0; i < 3; i++) {
    position[i] = draw->world[12 + i];
  }
  for (int column = 0; column < 2; column++) {
    double axis[3] = {draw->world[column * 4], draw->world[column * 4 + 1],
                      draw->world[column * 4 + 2]};
    scale[column] = vec3_length(axis);
  }
  if (!material->size_attenuation && !layout->camera_orthographic) {
    double depth = 0;
    for (int i = 0; i < 3; i++) {
      depth -= (position[i] - camera[12 + i]) * axes[2][i];
    }
    scale[0] *= depth;
    scale[1] *= depth;
  }
  double c = cos(material->rotation), s = sin(material->rotation), world[16] = {0};
  for (int i = 0; i < 3; i++) {
    world[i] = (c * axes[0][i] + s * axes[1][i]) * scale[0];
    world[4 + i] = (c * axes[1][i] - s * axes[0][i]) * scale[1];
    world[8 + i] = axes[2][i];
    world[12 + i] = position[i] - (sprite->center[0] - 0.5) * world[i] -
                    (sprite->center[1] - 0.5) * world[4 + i];
  }
  world[15] = 1;
  mat4_to_float(draw->world, world);
}

static void default_camera(Layout *layout) {
  Scene3dNode *root = layout->root;
  const Scene3dCameraSettings *settings = &root->camera;
  Scene3dTransform transform = settings->transform;
  if (!settings->has_position) {
    transform.position[0] = transform.position[1] = 0;
    transform.position[2] = 5;
  }
  if (!settings->has_rotation && !transform.has_look_at) {
    transform.has_look_at = 1;
    transform.look_at[0] = transform.look_at[1] = transform.look_at[2] = 0;
  }
  double identity[16];
  mat4_identity(identity);
  local_matrix(layout->camera_world, &transform, identity, 1);
  layout->camera_orthographic = root->orthographic;
  layout->camera_fov = settings->has_fov ? settings->fov : 75;
  layout->camera_near = settings->has_near ? settings->near : 0.1;
  layout->camera_far = settings->has_far ? settings->far : 1000;
  layout->camera_zoom = settings->has_zoom ? settings->zoom : 1;
}

static uint64_t canvas_id(const Node *node) {
  const char *id = ui_node_id(node);
  uint64_t hash = 14695981039346656037ull;
  for (const char *c = id; *c; c++) {
    hash = (hash ^ (unsigned char)*c) * 1099511628211ull;
  }
  return *id ? hash : 0;
}

static void compute_scene(Bundle *b, int index, int x, int y, int width, int height) {
  Node *root_node = &b->node[index];
  Scene3dNode *root = root_node->scene3d;
  if (!root || root->kind != Scene3dRoot) {
    scene3d_fail("three elements must be inside threeCanvas");
  }

  Scene3d *scene = &root->scene;
  scene->hashed = NULL;
  scene->canvas = canvas_id(root_node);
  scene->draw_count = 0;
  scene->light_count = 0;
  scene->has_background = 0;
  scene->has_fog = 0;
  scene->width = width;
  scene->height = height;
  scene->dpr = root->dpr;
  scene->single_sample = root->single_sample;
  scene->multisample = root->multisample && !root->single_sample;
  scene->tone_mapping = !root->flat;
  scene->output_srgb = !root->linear;
  root->frame_revision = scene3d_revision();
  root->scene_x = x;
  root->scene_y = y;
  root->pick_generation =
      (root->pick_generation == INT_MAX) ? 0 : root->pick_generation + 1;
  root->pick_valid = 0;

  Layout layout = {.bundle = b,
                   .root = root,
                   .x = x,
                   .y = y,
                   .width = width,
                   .height = height,
                   .managed_colors = !root->linear};
  double identity[16];
  mat4_identity(identity);
  for (int k = 0; k < root_node->nkids; k++) {
    traverse(&layout, root_node->kids[k], identity, 0);
  }
  if (!layout.has_camera) {
    default_camera(&layout);
  }
  for (size_t i = 0; i < scene->draw_count; i++) {
    if (scene->draws[i].billboard) {
      face_camera(&layout, &scene->draws[i]);
    }
  }
  if (width <= 0 || height <= 0) {
    return;
  }

  double projection[16], view[16];
  double zoom = layout.camera_zoom > 0 ? layout.camera_zoom : 1;
  const Scene3dCameraSettings *settings = &root->camera;
  int offset = !layout.has_camera && settings->view_fields;
  if (offset && settings->view_fields != 63) {
    scene3d_fail("camera view needs fullWidth, fullHeight, offsetX, offsetY, width "
                 "and height");
  }
  if (offset && (settings->view[0] <= 0 || settings->view[1] <= 0)) {
    scene3d_fail("camera view fullWidth and fullHeight must be positive");
  }
  if (layout.camera_orthographic) {
    double half_width = width / (2 * zoom), half_height = height / (2 * zoom);
    double left = -half_width, right = half_width, top = half_height,
           bottom = -half_height;
    if (offset) {
      double scale_w = (right - left) / settings->view[0];
      double scale_h = (top - bottom) / settings->view[1];
      left += scale_w * settings->view[2];
      right = left + scale_w * settings->view[4];
      top -= scale_h * settings->view[3];
      bottom = top - scale_h * settings->view[5];
    }
    mat4_orthographic(projection, left, right, top, bottom, layout.camera_near,
                      layout.camera_far);
  } else if (offset) {
    double near = layout.camera_near;
    double top = near * tan(layout.camera_fov * M_PI / 360.0) / zoom;
    double frame_height = 2 * top, frame_width = (double)width / height * frame_height;
    double left = -0.5 * frame_width;
    left += settings->view[2] * frame_width / settings->view[0];
    top -= settings->view[3] * frame_height / settings->view[1];
    frame_width *= settings->view[4] / settings->view[0];
    frame_height *= settings->view[5] / settings->view[1];
    mat4_frustum(projection, left, left + frame_width, top, top - frame_height, near,
                 layout.camera_far);
  } else {
    mat4_perspective(projection, layout.camera_fov, (double)width / height,
                     layout.camera_near, layout.camera_far, zoom);
  }
  if (!mat4_invert(view, layout.camera_world)) {
    scene3d_fail("the 3D camera transform cannot be inverted");
  }
  mat4_to_float(scene->projection, projection);
  mat4_to_float(scene->view, view);
  mat4_to_float(scene->camera_world, layout.camera_world);
  scene->orthographic = layout.camera_orthographic;
  for (int i = 0; i < 3; i++) {
    scene->camera_position[i] = (float)layout.camera_world[12 + i];
  }

  double view_projection[16];
  mat4_multiply(view_projection, projection, view);
  if (!mat4_invert(root->inverse_view_projection, view_projection)) {
    scene3d_fail("the 3D camera projection cannot be inverted");
  }
}

/* The damage check and the GPU snapshot of this frame ask for it again. */
static void retain_hash(Scene3dNode *root) {
  root->rendered_hash = root->scene.frame_hash = scene3d_frame_hash(&root->scene);
  root->scene.hashed = &root->scene;
}

void scene3d_layout(Bundle *b, int index, int x, int y, int width, int height) {
  compute_scene(b, index, x, y, width, height);
  retain_hash(b->node[index].scene3d);
  if (width <= 0 || height <= 0) {
    return;
  }
  Scene3d *scene = &b->node[index].scene3d->scene;
  if (b->scene.nimage >= MAX_IMAGE || b->scene.npaint >= MAX_PAINT) {
    scene3d_fail("too many images in the scene");
  }
  app_room(&b->scene, APP_ROOM_IMAGE, b->scene.nimage + 1);
  app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
  int at = b->scene.nimage++;
  b->scene.image[at] = (AppImage){.scene3d = scene,
                                  .scene_dpr = scene->dpr,
                                  .scene_single_sample = scene->single_sample,
                                  .scene_multisample = scene->multisample,
                                  .x = x,
                                  .y = y,
                                  .w = width,
                                  .h = height};
  b->scene.paint[b->scene.npaint++] = (AppPaint){.kind = PaintImage, .index = at};
}

int scene3d_refresh(Bundle *b, int index) {
  Scene3dNode *root = b->node[index].scene3d;
  if (!root || root->kind != Scene3dRoot) {
    scene3d_fail("scene3d_refresh needs a threeCanvas");
  }
  AppImage *image = NULL;
  for (int i = 0; i < b->scene.nimage; i++) {
    if (b->scene.image[i].scene3d == &root->scene) {
      image = &b->scene.image[i];
      break;
    }
  }
  if (!image) {
    scene3d_fail("scene3d_refresh needs an existing canvas image");
  }
  /* Disable previous targets, including objects now hidden or removed. Reuse
   * their slots during traversal; preserve unrelated 2D hit targets. */
  for (int i = 0; i < b->scene.nbutton; i++) {
    AppButton *button = &b->scene.button[i];
    if (button->owner != b || button->kind != 10) {
      continue;
    }
    for (int at = button->arg; at >= 0; at = b->node[at].parent) {
      if (at == index) {
        button->w = button->h = 0;
        break;
      }
    }
  }
  uint64_t previous = root->rendered_hash;
  compute_scene(b, index, image->x, image->y, image->w, image->h);
  retain_hash(root);
  image->scene3d = &root->scene;
  image->scene_dpr = root->scene.dpr;
  image->scene_single_sample = root->scene.single_sample;
  image->scene_multisample = root->scene.multisample;
  /* PaintImage already references this image slot, retaining paint order. */
  return previous != root->rendered_hash;
}

static int intersect_triangle(const double origin[3], const double direction[3],
                              const double a[3], const double b[3], const double c[3],
                              int cull, double *distance) {
  double edge1[3], edge2[3], normal[3], diff[3], cross_value[3];
  for (int i = 0; i < 3; i++) {
    edge1[i] = b[i] - a[i];
    edge2[i] = c[i] - a[i];
    diff[i] = origin[i] - a[i];
  }
  normal[0] = edge1[1] * edge2[2] - edge1[2] * edge2[1];
  normal[1] = edge1[2] * edge2[0] - edge1[0] * edge2[2];
  normal[2] = edge1[0] * edge2[1] - edge1[1] * edge2[0];

  double ddn =
      direction[0] * normal[0] + direction[1] * normal[1] + direction[2] * normal[2];
  double sign;
  if (ddn > 0) {
    if (cull) {
      return 0;
    }
    sign = 1;
  } else if (ddn < 0) {
    sign = -1;
    ddn = -ddn;
  } else {
    return 0;
  }

  cross_value[0] = diff[1] * edge2[2] - diff[2] * edge2[1];
  cross_value[1] = diff[2] * edge2[0] - diff[0] * edge2[2];
  cross_value[2] = diff[0] * edge2[1] - diff[1] * edge2[0];
  double ddq_e2 =
      sign * (direction[0] * cross_value[0] + direction[1] * cross_value[1] +
              direction[2] * cross_value[2]);
  if (ddq_e2 < 0) {
    return 0;
  }
  cross_value[0] = edge1[1] * diff[2] - edge1[2] * diff[1];
  cross_value[1] = edge1[2] * diff[0] - edge1[0] * diff[2];
  cross_value[2] = edge1[0] * diff[1] - edge1[1] * diff[0];
  double dde1_q =
      sign * (direction[0] * cross_value[0] + direction[1] * cross_value[1] +
              direction[2] * cross_value[2]);
  if (dde1_q < 0 || ddq_e2 + dde1_q > ddn) {
    return 0;
  }
  double qdn =
      -sign * (diff[0] * normal[0] + diff[1] * normal[1] + diff[2] * normal[2]);
  if (qdn < 0) {
    return 0;
  }
  *distance = qdn / ddn;
  return 1;
}

static void corner(double out[3], const Scene3dGeometry *geometry, uint32_t index) {
  for (int i = 0; i < 3; i++) {
    out[i] = geometry->positions[(size_t)index * 3 + i];
  }
}

static int intersect_draw(const Scene3dDraw *draw, const double origin[3],
                          const double direction[3], double *nearest) {
  double world[16], inverse[16];
  for (int i = 0; i < 16; i++) {
    world[i] = draw->world[i];
  }
  if (!mat4_invert(inverse, world)) {
    return 0;
  }
  double local_origin[3], local_direction[3];
  vec3_transform_point(local_origin, inverse, origin);
  vec3_transform_direction(local_direction, inverse, direction);

  const Scene3dGeometry *geometry = draw->geometry;
  int side = draw->material->side;
  size_t triangles =
      geometry->index_count ? geometry->index_count / 3 : geometry->vertex_count / 3;
  int hit = 0;
  for (size_t t = 0; t < triangles; t++) {
    uint32_t ia = geometry->index_count ? geometry->indices[t * 3] : (uint32_t)(t * 3);
    uint32_t ib =
        geometry->index_count ? geometry->indices[t * 3 + 1] : (uint32_t)(t * 3 + 1);
    uint32_t ic =
        geometry->index_count ? geometry->indices[t * 3 + 2] : (uint32_t)(t * 3 + 2);
    double a[3], b[3], c[3], distance;
    corner(a, geometry, ia);
    corner(b, geometry, ib);
    corner(c, geometry, ic);
    int found =
        side == Scene3dBackSide
            ? intersect_triangle(local_origin, local_direction, c, b, a, 1, &distance)
            : intersect_triangle(local_origin, local_direction, a, b, c,
                                 side == Scene3dFrontSide, &distance);
    if (found && distance < *nearest) {
      *nearest = distance;
      hit = 1;
    }
  }
  return hit;
}

/* Project in homogeneous coordinates so a line crossing the near plane can
 * be clipped before the perspective divide. The fourth component also gives
 * the view depth used for perspective point sizes. */
static void clip_vertex(double out[4], const double matrix[16], const float *p) {
  for (int row = 0; row < 4; row++) {
    out[row] = matrix[row] * p[0] + matrix[row + 4] * p[1] + matrix[row + 8] * p[2] +
               matrix[row + 12];
  }
}

static int clip_depth(double a[4], double b[4], double *start, double *end) {
  for (int sign = -1; sign <= 1; sign += 2) {
    double d0 = a[3] + sign * a[2], d1 = b[3] + sign * b[2];
    if (d0 < 0 && d1 < 0) {
      return 0;
    }
    if (d0 < 0 || d1 < 0) {
      double t = d0 / (d0 - d1);
      for (int j = 0; j < 4; j++) {
        (d0 < 0 ? a : b)[j] = a[j] + t * (b[j] - a[j]);
      }
      double fraction = *start + t * (*end - *start);
      if (d0 < 0) {
        *start = fraction;
      } else {
        *end = fraction;
      }
    }
  }
  return a[3] > 0 && b[3] > 0;
}

/* Compare the pointer to the projected stroke or square in canvas pixels.
 * Recover ray distance from depth so meshes and strokes share one ordering. */
static int intersect_stroke(const Scene3dNode *root, const Scene3dDraw *draw, double x,
                            double y, const double origin[3], double *nearest) {
  const Scene3d *scene = &root->scene;
  const Scene3dGeometry *g = draw->geometry;
  const Scene3dMaterial *m = draw->material;
  double world[16], view[16], projection[16], matrix[16];
  for (int j = 0; j < 16; j++) {
    world[j] = draw->world[j];
    view[j] = scene->view[j];
    projection[j] = scene->projection[j];
  }
  mat4_multiply(matrix, view, world);
  mat4_multiply(matrix, projection, matrix);
  int points = draw->primitive == Scene3dPointList;
  size_t count = g->index_count ? g->index_count : g->vertex_count;
  size_t step = draw->primitive == Scene3dLineList ? 2 : 1;
  int hit = 0;
  for (size_t i = 0; i < count; i += step) {
    size_t next = points ? i : i + 1;
    if (next == count && draw->primitive != Scene3dLineRing) {
      break;
    }
    next = next == count ? 0 : next;
    size_t ia = g->index_count ? g->indices[i] : i;
    size_t ib = g->index_count ? g->indices[next] : next;
    double a[4], b[4], start = 0, end = 1;
    clip_vertex(a, matrix, g->positions + 3 * ia);
    clip_vertex(b, matrix, g->positions + 3 * ib);
    if (!clip_depth(a, b, &start, &end)) {
      continue;
    }
    double dx = (x - a[0] / a[3]) * scene->width * .5;
    double dy = (y - a[1] / a[3]) * scene->height * .5;
    double depth = a[2] / a[3];
    if (points) {
      double size = m->size;
      if (m->size_attenuation && !scene->orthographic) {
        size *= scene->height * .5 / a[3];
      }
      if (fabs(dx) > size * .5 || fabs(dy) > size * .5) {
        continue;
      }
    } else {
      double vx = (b[0] / b[3] - a[0] / a[3]) * scene->width * .5;
      double vy = (b[1] / b[3] - a[1] / a[3]) * scene->height * .5;
      double length2 = vx * vx + vy * vy;
      if (!length2) {
        continue;
      }
      double t = (vx * dx + vy * dy) / length2;
      if (t < 0 || t > 1 || hypot(dx - t * vx, dy - t * vy) > m->line_width * .5) {
        continue;
      }
      double period = m->dash_size + m->gap_size;
      if (period > 0 && g->line_distances) {
        double fraction =
            start + (end - start) * t * a[3] / ((1 - t) * b[3] + t * a[3]);
        double along = m->dash_scale * ((1 - fraction) * g->line_distances[ia] +
                                        fraction * g->line_distances[ib]);
        if (along - floor(along / period) * period > m->dash_size) {
          continue;
        }
      }
      depth += t * (b[2] / b[3] - depth);
    }
    double ndc[3] = {x, y, depth}, point[3];
    vec3_project(point, root->inverse_view_projection, ndc);
    for (int j = 0; j < 3; j++) {
      point[j] -= origin[j];
    }
    double distance = vec3_length(point);
    if (distance < *nearest) {
      *nearest = distance;
      hit = 1;
    }
  }
  return hit;
}

static int pick(const Bundle *b, int root_index, int x, int y) {
  const Node *root_node = &b->node[root_index];
  Scene3dNode *root = root_node->scene3d;
  if (root->frame_revision != scene3d_revision()) {
    scene3d_refresh((Bundle *)b, root_index);
  }
  if (root->scene.width <= 0 || root->scene.height <= 0) {
    return -1;
  }
  if (root->pick_valid && root->pick_x == x && root->pick_y == y) {
    return root->pick_node;
  }

  const Scene3d *scene = &root->scene;
  double ndc_x = ((x - root->scene_x) + 0.5) / scene->width * 2 - 1;
  double ndc_y = -(((y - root->scene_y) + 0.5) / scene->height * 2 - 1);
  double near_point[3] = {ndc_x, ndc_y, -1}, far_point[3] = {ndc_x, ndc_y, 1};
  double origin[3], target[3], direction[3];
  vec3_project(origin, root->inverse_view_projection, near_point);
  vec3_project(target, root->inverse_view_projection, far_point);
  for (int i = 0; i < 3; i++) {
    direction[i] = target[i] - origin[i];
  }

  int result = -1;
  if (vec3_normalize(direction)) {
    double nearest = DBL_MAX;
    for (size_t i = 0; i < scene->draw_count; i++) {
      if (!root->draw_pickable[i]) {
        continue;
      }
      const Scene3dDraw *draw = &scene->draws[i];
      int hit = draw->primitive == Scene3dTriangles
                    ? intersect_draw(draw, origin, direction, &nearest)
                    : intersect_stroke(root, draw, ndc_x, ndc_y, origin, &nearest);
      if (hit) {
        result = draw->node;
      }
    }
  }
  root->pick_x = x;
  root->pick_y = y;
  root->pick_node = result;
  root->pick_valid = 1;
  return result;
}

int scene3d_hit(const Bundle *b, int index, int x, int y) {
  const Node *node = &b->node[index];
  if (!node->scene3d || node->scene3d->kind == Scene3dRoot) {
    return 1;
  }
  int root = node->parent;
  while (root >= 0 &&
         !(b->node[root].scene3d && b->node[root].scene3d->kind == Scene3dRoot)) {
    root = b->node[root].parent;
  }
  if (root < 0) {
    return 0;
  }
  int hit = pick(b, root, x, y);
  for (int at = hit; at >= 0 && at != root; at = b->node[at].parent) {
    if (at == index) {
      return 1;
    }
  }
  return 0;
}

static uint64_t mix(uint64_t hash, const void *data, size_t length) {
  const unsigned char *bytes = data;
  uint64_t word;
  hash ^= length;
  for (; length >= sizeof word; bytes += sizeof word, length -= sizeof word) {
    memcpy(&word, bytes, sizeof word);
    hash = (hash ^ word) * 0xff51afd7ed558ccdull;
    hash ^= hash >> 32;
  }
  word = 0;
  memcpy(&word, bytes, length);
  hash = (hash ^ word) * 0xc4ceb9fe1a85ec53ull;
  return hash ^ hash >> 29;
}

static uint64_t hash_image(uint64_t hash, const AppImage *image) {
  hash = mix(hash, &image->bytes, sizeof image->bytes);
  return mix(hash, &image->resource, sizeof image->resource);
}

static uint64_t hash_material(uint64_t hash, const Scene3dMaterial *m) {
  int flags[] = {m->kind,        m->transparent,      m->side,
                 m->blending,    m->depth_test,       m->depth_write,
                 m->tone_mapped, m->vertex_colors,    m->fog,
                 m->has_map,     m->size_attenuation, m->alpha_to_coverage};
  float values[] = {
      m->color[0],           m->color[1], m->color[2],   m->emissive[0], m->emissive[1],
      m->emissive[2],        m->opacity,  m->alpha_test, m->roughness,   m->metalness,
      m->emissive_intensity, m->size,     m->line_width, m->rotation,    m->dash_scale,
      m->dash_size,          m->gap_size};
  hash = mix(hash, flags, sizeof flags);
  hash = mix(hash, values, sizeof values);
  hash = mix(hash, &m->has_fragment_bounds, sizeof m->has_fragment_bounds);
  if (m->has_fragment_bounds) {
    hash = mix(hash, m->fragment_bounds, sizeof m->fragment_bounds);
  }
  if (m->has_map) {
    hash = hash_image(hash, &m->map);
  }
  if (m->vertex_shader) {
    hash = mix(hash, m->vertex_shader, strlen(m->vertex_shader));
    hash = mix(hash, m->fragment_shader, strlen(m->fragment_shader));
  }
  for (size_t i = 0; i < m->uniform_count; i++) {
    const Scene3dUniform *u = &m->uniforms[i];
    hash = mix(hash, u->name, strlen(u->name));
    hash = mix(hash, u->values, sizeof u->values);
    if (u->type == Scene3dUniformTexture) {
      hash = hash_image(hash, &u->image);
    }
  }
  return hash;
}

uint64_t scene3d_frame_hash(const Scene3d *scene) {
  if (scene->hashed == scene) {
    return scene->frame_hash;
  }
  uint64_t hash = 14695981039346656037ull;
  int flags[] = {scene->width,          scene->height,        scene->orthographic,
                 scene->has_background, scene->has_fog,       scene->tone_mapping,
                 scene->output_srgb,    scene->single_sample, scene->multisample};
  hash = mix(hash, flags, sizeof flags);
  hash = mix(hash, &scene->dpr, sizeof scene->dpr);
  hash = mix(hash, scene->view, sizeof scene->view);
  hash = mix(hash, scene->projection, sizeof scene->projection);
  hash = mix(hash, scene->background, sizeof scene->background);
  hash = mix(hash, scene->fog_color, sizeof scene->fog_color);
  hash = mix(hash, &scene->fog_near, sizeof scene->fog_near);
  hash = mix(hash, &scene->fog_far, sizeof scene->fog_far);
  for (size_t i = 0; i < scene->draw_count; i++) {
    const Scene3dDraw *d = &scene->draws[i];
    hash = mix(hash, d->world, sizeof d->world);
    hash = mix(hash, &d->geometry->key, sizeof d->geometry->key);
    hash = mix(hash, &d->render_order, sizeof d->render_order);
    hash = mix(hash, &d->primitive, sizeof d->primitive);
    hash = mix(hash, d->tint, sizeof d->tint);
    hash = hash_material(hash, d->material);
  }
  if (scene->light_count) {
    hash = mix(hash, scene->lights, scene->light_count * sizeof *scene->lights);
  }
  return hash;
}
