#ifndef ZIRAN_UI_SCENE3D_H
#define ZIRAN_UI_SCENE3D_H

/*
 * Retained 3D scenes described by react-three-fiber style elements.
 *
 * The UI tree records each 3D element as a Scene3dNode. Layout flattens the
 * tree below a threeCanvas element into a Scene3d frame: world matrices,
 * resolved geometry, materials, lights and the active camera. Renderers in
 * modules/three draw that frame; picking uses the same matrices, so drawing
 * and hit testing always agree.
 */

#include <stddef.h>
#include <stdint.h>

#include "../app.h"

enum {
  Scene3dFrontSide,
  Scene3dBackSide,
  Scene3dDoubleSide,
};

enum {
  Scene3dNormalBlending,
  Scene3dAdditiveBlending,
  Scene3dNoBlending,
};

/* How a draw connects its vertices. */
enum {
  Scene3dTriangles,
  Scene3dLineList,
  Scene3dLineStrip,
  Scene3dLineRing,
  Scene3dPointList,
};

enum {
  Scene3dMaterialBasic,
  Scene3dMaterialLambert,
  Scene3dMaterialStandard,
  Scene3dMaterialShader,
  Scene3dMaterialRawShader,
};

enum {
  Scene3dLightAmbient,
  Scene3dLightDirectional,
  Scene3dLightPoint,
  Scene3dLightSpot,
  Scene3dLightHemisphere,
};

enum {
  Scene3dUniformNumber,
  Scene3dUniformVector,
  Scene3dUniformTexture,
};

typedef struct {
  float *positions;
  float *normals;
  float *uvs;
  float *colors;
  float *line_distances;
  uint32_t *indices;
  size_t vertex_count;
  size_t index_count;
  uint64_t key;
  /* Only immutable buffers have multiple owners (an asset and its scene nodes). */
  size_t *references;
} Scene3dGeometry;

/* Native animation producers publish numeric uniforms before scene layout.
 * Each retained material holds its own reference to the published values. */
typedef struct {
  size_t references;
  int count;
  float values[16];
} Scene3dUniformSource;

typedef struct {
  char *name;
  int type;
  float values[16];
  int count;
  int color;
  float raw[3];
  AppImage image;
  Scene3dUniformSource *source;
} Scene3dUniform;

typedef struct {
  int kind;
  float color[3];
  float emissive[3];
  float opacity;
  float alpha_test;
  /* Antialias cutouts and shader alpha on a multisampled canvas. */
  int alpha_to_coverage;
  int has_fragment_bounds;
  float fragment_bounds[4]; /* Normalized left, bottom, right, top. */
  float roughness;
  float metalness;
  float emissive_intensity;
  /* Point diameter and line width in canvas pixels. */
  float size;
  float line_width;
  float dash_scale, dash_size, gap_size;
  int size_attenuation;
  /* Sprite rotation around the view axis, in radians. */
  float rotation;
  int transparent;
  int side;
  int blending;
  int depth_test;
  int depth_write;
  int tone_mapped;
  int vertex_colors;
  int fog;
  int has_map;
  AppImage map;
  const char *vertex_shader;
  const char *fragment_shader;
  Scene3dUniform *uniforms;
  size_t uniform_count;
} Scene3dMaterial;

typedef struct {
  float world[16];
  const Scene3dGeometry *geometry;
  const Scene3dMaterial *material;
  /* Multiplies the material color. Instances use it for their own color. */
  float tint[3];
  /* A sprite's quad is turned to the camera once the camera is known. */
  int billboard;
  int primitive;
  int render_order;
  int node;
} Scene3dDraw;

typedef struct {
  int kind;
  float color[3];
  float ground[3];
  float intensity;
  float position[3];
  float direction[3];
  float distance;
  float decay;
  float cone_cos;
  float penumbra_cos;
} Scene3dLight;

typedef struct Scene3d {
  int width;
  int height;
  int single_sample; /* Skip the default 2x2 grid when antialiasing is off. */
  int multisample;   /* Four coverage samples with one shader run per pixel. */
  float dpr;         /* Zero uses the viewport scale. Dimensions stay logical. */
  /* The hash that layout computed. It holds only while hashed points at this
   * scene, since a copy can be edited. */
  uint64_t frame_hash;
  const struct Scene3d *hashed;
  uint64_t canvas; /* The canvas's id, 0 without one. Not part of the picture. */
  float view[16];
  float projection[16];
  float camera_world[16];
  float camera_position[3];
  int orthographic;
  int has_background;
  float background[3];
  int has_fog;
  float fog_color[3];
  float fog_near;
  float fog_far;
  int tone_mapping;
  int output_srgb;
  Scene3dDraw *draws;
  size_t draw_count;
  Scene3dLight *lights;
  size_t light_count;
} Scene3d;

typedef struct Scene3dNode Scene3dNode;
struct Bundle;

Scene3dNode *scene3d_create(const char *tag);
int scene3d_images_valid(const Scene3dNode *, int (*valid)(const AppImage *));
void scene3d_dispose(Scene3dNode *);
/* Consume and free next; retain current and its frame storage. Refresh the
 * canvas after descriptor updates, before rendering the next frame. */
void scene3d_update(Scene3dNode *current, Scene3dNode *next);
/* Reset a retained group or mesh with only transform and visibility inputs. */
void scene3d_reset_transform(Scene3dNode *);
void scene3d_geometry_clear(Scene3dGeometry *);
void scene3d_geometry_share(Scene3dNode *, Scene3dGeometry *);

void scene3d_number(Scene3dNode *, const char *name, double value);
void scene3d_numbers(Scene3dNode *, const char *name, const double *values,
                     size_t count);
void scene3d_text(Scene3dNode *, const char *name, const char *value);
void scene3d_image(Scene3dNode *, const char *name, AppImage image);
void scene3d_argument_text(Scene3dNode *, size_t index, const char *value);
void scene3d_argument_number(Scene3dNode *, size_t index, double value);
void scene3d_argument_numbers(Scene3dNode *, size_t index, const double *values,
                              size_t count);
void scene3d_uniform_release(Scene3dUniformSource *);
void scene3d_uniform_bind(Scene3dNode *, const char *name, Scene3dUniformSource *);
void scene3d_uniform_number(Scene3dNode *, const char *name, double value);
void scene3d_uniform_vector(Scene3dNode *, const char *name, const double *values,
                            size_t count);
void scene3d_uniform_color(Scene3dNode *, const char *name, const char *color);
void scene3d_uniform_image(Scene3dNode *, const char *name, AppImage image);

int scene3d_is_root(const Scene3dNode *);
void scene3d_layout(struct Bundle *, int index, int x, int y, int width, int height);
/* Recompute an existing canvas at its existing image bounds. Return whether
 * rendered pixels changed; picking is refreshed even when they did not. */
int scene3d_refresh(struct Bundle *, int index);
int scene3d_hit(const struct Bundle *, int index, int x, int y);

int scene3d_css_color(const char *text, float rgb[3]);

/* Changes whenever anything that affects the rendered pixels changes. */
uint64_t scene3d_frame_hash(const Scene3d *);

#endif
