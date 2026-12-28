/* react-three-fiber elements: creation, disposal and strict attribute parsing. */
#include "scene3d_internal.h"

#include "../bundle_internal.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const tags[Scene3dKindCount] = {
    "threeCanvas",
    "group",
    "mesh",
    "threeLine",
    "lineSegments",
    "lineLoop",
    "points",
    "instancedMesh",
    "skinnedMesh",
    "sprite",
    "perspectiveCamera",
    "orthographicCamera",
    "ambientLight",
    "directionalLight",
    "pointLight",
    "spotLight",
    "hemisphereLight",
    "planeGeometry",
    "boxGeometry",
    "sphereGeometry",
    "circleGeometry",
    "ringGeometry",
    "cylinderGeometry",
    "coneGeometry",
    "bufferGeometry",
    "bufferAttribute",
    "meshBasicMaterial",
    "meshLambertMaterial",
    "meshStandardMaterial",
    "shaderMaterial",
    "rawShaderMaterial",
    "lineBasicMaterial",
    "lineDashedMaterial",
    "pointsMaterial",
    "spriteMaterial",
    "color",
    "fog",
};

void scene3d_fail(const char *format, ...) {
  char message[512];
  va_list args;
  va_start(args, format);
  vsnprintf(message, sizeof message, format, args);
  va_end(args);
  bundle_fatal("%s", message);
  abort();
}

void *scene3d_allocate(size_t count, size_t size) {
  void *memory = calloc(count ? count : 1, size ? size : 1);
  if (!memory) {
    scene3d_fail("cannot allocate 3D scene data");
  }
  return memory;
}

static char *copy_text(const char *text) {
  char *copy = strdup(text);
  if (!copy) {
    scene3d_fail("cannot allocate 3D scene text");
  }
  return copy;
}

const char *scene3d_tag_name(int kind) {
  return kind >= 0 && kind < Scene3dKindCount ? tags[kind] : "3D element";
}

int scene3d_primitive(int kind) {
  switch (kind) {
  case Scene3dMesh:
  case Scene3dInstancedMesh:
  case Scene3dSkinnedMesh:
  case Scene3dSprite:
    return Scene3dTriangles;
  case Scene3dLine:
    return Scene3dLineStrip;
  case Scene3dLineSegments:
    return Scene3dLineList;
  case Scene3dLineLoop:
    return Scene3dLineRing;
  case Scene3dPoints:
    return Scene3dPointList;
  default:
    return -1;
  }
}

int scene3d_is_object(int kind) {
  return kind == Scene3dGroup || scene3d_primitive(kind) >= 0 ||
         scene3d_is_camera(kind) || scene3d_is_light(kind);
}

int scene3d_is_geometry(int kind) {
  return kind >= Scene3dPlaneGeometry && kind <= Scene3dBufferGeometry;
}

int scene3d_is_material(int kind) {
  return kind >= Scene3dBasicMaterial && kind <= Scene3dSpriteMaterial;
}

int scene3d_is_light(int kind) {
  return kind >= Scene3dAmbientLight && kind <= Scene3dHemisphereLight;
}

int scene3d_is_camera(int kind) {
  return kind == Scene3dPerspectiveCamera || kind == Scene3dOrthographicCamera;
}

int scene3d_images_valid(const Scene3dNode *node, int (*valid)(const AppImage *)) {
  const Scene3dMaterial *material = &node->material;
  if (material->has_map && !valid(&material->map)) {
    return 0;
  }
  for (size_t i = 0; i < material->uniform_count; i++) {
    const Scene3dUniform *uniform = &material->uniforms[i];
    if (uniform->type == Scene3dUniformTexture && !valid(&uniform->image)) {
      return 0;
    }
  }
  return 1;
}

int scene3d_is_root(const Scene3dNode *node) {
  return node && node->kind == Scene3dRoot;
}

static void white(Scene3dColorInput *color) {
  color->rgb[0] = color->rgb[1] = color->rgb[2] = 1;
  color->linear = 0;
}

