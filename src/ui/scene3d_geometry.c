/*
 * Geometry generators with the same vertex order, UVs and indices as the
 * three.js classes of the same name, so shaders and picking see equal data.
 */
#include "scene3d_internal.h"

#include "../bundle_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  float *positions, *normals, *uvs, *colors;
  uint32_t *indices;
  size_t vertex_count, vertex_capacity;
  size_t index_count, index_capacity;
} Builder;

static void reserve_vertices(Builder *b, size_t count) {
  if (count <= b->vertex_capacity) {
    return;
  }
  size_t capacity = b->vertex_capacity ? b->vertex_capacity : 64;
  while (capacity < count) {
    capacity *= 2;
  }
  float *positions = realloc(b->positions, capacity * 3 * sizeof *positions);
  float *normals = realloc(b->normals, capacity * 3 * sizeof *normals);
  float *uvs = realloc(b->uvs, capacity * 2 * sizeof *uvs);
  if (!positions || !normals || !uvs) {
    scene3d_fail("cannot allocate geometry vertices");
  }
  b->positions = positions;
  b->normals = normals;
  b->uvs = uvs;
  b->vertex_capacity = capacity;
}

static uint32_t vertex(Builder *b, double x, double y, double z, double nx, double ny,
                       double nz, double u, double v) {
  reserve_vertices(b, b->vertex_count + 1);
  size_t i = b->vertex_count++;
  b->positions[i * 3] = (float)x;
  b->positions[i * 3 + 1] = (float)y;
  b->positions[i * 3 + 2] = (float)z;
  b->normals[i * 3] = (float)nx;
  b->normals[i * 3 + 1] = (float)ny;
  b->normals[i * 3 + 2] = (float)nz;
  b->uvs[i * 2] = (float)u;
  b->uvs[i * 2 + 1] = (float)v;
  return (uint32_t)i;
}

static void triangle(Builder *b, uint32_t a, uint32_t c, uint32_t d) {
  if (b->index_count + 3 > b->index_capacity) {
    size_t capacity = b->index_capacity ? b->index_capacity * 2 : 192;
    uint32_t *indices = realloc(b->indices, capacity * sizeof *indices);
    if (!indices) {
      scene3d_fail("cannot allocate geometry indices");
    }
    b->indices = indices;
    b->index_capacity = capacity;
  }
  b->indices[b->index_count++] = a;
  b->indices[b->index_count++] = c;
  b->indices[b->index_count++] = d;
}

static double arg(const Scene3dNode *node, int index, double fallback) {
  const Scene3dArgument *a = &node->args[index];
  if (!a->set) {
    return fallback;
  }
  if (a->is_text || a->numbers) {
    scene3d_fail("%s argument %d must be a number", scene3d_tag_name(node->kind),
                 index + 1);
  }
  return a->number;
}

static int segments(const Scene3dNode *node, int index, int fallback, int minimum) {
  double value = floor(arg(node, index, fallback));
  if (value < minimum) {
    value = minimum;
  }
  if (value > 4096) {
    scene3d_fail("%s argument %d has too many segments", scene3d_tag_name(node->kind),
                 index + 1);
  }
  return (int)value;
}

static void check_arguments(const Scene3dNode *node, int count) {
  for (int i = count; i < SCENE3D_MAX_ARGS; i++) {
    if (node->args[i].set) {
      scene3d_fail("%s takes at most %d args", scene3d_tag_name(node->kind), count);
    }
  }
}

