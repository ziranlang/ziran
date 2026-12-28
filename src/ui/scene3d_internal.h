#ifndef ZIRAN_UI_SCENE3D_INTERNAL_H
#define ZIRAN_UI_SCENE3D_INTERNAL_H

#include "scene3d.h"

enum {
  Scene3dRoot,
  Scene3dGroup,
  Scene3dMesh,
  Scene3dLine,
  Scene3dLineSegments,
  Scene3dLineLoop,
  Scene3dPoints,
  Scene3dInstancedMesh,
  Scene3dSkinnedMesh,
  Scene3dSprite,
  Scene3dPerspectiveCamera,
  Scene3dOrthographicCamera,
  Scene3dAmbientLight,
  Scene3dDirectionalLight,
  Scene3dPointLight,
  Scene3dSpotLight,
  Scene3dHemisphereLight,
  Scene3dPlaneGeometry,
  Scene3dBoxGeometry,
  Scene3dSphereGeometry,
  Scene3dCircleGeometry,
  Scene3dRingGeometry,
  Scene3dCylinderGeometry,
  Scene3dConeGeometry,
  Scene3dBufferGeometry,
  Scene3dBufferAttribute,
  Scene3dBasicMaterial,
  Scene3dLambertMaterial,
  Scene3dStandardMaterial,
  Scene3dShaderMaterial,
  Scene3dRawShaderMaterial,
  Scene3dLineBasicMaterial,
  Scene3dLineDashedMaterial,
  Scene3dPointsMaterial,
  Scene3dSpriteMaterial,
  Scene3dColor,
  Scene3dFog,
  Scene3dKindCount
};

#define SCENE3D_MAX_ARGS 12

typedef struct {
  double position[3];
  double rotation[3];
  double scale[3];
  double look_at[3];
  int has_look_at;
} Scene3dTransform;

typedef struct {
  int set;
  int is_text;
  double number;
  char *text;
  double *numbers;
  size_t count;
} Scene3dArgument;

typedef struct {
  float rgb[3];
  int set;
  int linear;
} Scene3dColorInput;

typedef struct {
  double fov;
  double near;
  double far;
  double zoom;
  int has_fov, has_near, has_far, has_zoom;
  Scene3dTransform transform;
  int has_position, has_rotation;
  /* PerspectiveCamera.view: fullWidth, fullHeight, offsetX, offsetY, width, height. */
  double view[6];
  int view_fields;
} Scene3dCameraSettings;

struct Scene3dNode {
  int kind;
  Scene3dTransform transform;
  int visible;
  int render_order;
  int make_default;
  char *attach;

  Scene3dArgument args[SCENE3D_MAX_ARGS];

  /* Material inputs; colors stay in sRGB until layout knows the color policy. */
  Scene3dMaterial material;
  Scene3dColorInput color;
  Scene3dColorInput emissive;
  Scene3dColorInput ground;
  char *vertex_shader;
  char *fragment_shader;
  size_t uniform_capacity;

  /* Lights and cameras. */
  double intensity;
  double distance;
  double decay;
  double angle;
  double penumbra;
  int has_intensity, has_distance, has_decay, has_angle, has_penumbra;
  double fov, near, far, zoom;
  int has_fov, has_near, has_far, has_zoom;

  /* threeCanvas settings. */
  Scene3dCameraSettings camera;
  int orthographic;
  int single_sample;
  int multisample;
  float dpr;
  int flat;
  int linear;

  /* The primitive of the object that owns this geometry. */
  int primitive;

  /* Mesh-local bind-to-pose transforms, one per joint. */
  double *bone_matrices;
  size_t bone_count;

  /* instancedMesh data: column-major matrices and optional linear colors. */
  double *instance_matrices;
  size_t instance_matrix_count;
  float *instance_colors;
  size_t instance_color_count;
  size_t instance_limit;
  int has_instance_limit;

  /* The point of a sprite's quad that sits on its position; 0.5 is the middle. */
  double center[2];

  /* bufferAttribute data. */
  double *array;
  size_t array_count;
  uint64_t numeric_revision; /* Owned array and numeric constructor buffers. */
  int item_size;

  /* Layout results. */
  Scene3dGeometry geometry;
  int geometry_ready;
  /* Exact dependencies: attributes, primitive and skin pose. */
  unsigned char *geometry_inputs;
  size_t geometry_inputs_size;
  Scene3d scene;
  size_t draw_capacity;
  size_t light_capacity;
  int *draw_pickable;
  double inverse_view_projection[16];
  int scene_x, scene_y;
  uint64_t frame_revision;
  uint64_t rendered_hash;
  int pick_generation;
  int pick_x, pick_y, pick_node, pick_valid;
};

uint64_t scene3d_revision(void);
void scene3d_uniform_refresh(Scene3dUniform *);

_Noreturn void scene3d_fail(const char *format, ...);
void *scene3d_allocate(size_t count, size_t size);
const char *scene3d_tag_name(int kind);

int scene3d_is_object(int kind);
/* The primitive a mesh, line or points object draws, or -1 for other kinds. */
int scene3d_primitive(int kind);
int scene3d_is_geometry(int kind);
int scene3d_is_material(int kind);
int scene3d_is_light(int kind);
int scene3d_is_camera(int kind);

void scene3d_geometry_build(struct Bundle *, int index, Scene3dNode *);
/* The unit quad a sprite draws. */
void scene3d_geometry_sprite(Scene3dNode *);

#endif