Scene3dNode *scene3d_create(const char *tag) {
  int kind = -1;
  for (int i = 0; i < Scene3dKindCount; i++) {
    if (!strcmp(tag, tags[i])) {
      kind = i;
      break;
    }
  }
  if (kind < 0) {
    return NULL;
  }

  Scene3dNode *node = scene3d_allocate(1, sizeof *node);
  node->kind = kind;
  node->visible = 1;
  for (int i = 0; i < 3; i++) {
    node->transform.scale[i] = 1;
    node->camera.transform.scale[i] = 1;
  }

  Scene3dMaterial *material = &node->material;
  material->kind = kind == Scene3dLambertMaterial     ? Scene3dMaterialLambert
                   : kind == Scene3dStandardMaterial  ? Scene3dMaterialStandard
                   : kind == Scene3dShaderMaterial    ? Scene3dMaterialShader
                   : kind == Scene3dRawShaderMaterial ? Scene3dMaterialRawShader
                                                      : Scene3dMaterialBasic;
  material->opacity = 1;
  material->side = Scene3dFrontSide;
  material->blending = Scene3dNormalBlending;
  material->depth_test = 1;
  material->depth_write = 1;
  material->tone_mapped = 1;
  material->fog = kind != Scene3dShaderMaterial && kind != Scene3dRawShaderMaterial;
  material->roughness = 1;
  material->emissive_intensity = 1;
  material->size = 1;
  material->line_width = 1;
  if (kind == Scene3dLineDashedMaterial) {
    material->dash_scale = 1;
    material->dash_size = 3;
    material->gap_size = 1;
  }
  material->size_attenuation = 1;
  material->transparent = kind == Scene3dSpriteMaterial;
  node->center[0] = node->center[1] = 0.5;

  white(&node->color);
  white(&node->ground);
  node->emissive.linear = 0;

  if (kind == Scene3dDirectionalLight || kind == Scene3dSpotLight ||
      kind == Scene3dHemisphereLight) {
    node->transform.position[1] = 1;
  }

  node->intensity = 1;
  node->decay = 2;
  node->angle = M_PI / 3;
  node->fov = 50;
  node->near = 0.1;
  node->far = 2000;
  node->zoom = 1;
  node->pick_node = -1;
  return node;
}

static void clear_argument(Scene3dArgument *argument) {
  free(argument->text);
  free(argument->numbers);
  memset(argument, 0, sizeof *argument);
}

void scene3d_dispose(Scene3dNode *node) {
  if (!node) {
    return;
  }
  free(node->geometry_inputs);
  free(node->attach);
  for (int i = 0; i < SCENE3D_MAX_ARGS; i++) {
    clear_argument(&node->args[i]);
  }
  free(node->vertex_shader);
  free(node->fragment_shader);
  for (size_t i = 0; i < node->material.uniform_count; i++) {
    scene3d_uniform_release(node->material.uniforms[i].source);
    free(node->material.uniforms[i].name);
  }
  free(node->material.uniforms);
  free(node->array);
  free(node->bone_matrices);
  free(node->instance_matrices);
  free(node->instance_colors);
  scene3d_geometry_clear(&node->geometry);
  free(node->scene.draws);
  free(node->scene.lights);
  free(node->draw_pickable);
  free(node);
}

/* Descendant updates invalidate picking without storing node pointers. */
static uint64_t descriptor_revision = 1;

/* The setters own their copies. A fresh revision distinguishes replacements
 * even when the allocator reuses an address or children change order. */
static void numeric_buffers_changed(Scene3dNode *node) {
  static uint64_t revision;
  node->numeric_revision = ++revision;
}

uint64_t scene3d_revision(void) {
  return descriptor_revision;
}

static int equal_data(const void *a, const void *b, size_t count, size_t size) {
  return (!a == !b) && (!a || !count || !memcmp(a, b, count * size));
}

static int equal_text(const char *a, const char *b) {
  return (!a == !b) && (!a || !strcmp(a, b));
}