static void build_plane(Builder *b, const Scene3dNode *node) {
  check_arguments(node, 4);
  double width = arg(node, 0, 1), height = arg(node, 1, 1);
  int grid_x = segments(node, 2, 1, 1), grid_y = segments(node, 3, 1, 1);
  double segment_width = width / grid_x, segment_height = height / grid_y;
  uint32_t first = (uint32_t)b->vertex_count;

  for (int iy = 0; iy <= grid_y; iy++) {
    double y = iy * segment_height - height / 2;
    for (int ix = 0; ix <= grid_x; ix++) {
      double x = ix * segment_width - width / 2;
      vertex(b, x, -y, 0, 0, 0, 1, (double)ix / grid_x, 1 - (double)iy / grid_y);
    }
  }
  for (int iy = 0; iy < grid_y; iy++) {
    for (int ix = 0; ix < grid_x; ix++) {
      uint32_t a = first + ix + (grid_x + 1) * iy;
      uint32_t c = first + ix + (grid_x + 1) * (iy + 1);
      uint32_t d = first + (ix + 1) + (grid_x + 1) * (iy + 1);
      uint32_t e = first + (ix + 1) + (grid_x + 1) * iy;
      triangle(b, a, c, e);
      triangle(b, c, d, e);
    }
  }
}

static void box_face(Builder *b, int u, int v, int w, double udir, double vdir,
                     double width, double height, double depth, int grid_x,
                     int grid_y) {
  double segment_width = width / grid_x, segment_height = height / grid_y;
  uint32_t first = (uint32_t)b->vertex_count;

  for (int iy = 0; iy <= grid_y; iy++) {
    double y = iy * segment_height - height / 2;
    for (int ix = 0; ix <= grid_x; ix++) {
      double x = ix * segment_width - width / 2;
      double position[3], normal[3] = {0, 0, 0};
      position[u] = x * udir;
      position[v] = y * vdir;
      position[w] = depth / 2;
      normal[w] = depth > 0 ? 1 : -1;
      vertex(b, position[0], position[1], position[2], normal[0], normal[1], normal[2],
             (double)ix / grid_x, 1 - (double)iy / grid_y);
    }
  }
  for (int iy = 0; iy < grid_y; iy++) {
    for (int ix = 0; ix < grid_x; ix++) {
      uint32_t a = first + ix + (grid_x + 1) * iy;
      uint32_t c = first + ix + (grid_x + 1) * (iy + 1);
      uint32_t d = first + (ix + 1) + (grid_x + 1) * (iy + 1);
      uint32_t e = first + (ix + 1) + (grid_x + 1) * iy;
      triangle(b, a, c, e);
      triangle(b, c, d, e);
    }
  }
}

static void build_box(Builder *b, const Scene3dNode *node) {
  check_arguments(node, 6);
  double width = arg(node, 0, 1), height = arg(node, 1, 1), depth = arg(node, 2, 1);
  int sx = segments(node, 3, 1, 1), sy = segments(node, 4, 1, 1),
      sz = segments(node, 5, 1, 1);

  box_face(b, 2, 1, 0, -1, -1, depth, height, width, sz, sy);
  box_face(b, 2, 1, 0, 1, -1, depth, height, -width, sz, sy);
  box_face(b, 0, 2, 1, 1, 1, width, depth, height, sx, sz);
  box_face(b, 0, 2, 1, 1, -1, width, depth, -height, sx, sz);
  box_face(b, 0, 1, 2, 1, -1, width, height, depth, sx, sy);
  box_face(b, 0, 1, 2, -1, -1, width, height, -depth, sx, sy);
}

static void build_sphere(Builder *b, const Scene3dNode *node) {
  check_arguments(node, 7);
  double radius = arg(node, 0, 1);
  int width_segments = segments(node, 1, 32, 3);
  int height_segments = segments(node, 2, 16, 2);
  double phi_start = arg(node, 3, 0), phi_length = arg(node, 4, 2 * M_PI);
  double theta_start = arg(node, 5, 0), theta_length = arg(node, 6, M_PI);
  double theta_end = fmin(theta_start + theta_length, M_PI);
  uint32_t *grid = scene3d_allocate(
      (size_t)(height_segments + 1) * (width_segments + 1), sizeof *grid);

  for (int iy = 0; iy <= height_segments; iy++) {
    double v = (double)iy / height_segments;
    double u_offset = 0;
    if (iy == 0 && theta_start == 0) {
      u_offset = 0.5 / width_segments;
    } else if (iy == height_segments && theta_end == M_PI) {
      u_offset = -0.5 / width_segments;
    }
    for (int ix = 0; ix <= width_segments; ix++) {
      double u = (double)ix / width_segments;
      double phi = phi_start + u * phi_length, theta = theta_start + v * theta_length;
      double x = -radius * cos(phi) * sin(theta);
      double y = radius * cos(theta);
      double z = radius * sin(phi) * sin(theta);
      double normal[3] = {x, y, z};
      double length = sqrt(x * x + y * y + z * z);
      if (length > 0) {
        normal[0] /= length;
        normal[1] /= length;
        normal[2] /= length;
      }
      grid[iy * (width_segments + 1) + ix] =
          vertex(b, x, y, z, normal[0], normal[1], normal[2], u + u_offset, 1 - v);
    }
  }
  for (int iy = 0; iy < height_segments; iy++) {
    for (int ix = 0; ix < width_segments; ix++) {
      uint32_t a = grid[iy * (width_segments + 1) + ix + 1];
      uint32_t c = grid[iy * (width_segments + 1) + ix];
      uint32_t d = grid[(iy + 1) * (width_segments + 1) + ix];
      uint32_t e = grid[(iy + 1) * (width_segments + 1) + ix + 1];
      if (iy != 0 || theta_start > 0) {
        triangle(b, a, c, e);
      }
      if (iy != height_segments - 1 || theta_end < M_PI) {
        triangle(b, c, d, e);
      }
    }
  }
  free(grid);
}

static void build_circle(Builder *b, const Scene3dNode *node) {
  check_arguments(node, 4);
  double radius = arg(node, 0, 1);
  int count = segments(node, 1, 32, 3);
  double theta_start = arg(node, 2, 0), theta_length = arg(node, 3, 2 * M_PI);
  uint32_t center = vertex(b, 0, 0, 0, 0, 0, 1, 0.5, 0.5);

  for (int s = 0; s <= count; s++) {
    double angle = theta_start + (double)s / count * theta_length;
    double x = radius * cos(angle), y = radius * sin(angle);
    vertex(b, x, y, 0, 0, 0, 1, (x / radius + 1) / 2, (y / radius + 1) / 2);
  }
  for (int i = 1; i <= count; i++) {
    triangle(b, center + i, center + i + 1, center);
  }
}

static void build_ring(Builder *b, const Scene3dNode *node) {
  check_arguments(node, 6);
  double inner = arg(node, 0, 0.5), outer = arg(node, 1, 1);
  int theta_segments = segments(node, 2, 32, 3), phi_segments = segments(node, 3, 1, 1);
  double theta_start = arg(node, 4, 0), theta_length = arg(node, 5, 2 * M_PI);
  double radius = inner, step = (outer - inner) / phi_segments;
  uint32_t first = (uint32_t)b->vertex_count;

  for (int j = 0; j <= phi_segments; j++) {
    for (int i = 0; i <= theta_segments; i++) {
      double angle = theta_start + (double)i / theta_segments * theta_length;
      double x = radius * cos(angle), y = radius * sin(angle);
      vertex(b, x, y, 0, 0, 0, 1, (x / outer + 1) / 2, (y / outer + 1) / 2);
    }
    radius += step;
  }
  for (int j = 0; j < phi_segments; j++) {
    uint32_t level = (uint32_t)(j * (theta_segments + 1));
    for (int i = 0; i < theta_segments; i++) {
      uint32_t segment = first + i + level;
      uint32_t a = segment, c = segment + theta_segments + 1;
      uint32_t d = segment + theta_segments + 2, e = segment + 1;
      triangle(b, a, c, e);
      triangle(b, c, d, e);
    }
  }
}