static int equal_geometry_inputs(const Scene3dNode *a, const Scene3dNode *b) {
  if (a->kind != b->kind || !equal_text(a->attach, b->attach) ||
      a->array_count != b->array_count || a->item_size != b->item_size ||
      !equal_data(a->array, b->array, a->array_count, sizeof *a->array) ||
      a->bone_count != b->bone_count ||
      !equal_data(a->bone_matrices, b->bone_matrices, a->bone_count * 16,
                  sizeof *a->bone_matrices)) {
    return 0;
  }
  for (int i = 0; i < SCENE3D_MAX_ARGS; i++) {
    const Scene3dArgument *x = &a->args[i], *y = &b->args[i];
    if (x->set != y->set || x->is_text != y->is_text || x->number != y->number ||
        x->count != y->count || !equal_text(x->text, y->text) ||
        !equal_data(x->numbers, y->numbers, x->count, sizeof *x->numbers)) {
      return 0;
    }
  }
  /* Shared assets include baked morph/skin data. Match immutable ownership,
   * not just constructor arguments or a potentially colliding geometry key. */
  return a->geometry.references == b->geometry.references;
}

void scene3d_reset_transform(Scene3dNode *node) {
  node->transform = (Scene3dTransform){.scale = {1, 1, 1}};
  node->visible = 1;
  node->pick_valid = 0;
  descriptor_revision++;
}

void scene3d_update(Scene3dNode *current, Scene3dNode *next) {
  if (!current || !next || current == next) {
    scene3d_fail("scene3d_update needs distinct current and next descriptors");
  }
  int keep_geometry = equal_geometry_inputs(current, next);
  Scene3dNode old = *current;
  *current = *next;
  *next = old;
  /* Frame storage belongs to the retained address, independently of kind. */
  next->scene = current->scene;
  current->scene = old.scene;
  next->draw_pickable = current->draw_pickable;
  current->draw_pickable = old.draw_pickable;
  current->draw_capacity = old.draw_capacity;
  current->light_capacity = old.light_capacity;
  memcpy(current->inverse_view_projection, old.inverse_view_projection,
         sizeof old.inverse_view_projection);
  current->pick_generation = old.pick_generation;
  current->pick_x = old.pick_x;
  current->pick_y = old.pick_y;
  current->pick_node = old.pick_node;
  current->pick_valid = 0;
  current->scene_x = old.scene_x;
  current->scene_y = old.scene_y;
  current->frame_revision = old.frame_revision;
  current->rendered_hash = old.rendered_hash;
  if (keep_geometry) {
    /* equal_geometry_inputs already compared all numeric buffers bytewise. */
    current->numeric_revision = old.numeric_revision;
    next->geometry = current->geometry;
    current->geometry = old.geometry;
    current->geometry_ready = old.geometry_ready;
    next->geometry_inputs = current->geometry_inputs;
    current->geometry_inputs = old.geometry_inputs;
    current->geometry_inputs_size = old.geometry_inputs_size;
  }
  descriptor_revision++;
  scene3d_dispose(next);
}

static _Noreturn void unsupported(const Scene3dNode *node, const char *name) {
  scene3d_fail("%s does not support the %s property", scene3d_tag_name(node->kind),
               name);
  abort();
}

static int axis_suffix(const char *name, const char *prefix) {
  size_t length = strlen(prefix);
  if (strncmp(name, prefix, length) || name[length] != '-' || !name[length + 1] ||
      name[length + 2]) {
    return -1;
  }
  char axis = name[length + 1];
  return axis == 'x' ? 0 : axis == 'y' ? 1 : axis == 'z' ? 2 : -1;
}

static int finite_number(double value) {
  return isfinite(value) && fabs(value) <= 1e12;
}

static int transform_number(Scene3dTransform *transform, const char *name,
                            double value) {
  int axis;
  if ((axis = axis_suffix(name, "position")) >= 0) {
    transform->position[axis] = value;
  } else if ((axis = axis_suffix(name, "rotation")) >= 0) {
    transform->rotation[axis] = value;
  } else if ((axis = axis_suffix(name, "scale")) >= 0) {
    transform->scale[axis] = value;
  } else if (!strcmp(name, "scale")) {
    transform->scale[0] = transform->scale[1] = transform->scale[2] = value;
  } else {
    return 0;
  }
  return 1;
}