static void cylinder(Builder *b, double radius_top, double radius_bottom, double height,
                     int radial_segments, int height_segments, int open_ended,
                     double theta_start, double theta_length) {
  double half = height / 2, slope = (radius_bottom - radius_top) / height;
  uint32_t *rows = scene3d_allocate(
      (size_t)(height_segments + 1) * (radial_segments + 1), sizeof *rows);

  for (int y = 0; y <= height_segments; y++) {
    double v = (double)y / height_segments;
    double radius = v * (radius_bottom - radius_top) + radius_top;
    for (int x = 0; x <= radial_segments; x++) {
      double u = (double)x / radial_segments;
      double theta = u * theta_length + theta_start;
      double normal[3] = {sin(theta), slope, cos(theta)};
      double length =
          sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
      rows[y * (radial_segments + 1) + x] =
          vertex(b, radius * sin(theta), -v * height + half, radius * cos(theta),
                 normal[0] / length, normal[1] / length, normal[2] / length, u, 1 - v);
    }
  }
  for (int x = 0; x < radial_segments; x++) {
    for (int y = 0; y < height_segments; y++) {
      uint32_t a = rows[y * (radial_segments + 1) + x];
      uint32_t c = rows[(y + 1) * (radial_segments + 1) + x];
      uint32_t d = rows[(y + 1) * (radial_segments + 1) + x + 1];
      uint32_t e = rows[y * (radial_segments + 1) + x + 1];
      triangle(b, a, c, e);
      triangle(b, c, d, e);
    }
  }
  free(rows);

  for (int top = 1; !open_ended && top >= 0; top--) {
    double radius = top ? radius_top : radius_bottom;
    if (radius <= 0) {
      continue;
    }
    double sign = top ? 1 : -1;
    uint32_t centers = (uint32_t)b->vertex_count;
    for (int x = 1; x <= radial_segments; x++) {
      vertex(b, 0, half * sign, 0, 0, sign, 0, 0.5, 0.5);
    }
    uint32_t edge = (uint32_t)b->vertex_count;
    for (int x = 0; x <= radial_segments; x++) {
      double u = (double)x / radial_segments;
      double theta = u * theta_length + theta_start;
      double c = cos(theta), s = sin(theta);
      vertex(b, radius * s, half * sign, radius * c, 0, sign, 0, c * 0.5 + 0.5,
             s * 0.5 * sign + 0.5);
    }
    for (int x = 0; x < radial_segments; x++) {
      uint32_t center = centers + x, i = edge + x;
      if (top) {
        triangle(b, i, i + 1, center);
      } else {
        triangle(b, i + 1, i, center);
      }
    }
  }
}

static void build_cylinder(Builder *b, const Scene3dNode *node) {
  check_arguments(node, 8);
  cylinder(b, arg(node, 0, 1), arg(node, 1, 1), arg(node, 2, 1),
           segments(node, 3, 32, 3), segments(node, 4, 1, 1), arg(node, 5, 0) != 0,
           arg(node, 6, 0), arg(node, 7, 2 * M_PI));
}

static void build_cone(Builder *b, const Scene3dNode *node) {
  check_arguments(node, 7);
  cylinder(b, 0, arg(node, 0, 1), arg(node, 1, 1), segments(node, 2, 32, 3),
           segments(node, 3, 1, 1), arg(node, 4, 0) != 0, arg(node, 5, 0),
           arg(node, 6, 2 * M_PI));
}

static uint64_t hash_bytes(uint64_t hash, const void *data, size_t length) {
  const unsigned char *bytes = data;
  for (size_t i = 0; i < length; i++) {
    hash ^= bytes[i];
    hash *= 1099511628211ull;
  }
  return hash;
}