static int transform_vector(Scene3dTransform *transform, const char *name,
                            const double *values, size_t count) {
  double *target = !strcmp(name, "position")   ? transform->position
                   : !strcmp(name, "rotation") ? transform->rotation
                   : !strcmp(name, "scale")    ? transform->scale
                   : !strcmp(name, "lookAt")   ? transform->look_at
                                               : NULL;
  if (!target) {
    return 0;
  }
  if (count != 3) {
    scene3d_fail("%s needs three numbers", name);
  }
  for (int i = 0; i < 3; i++) {
    target[i] = values[i];
  }
  if (target == transform->look_at) {
    transform->has_look_at = 1;
  }
  return 1;
}

static void material_flag(Scene3dNode *node, const char *name, double value) {
  Scene3dMaterial *material = &node->material;
  int shader = material->kind == Scene3dMaterialShader ||
               material->kind == Scene3dMaterialRawShader;
  int lit = material->kind == Scene3dMaterialLambert ||
            material->kind == Scene3dMaterialStandard;

  if (!strcmp(name, "opacity")) {
    material->opacity = (float)value;
  } else if (!strcmp(name, "transparent")) {
    material->transparent = value != 0;
  } else if (!strcmp(name, "side")) {
    if (value != Scene3dFrontSide && value != Scene3dBackSide &&
        value != Scene3dDoubleSide) {
      scene3d_fail("side must be FrontSide, BackSide or DoubleSide");
    }
    material->side = (int)value;
  } else if (!strcmp(name, "blending")) {
    if (value != 1 && value != 2 && value != 0) {
      scene3d_fail("blending must be NoBlending, NormalBlending or AdditiveBlending");
    }
    material->blending = value == 1   ? Scene3dNormalBlending
                         : value == 2 ? Scene3dAdditiveBlending
                                      : Scene3dNoBlending;
  } else if (!strcmp(name, "alphaTest") && !shader) {
    material->alpha_test = (float)value;
  } else if (!strcmp(name, "alphaToCoverage")) {
    material->alpha_to_coverage = value != 0;
  } else if (!strcmp(name, "depthTest")) {
    material->depth_test = value != 0;
  } else if (!strcmp(name, "depthWrite")) {
    material->depth_write = value != 0;
  } else if (!strcmp(name, "toneMapped")) {
    material->tone_mapped = value != 0;
  } else if (!strcmp(name, "vertexColors") && !shader) {
    material->vertex_colors = value != 0;
  } else if (!strcmp(name, "fog")) {
    material->fog = value != 0;
  } else if (!strcmp(name, "roughness") && material->kind == Scene3dMaterialStandard) {
    material->roughness = (float)value;
  } else if (!strcmp(name, "metalness") && material->kind == Scene3dMaterialStandard) {
    material->metalness = (float)value;
  } else if (!strcmp(name, "emissiveIntensity") && lit) {
    material->emissive_intensity = (float)value;
  } else if (!strcmp(name, "size") && node->kind == Scene3dPointsMaterial) {
    material->size = (float)value;
  } else if (!strcmp(name, "sizeAttenuation") &&
             (node->kind == Scene3dPointsMaterial ||
              node->kind == Scene3dSpriteMaterial)) {
    material->size_attenuation = value != 0;
  } else if (!strcmp(name, "rotation") && node->kind == Scene3dSpriteMaterial) {
    material->rotation = (float)value;
  } else if (node->kind == Scene3dLineDashedMaterial && !strcmp(name, "dashSize")) {
    material->dash_size = (float)value;
  } else if (node->kind == Scene3dLineDashedMaterial && !strcmp(name, "gapSize")) {
    material->gap_size = (float)value;
  } else if (node->kind == Scene3dLineDashedMaterial && !strcmp(name, "scale")) {
    material->dash_scale = (float)value;
  } else if (!strcmp(name, "linewidth") && (node->kind == Scene3dLineBasicMaterial ||
                                            node->kind == Scene3dLineDashedMaterial)) {
    material->line_width = (float)value;
  } else {
    unsupported(node, name);
  }
}

static void light_number(Scene3dNode *node, const char *name, double value) {
  if (!strcmp(name, "intensity")) {
    node->intensity = value;
  } else if (!strcmp(name, "distance") &&
             (node->kind == Scene3dPointLight || node->kind == Scene3dSpotLight)) {
    node->distance = value;
  } else if (!strcmp(name, "decay") &&
             (node->kind == Scene3dPointLight || node->kind == Scene3dSpotLight)) {
    node->decay = value;
  } else if (!strcmp(name, "angle") && node->kind == Scene3dSpotLight) {
    node->angle = value;
  } else if (!strcmp(name, "penumbra") && node->kind == Scene3dSpotLight) {
    node->penumbra = value;
  } else {
    unsupported(node, name);
  }
}

static void camera_number(Scene3dNode *node, const char *name, double value) {
  if (!strcmp(name, "makeDefault")) {
    node->make_default = value != 0;
  } else if (!strcmp(name, "fov") && node->kind == Scene3dPerspectiveCamera) {
    node->fov = value;
  } else if (!strcmp(name, "near")) {
    node->near = value;
  } else if (!strcmp(name, "far")) {
    node->far = value;
  } else if (!strcmp(name, "zoom")) {
    node->zoom = value;
  } else {
    unsupported(node, name);
  }
}

static void root_number(Scene3dNode *node, const char *name, double value) {
  Scene3dCameraSettings *camera = &node->camera;
  if (!strcmp(name, "orthographic")) {
    node->orthographic = value != 0;
  } else if (!strcmp(name, "antialias")) {
    node->single_sample = !value;
  } else if (!strcmp(name, "samples")) {
    if (value != 0 && value != 4) {
      scene3d_fail("threeCanvas.samples must be 0 or 4");
    }
    node->multisample = value != 0;
  } else if (!strcmp(name, "dpr")) {
    if ((float)value <= 0) {
      scene3d_fail("threeCanvas.dpr must be positive");
    }
    node->dpr = (float)value;
  } else if (!strcmp(name, "flat")) {
    node->flat = value != 0;
  } else if (!strcmp(name, "linear")) {
    node->linear = value != 0;
  } else if (!strcmp(name, "camera-fov")) {
    camera->fov = value;
    camera->has_fov = 1;
  } else if (!strcmp(name, "camera-near")) {
    camera->near = value;
    camera->has_near = 1;
  } else if (!strcmp(name, "camera-far")) {
    camera->far = value;
    camera->has_far = 1;
  } else if (!strcmp(name, "camera-zoom")) {
    camera->zoom = value;
    camera->has_zoom = 1;
  } else if (!strncmp(name, "camera-view-", 12)) {
    static const char *const fields[] = {"fullWidth", "fullHeight", "offsetX",
                                         "offsetY",   "width",      "height"};
    for (int i = 0; i < 6; i++) {
      if (!strcmp(name + 12, fields[i])) {
        camera->view[i] = value;
        camera->view_fields |= 1 << i;
        return;
      }
    }
    unsupported(node, name);
  } else if (!strncmp(name, "camera-", 7) &&
             transform_number(&camera->transform, name + 7, value)) {
    camera->has_position |= !strncmp(name + 7, "position", 8);
    camera->has_rotation |= !strncmp(name + 7, "rotation", 8);
  } else {
    unsupported(node, name);
  }
}

void scene3d_number(Scene3dNode *node, const char *name, double value) {
  if (!finite_number(value)) {
    scene3d_fail("%s.%s must be a finite number", scene3d_tag_name(node->kind), name);
  }
  if (node->kind == Scene3dRoot) {
    root_number(node, name, value);
    return;
  }
  if (scene3d_is_object(node->kind)) {
    if (transform_number(&node->transform, name, value)) {
      return;
    }
    if (!strcmp(name, "visible")) {
      node->visible = value != 0;
      return;
    }
    if (!strcmp(name, "renderOrder")) {
      node->render_order = (int)value;
      return;
    }
    if (!strcmp(name, "count") && node->kind == Scene3dInstancedMesh) {
      if (value < 0 || value != floor(value)) {
        scene3d_fail("instancedMesh count must be a whole number");
      }
      node->instance_limit = (size_t)value;
      node->has_instance_limit = 1;
      return;
    }
    if (!strcmp(name, "frustumCulled")) {
      return;
    }
    if (scene3d_is_light(node->kind)) {
      light_number(node, name, value);
      return;
    }
    if (scene3d_is_camera(node->kind)) {
      camera_number(node, name, value);
      return;
    }
    unsupported(node, name);
  }
  if (scene3d_is_material(node->kind)) {
    material_flag(node, name, value);
    return;
  }
  if (node->kind == Scene3dBufferAttribute && !strcmp(name, "itemSize")) {
    if (value != 1 && value != 2 && value != 3 && value != 4) {
      scene3d_fail("bufferAttribute itemSize must be 1, 2, 3 or 4");
    }
    node->item_size = (int)value;
    return;
  }
  if (node->kind == Scene3dBufferAttribute && !strcmp(name, "count")) {
    return;
  }
  unsupported(node, name);
}