static float *attribute_floats(const Scene3dNode *attribute, int item_size,
                               size_t *items) {
  const double *values = attribute->array;
  size_t count = attribute->array_count;
  int size = attribute->item_size;
  if (attribute->args[0].set) {
    if (!attribute->args[0].numbers) {
      scene3d_fail("bufferAttribute args[0] must be a number array");
    }
    values = attribute->args[0].numbers;
    count = attribute->args[0].count;
    if (attribute->args[1].set) {
      size = (int)attribute->args[1].number;
    }
  }
  if (!values) {
    scene3d_fail("bufferAttribute needs array data");
  }
  if (size != item_size || count % (size_t)item_size) {
    scene3d_fail("bufferAttribute %s needs itemSize %d", attribute->attach, item_size);
  }
  *items = count / (size_t)item_size;
  float *floats = scene3d_allocate(count, sizeof *floats);
  for (size_t i = 0; i < count; i++) {
    floats[i] = (float)values[i];
  }
  return floats;
}

/* Deform the frame's copy once, before hashing. Drawing and picking then
 * share the same positions, and the source attributes stay in the bind pose. */
static void pose_vertices(Scene3dGeometry *geometry, const Scene3dNode *mesh,
                          const float *joints, const float *weights) {
  for (size_t i = 0; i < geometry->vertex_count; i++) {
    double position[3] = {0}, normal[3] = {0};
    float *p = geometry->positions + 3 * i;
    float *n = geometry->normals ? geometry->normals + 3 * i : NULL;
    for (int k = 0; k < 4; k++) {
      double weight = weights[4 * i + k], joint = joints[4 * i + k];
      if (!weight) {
        continue;
      }
      if (joint < 0 || joint >= mesh->bone_count || joint != floor(joint)) {
        scene3d_fail("skinnedMesh skinIndex must reference a joint in boneMatrices");
      }
      const double *m = mesh->bone_matrices + 16 * (size_t)joint;
      for (int row = 0; row < 3; row++) {
        position[row] += weight * (m[row] * p[0] + m[row + 4] * p[1] +
                                   m[row + 8] * p[2] + m[row + 12]);
        if (n) {
          normal[row] +=
              weight * (m[row] * n[0] + m[row + 4] * n[1] + m[row + 8] * n[2]);
        }
      }
    }
    for (int row = 0; row < 3; row++) {
      p[row] = (float)position[row];
      if (n) {
        n[row] = (float)normal[row];
      }
    }
  }
}