static void set_color_numbers(Scene3dColorInput *color, const double *values,
                              size_t count) {
  if (count != 3) {
    scene3d_fail("color arrays need three numbers");
  }
  for (int i = 0; i < 3; i++) {
    color->rgb[i] = (float)values[i];
  }
  color->set = 1;
  color->linear = 1;
}

static void set_color_text(Scene3dColorInput *color, const char *text) {
  if (!scene3d_css_color(text, color->rgb)) {
    scene3d_fail("invalid color %s", text);
  }
  color->set = 1;
  color->linear = 0;
}

static Scene3dColorInput *color_input(Scene3dNode *node, const char *name) {
  int lit =
      node->kind == Scene3dLambertMaterial || node->kind == Scene3dStandardMaterial;
  int plain =
      node->kind == Scene3dBasicMaterial || node->kind == Scene3dLineBasicMaterial ||
      node->kind == Scene3dLineDashedMaterial || node->kind == Scene3dPointsMaterial ||
      node->kind == Scene3dSpriteMaterial || lit;
  if (!strcmp(name, "color") && (plain || scene3d_is_light(node->kind))) {
    return &node->color;
  }
  if (!strcmp(name, "emissive") && lit) {
    return &node->emissive;
  }
  if (!strcmp(name, "groundColor") && node->kind == Scene3dHemisphereLight) {
    return &node->ground;
  }
  return NULL;
}

void scene3d_numbers(Scene3dNode *node, const char *name, const double *values,
                     size_t count) {
  for (size_t i = 0; i < count; i++) {
    if (!finite_number(values[i])) {
      scene3d_fail("%s.%s must contain finite numbers", scene3d_tag_name(node->kind),
                   name);
    }
  }

  if (scene3d_is_material(node->kind) && !strcmp(name, "fragmentBounds")) {
    if (count != 4 || values[0] > values[2] || values[1] > values[3]) {
      scene3d_fail("fragmentBounds needs ordered left, bottom, right, top");
    }
    node->material.has_fragment_bounds = 1;
    for (int i = 0; i < 4; i++) {
      node->material.fragment_bounds[i] = (float)fmin(1, fmax(0, values[i]));
    }
    return;
  }
  if (node->kind == Scene3dRoot && !strncmp(name, "camera-", 7) &&
      transform_vector(&node->camera.transform, name + 7, values, count)) {
    node->camera.has_position |= !strcmp(name + 7, "position");
    node->camera.has_rotation |= !strcmp(name + 7, "rotation");
    return;
  }
  if (scene3d_is_object(node->kind) &&
      transform_vector(&node->transform, name, values, count)) {
    return;
  }
  Scene3dColorInput *color = color_input(node, name);
  if (color) {
    set_color_numbers(color, values, count);
    return;
  }
  if (node->kind == Scene3dBufferAttribute && !strcmp(name, "array")) {
    free(node->array);
    node->array = scene3d_allocate(count, sizeof *node->array);
    memcpy(node->array, values, count * sizeof *values);
    node->array_count = count;
    numeric_buffers_changed(node);
    return;
  }
  if (node->kind == Scene3dSprite && !strcmp(name, "center")) {
    if (count != 2) {
      scene3d_fail("sprite center needs two numbers");
    }
    node->center[0] = values[0];
    node->center[1] = values[1];
    return;
  }
  if (node->kind == Scene3dSkinnedMesh && !strcmp(name, "boneMatrices")) {
    if (count % 16) {
      scene3d_fail("skinnedMesh boneMatrices needs 16 numbers per joint");
    }
    free(node->bone_matrices);
    node->bone_matrices = scene3d_allocate(count, sizeof *node->bone_matrices);
    memcpy(node->bone_matrices, values, count * sizeof *values);
    node->bone_count = count / 16;
    return;
  }
  if (node->kind == Scene3dInstancedMesh && !strcmp(name, "instanceMatrix")) {
    if (count % 16) {
      scene3d_fail("instancedMesh instanceMatrix needs 16 numbers per instance");
    }
    free(node->instance_matrices);
    node->instance_matrices = scene3d_allocate(count, sizeof *node->instance_matrices);
    memcpy(node->instance_matrices, values, count * sizeof *values);
    node->instance_matrix_count = count / 16;
    return;
  }
  if (node->kind == Scene3dInstancedMesh && !strcmp(name, "instanceColor")) {
    if (count % 3) {
      scene3d_fail("instancedMesh instanceColor needs three numbers per instance");
    }
    free(node->instance_colors);
    node->instance_colors = scene3d_allocate(count, sizeof *node->instance_colors);
    for (size_t i = 0; i < count; i++) {
      node->instance_colors[i] = (float)values[i];
    }
    node->instance_color_count = count / 3;
    return;
  }
  unsupported(node, name);
}

void scene3d_text(Scene3dNode *node, const char *name, const char *value) {
  if (!strcmp(name, "attach") && node->kind != Scene3dRoot) {
    free(node->attach);
    node->attach = copy_text(value);
    return;
  }
  if (!strcmp(name, "name") && scene3d_is_object(node->kind)) {
    return;
  }
  Scene3dColorInput *color = color_input(node, name);
  if (color) {
    set_color_text(color, value);
    return;
  }
  int shader =
      node->kind == Scene3dShaderMaterial || node->kind == Scene3dRawShaderMaterial;
  if (shader && !strcmp(name, "vertexShader")) {
    free(node->vertex_shader);
    node->vertex_shader = copy_text(value);
    return;
  }
  if (shader && !strcmp(name, "fragmentShader")) {
    free(node->fragment_shader);
    node->fragment_shader = copy_text(value);
    return;
  }
  unsupported(node, name);
}

void scene3d_image(Scene3dNode *node, const char *name, AppImage image) {
  if (!strcmp(name, "map") &&
      (node->kind == Scene3dBasicMaterial || node->kind == Scene3dLambertMaterial ||
       node->kind == Scene3dStandardMaterial || node->kind == Scene3dSpriteMaterial ||
       node->kind == Scene3dPointsMaterial)) {
    node->material.map = image;
    node->material.has_map = 1;
    return;
  }
  unsupported(node, name);
}

static Scene3dArgument *argument(Scene3dNode *node, size_t index) {
  if (index >= SCENE3D_MAX_ARGS) {
    scene3d_fail("%s accepts at most %d arguments", scene3d_tag_name(node->kind),
                 SCENE3D_MAX_ARGS);
  }
  if (scene3d_is_material(node->kind) || node->kind == Scene3dRoot ||
      node->kind == Scene3dGroup || scene3d_primitive(node->kind) >= 0) {
    scene3d_fail("%s does not take constructor args", scene3d_tag_name(node->kind));
  }
  Scene3dArgument *slot = &node->args[index];
  if (slot->numbers) {
    numeric_buffers_changed(node);
  }
  clear_argument(slot);
  slot->set = 1;
  return slot;
}

void scene3d_argument_text(Scene3dNode *node, size_t index, const char *value) {
  Scene3dArgument *slot = argument(node, index);
  slot->is_text = 1;
  slot->text = copy_text(value);
}

void scene3d_argument_number(Scene3dNode *node, size_t index, double value) {
  if (!finite_number(value)) {
    scene3d_fail("%s args must be finite numbers", scene3d_tag_name(node->kind));
  }
  argument(node, index)->number = value;
}