static void build_buffer(Bundle *bundle, int index, Scene3dGeometry *geometry,
                         int primitive) {
  const Node *owner = &bundle->node[index];
  const Scene3dNode *mesh = bundle->node[owner->parent].scene3d;
  size_t positions = 0, normals = 0, uvs = 0, colors = 0, distances = 0;
  size_t joint_count = 0, weight_count = 0;
  float *joints = NULL, *weights = NULL;

  for (int k = 0; k < owner->nkids; k++) {
    const Scene3dNode *attribute = bundle->node[owner->kids[k]].scene3d;
    if (!attribute || attribute->kind != Scene3dBufferAttribute) {
      scene3d_fail("bufferGeometry children must be bufferAttribute elements");
    }
    const char *attach = attribute->attach ? attribute->attach : "";
    if (!strcmp(attach, "attributes-position") && !geometry->positions) {
      geometry->positions = attribute_floats(attribute, 3, &positions);
    } else if (!strcmp(attach, "attributes-normal") && !geometry->normals) {
      geometry->normals = attribute_floats(attribute, 3, &normals);
    } else if (!strcmp(attach, "attributes-uv") && !geometry->uvs) {
      geometry->uvs = attribute_floats(attribute, 2, &uvs);
    } else if (!strcmp(attach, "attributes-color") && !geometry->colors) {
      geometry->colors = attribute_floats(attribute, 3, &colors);
    } else if (!strcmp(attach, "attributes-lineDistance") &&
               !geometry->line_distances) {
      geometry->line_distances = attribute_floats(attribute, 1, &distances);
    } else if (!strcmp(attach, "attributes-skinIndex") && !joints) {
      joints = attribute_floats(attribute, 4, &joint_count);
    } else if (!strcmp(attach, "attributes-skinWeight") && !weights) {
      weights = attribute_floats(attribute, 4, &weight_count);
    } else if (!strcmp(attach, "index") && !geometry->indices) {
      size_t items = 0;
      float *values = attribute_floats(attribute, 1, &items);
      geometry->indices = scene3d_allocate(items, sizeof *geometry->indices);
      for (size_t i = 0; i < items; i++) {
        if (values[i] < 0 || values[i] != floorf(values[i])) {
          scene3d_fail("bufferGeometry index values must be whole numbers");
        }
        geometry->indices[i] = (uint32_t)values[i];
      }
      free(values);
      geometry->index_count = items;
    } else {
      scene3d_fail("unsupported or repeated bufferAttribute attach %s", attach);
    }
  }

  if (!geometry->positions &&
      (geometry->normals || geometry->uvs || geometry->colors || geometry->indices ||
       geometry->line_distances || joints || weights)) {
    scene3d_fail("bufferGeometry needs attributes-position");
  }
  if ((geometry->normals && normals != positions) ||
      (geometry->uvs && uvs != positions) ||
      (geometry->colors && colors != positions) ||
      (geometry->line_distances && distances != positions) ||
      (joints && joint_count != positions) || (weights && weight_count != positions)) {
    scene3d_fail("bufferGeometry attributes need one item per position");
  }
  geometry->vertex_count = positions;
  if (mesh->kind == Scene3dSkinnedMesh && positions) {
    if (!joints || !weights || !mesh->bone_count) {
      scene3d_fail("skinnedMesh needs skinIndex, skinWeight and boneMatrices");
    }
    pose_vertices(geometry, mesh, joints, weights);
  }
  free(joints);
  free(weights);
  for (size_t i = 0; i < geometry->index_count; i++) {
    if (geometry->indices[i] >= positions) {
      scene3d_fail("bufferGeometry index %u is out of range", geometry->indices[i]);
    }
  }
  if (primitive == Scene3dTriangles) {
    if (!geometry->index_count && positions % 3) {
      scene3d_fail("non-indexed bufferGeometry needs whole triangles");
    }
    if (geometry->index_count % 3) {
      scene3d_fail("bufferGeometry index needs whole triangles");
    }
  } else if (primitive == Scene3dLineList &&
             (geometry->index_count ? geometry->index_count : positions) % 2) {
    scene3d_fail("lineSegments geometry needs pairs of positions");
  }
}

void scene3d_geometry_clear(Scene3dGeometry *geometry) {
  if (geometry->references && --*geometry->references) {
    memset(geometry, 0, sizeof *geometry);
    return;
  }
  free(geometry->references);
  free(geometry->positions);
  free(geometry->normals);
  free(geometry->uvs);
  free(geometry->colors);
  free(geometry->line_distances);
  free(geometry->indices);
  memset(geometry, 0, sizeof *geometry);
}

static uint64_t geometry_key(const Scene3dNode *node, const Scene3dGeometry *geometry) {
  uint64_t hash = 14695981039346656037ull;
  hash = hash_bytes(hash, &node->kind, sizeof node->kind);
  /* Identical numeric bytes with different attribute layouts need distinct VAOs. */
  unsigned attributes = (geometry->normals != NULL) | ((geometry->uvs != NULL) << 1) |
                        ((geometry->colors != NULL) << 2) |
                        ((geometry->line_distances != NULL) << 3);
  hash = hash_bytes(hash, &attributes, sizeof attributes);
  hash = hash_bytes(hash, &geometry->vertex_count, sizeof geometry->vertex_count);
  if (geometry->positions) {
    hash = hash_bytes(hash, geometry->positions,
                      geometry->vertex_count * 3 * sizeof *geometry->positions);
  }
  if (geometry->normals) {
    hash = hash_bytes(hash, geometry->normals,
                      geometry->vertex_count * 3 * sizeof *geometry->normals);
  }
  if (geometry->uvs) {
    hash = hash_bytes(hash, geometry->uvs,
                      geometry->vertex_count * 2 * sizeof *geometry->uvs);
  }
  if (geometry->colors) {
    hash = hash_bytes(hash, geometry->colors,
                      geometry->vertex_count * 3 * sizeof *geometry->colors);
  }
  if (geometry->line_distances) {
    hash = hash_bytes(hash, geometry->line_distances,
                      geometry->vertex_count * sizeof *geometry->line_distances);
  }
  if (geometry->indices) {
    hash = hash_bytes(hash, geometry->indices,
                      geometry->index_count * sizeof *geometry->indices);
  }
  return hash ? hash : 1;
}