void scene3d_argument_numbers(Scene3dNode *node, size_t index, const double *values,
                              size_t count) {
  for (size_t i = 0; i < count; i++) {
    if (!finite_number(values[i])) {
      scene3d_fail("%s args must contain finite numbers", scene3d_tag_name(node->kind));
    }
  }
  Scene3dArgument *slot = argument(node, index);
  slot->numbers = scene3d_allocate(count, sizeof *values);
  memcpy(slot->numbers, values, count * sizeof *values);
  slot->count = count;
  numeric_buffers_changed(node);
}

static Scene3dUniform *uniform(Scene3dNode *node, const char *name, int type) {
  if (node->kind != Scene3dShaderMaterial && node->kind != Scene3dRawShaderMaterial) {
    scene3d_fail("%s does not take uniforms", scene3d_tag_name(node->kind));
  }
  Scene3dMaterial *material = &node->material;
  for (size_t i = 0; i < material->uniform_count; i++) {
    if (!strcmp(material->uniforms[i].name, name)) {
      scene3d_fail("uniform %s is declared twice", name);
    }
  }
  if (material->uniform_count == node->uniform_capacity) {
    size_t capacity = node->uniform_capacity ? node->uniform_capacity * 2 : 8;
    Scene3dUniform *grown = realloc(material->uniforms, capacity * sizeof *grown);
    if (!grown) {
      scene3d_fail("cannot allocate shader uniforms");
    }
    material->uniforms = grown;
    node->uniform_capacity = capacity;
  }
  Scene3dUniform *slot = &material->uniforms[material->uniform_count++];
  memset(slot, 0, sizeof *slot);
  slot->name = copy_text(name);
  slot->type = type;
  return slot;
}

void scene3d_uniform_number(Scene3dNode *node, const char *name, double value) {
  if (!finite_number(value)) {
    scene3d_fail("uniform %s must be a finite number", name);
  }
  Scene3dUniform *slot = uniform(node, name, Scene3dUniformNumber);
  slot->values[0] = (float)value;
  slot->count = 1;
}

void scene3d_uniform_vector(Scene3dNode *node, const char *name, const double *values,
                            size_t count) {
  if (count != 2 && count != 3 && count != 4 && count != 9 && count != 16) {
    scene3d_fail("uniform %s needs 2, 3, 4, 9 or 16 numbers", name);
  }
  Scene3dUniform *slot = uniform(node, name, Scene3dUniformVector);
  for (size_t i = 0; i < count; i++) {
    if (!finite_number(values[i])) {
      scene3d_fail("uniform %s must contain finite numbers", name);
    }
    slot->values[i] = (float)values[i];
  }
  slot->count = (int)count;
}

void scene3d_uniform_release(Scene3dUniformSource *source) {
  if (source && !--source->references) {
    free(source);
  }
}

void scene3d_uniform_refresh(Scene3dUniform *slot) {
  for (int i = 0; i < slot->count; i++) {
    float value = slot->source->values[i];
    if (!finite_number(value)) {
      scene3d_fail("uniform %s must contain finite numbers", slot->name);
    }
    slot->values[i] = value;
  }
}

void scene3d_uniform_bind(Scene3dNode *node, const char *name,
                          Scene3dUniformSource *source) {
  int count = source->count;
  if (count != 1 && count != 2 && count != 3 && count != 4 && count != 9 &&
      count != 16) {
    scene3d_fail("invalid uniform size for %s", name);
  }
  Scene3dUniform *slot =
      uniform(node, name, count == 1 ? Scene3dUniformNumber : Scene3dUniformVector);
  slot->count = count;
  slot->source = source;
  source->references++;
  scene3d_uniform_refresh(slot);
}

void scene3d_uniform_color(Scene3dNode *node, const char *name, const char *color) {
  Scene3dUniform *slot = uniform(node, name, Scene3dUniformVector);
  if (!scene3d_css_color(color, slot->raw)) {
    scene3d_fail("uniform %s has invalid color %s", name, color);
  }
  slot->color = 1;
  slot->count = 3;
}

void scene3d_uniform_image(Scene3dNode *node, const char *name, AppImage image) {
  Scene3dUniform *slot = uniform(node, name, Scene3dUniformTexture);
  slot->image = image;
}