/* A loaded model keeps its bind geometry across scene rebuilds. A node can
 * outlive the caller's value, so each independently holds the same buffers. */
void scene3d_geometry_share(Scene3dNode *node, Scene3dGeometry *source) {
  if (node->kind != Scene3dBufferGeometry || node->geometry_ready) {
    scene3d_fail("immutable geometry requires one bufferGeometry");
  }
  if (!source->references) {
    source->references = scene3d_allocate(1, sizeof *source->references);
    *source->references = 1;
    source->key = geometry_key(node, source);
  }
  (*source->references)++;
  node->geometry = *source;
  node->geometry_ready = 1;
}

void scene3d_geometry_sprite(Scene3dNode *node) {
  if (node->geometry_ready) {
    return;
  }
  Builder builder = {0};
  build_plane(&builder, node);
  node->geometry.positions = builder.positions;
  node->geometry.normals = builder.normals;
  node->geometry.uvs = builder.uvs;
  node->geometry.indices = builder.indices;
  node->geometry.vertex_count = builder.vertex_count;
  node->geometry.index_count = builder.index_count;
  node->geometry.key = geometry_key(node, &node->geometry);
  node->geometry_ready = 1;
}

void scene3d_geometry_build(Bundle *bundle, int index, Scene3dNode *node) {
  if (node->geometry_ready) {
    return;
  }
  scene3d_geometry_clear(&node->geometry);

  const Node *owner = &bundle->node[bundle->node[index].parent];
  if (owner->scene3d->kind == Scene3dSkinnedMesh &&
      node->kind != Scene3dBufferGeometry) {
    scene3d_fail("skinnedMesh needs a bufferGeometry with skinIndex and skinWeight");
  }
  if (node->kind == Scene3dBufferGeometry) {
    check_arguments(node, 0);
    build_buffer(bundle, index, &node->geometry, node->primitive);
  } else {
    if (bundle->node[index].nkids) {
      scene3d_fail("%s does not take children", scene3d_tag_name(node->kind));
    }
    Builder builder = {0};
    switch (node->kind) {
    case Scene3dPlaneGeometry:
      build_plane(&builder, node);
      break;
    case Scene3dBoxGeometry:
      build_box(&builder, node);
      break;
    case Scene3dSphereGeometry:
      build_sphere(&builder, node);
      break;
    case Scene3dCircleGeometry:
      build_circle(&builder, node);
      break;
    case Scene3dRingGeometry:
      build_ring(&builder, node);
      break;
    case Scene3dCylinderGeometry:
      build_cylinder(&builder, node);
      break;
    case Scene3dConeGeometry:
      build_cone(&builder, node);
      break;
    default:
      scene3d_fail("%s is not a geometry", scene3d_tag_name(node->kind));
    }
    node->geometry.positions = builder.positions;
    node->geometry.normals = builder.normals;
    node->geometry.uvs = builder.uvs;
    node->geometry.indices = builder.indices;
    node->geometry.vertex_count = builder.vertex_count;
    node->geometry.index_count = builder.index_count;
  }
  node->geometry.key = geometry_key(node, &node->geometry);
  node->geometry_ready = 1;
}
