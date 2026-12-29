#include <d2d1.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>

static void paths_check(HRESULT hr) {
  if (FAILED(hr)) {
    abort();
  }
}
#if defined(_WIN32)
#undef ID2D1Geometry_Simplify
#define ID2D1Geometry_Simplify(g, o, m, t, s) (g)->lpVtbl->Simplify(g, o, m, t, s)
#endif
#if !defined(_WIN32) || defined(REGION_RECORD)
#include "regions.h"
#endif
/* Wine lacks these methods. Verify their results locally without emitting
 * reference observations or adding them to the coverage score. */
#ifndef _WIN32
static void paths_portable(ID2D1Factory *f, ID2D1PathGeometry *p, ID2D1RenderTarget *t,
                           IWICBitmap *bitmap, ID2D1Mesh *mesh) {
  ID2D1Geometry *g = (ID2D1Geometry *)p;
  FLOAT area = 0, length = 0;
  D2D1_POINT_2F at, tangent;
  paths_check(ID2D1Geometry_ComputeArea(g, NULL, .1f, &area));
  paths_check(ID2D1Geometry_ComputeLength(g, NULL, .1f, &length));
  paths_check(ID2D1Geometry_ComputePointAtLength(g, 15, NULL, .1f, &at, &tangent));
  if (area != 96 || length != 40 || at.x != 14 || at.y != 6 || tangent.x != 0 ||
      tangent.y != 1) {
    abort();
  }
  D2D1_RECT_F box = {7, 5, 17, 13};
  ID2D1RectangleGeometry *rect = NULL;
  paths_check(ID2D1Factory_CreateRectangleGeometry(f, &box, &rect));
  ID2D1Geometry *b = (ID2D1Geometry *)rect;
  D2D1_GEOMETRY_RELATION rel;
  paths_check(ID2D1Geometry_CompareWithGeometry(g, b, NULL, .1f, &rel));
  if (rel != D2D1_GEOMETRY_RELATION_OVERLAP) {
    abort();
  }
  /* A 2-unit miter stroke around a 10 by 8 rectangle surrounds an
   * 8 by 6 hole inside a 12 by 10 outer contour. */
  D2D1_RECT_F wide;
  paths_check(ID2D1Geometry_GetWidenedBounds(b, 2, NULL, NULL, .1f, &wide));
  if (wide.left != 6 || wide.top != 4 || wide.right != 18 || wide.bottom != 14) {
    abort();
  }
  const FLOAT expected[] = {134, 42, 92, 54, 96, 96, 12 * 10 - 8 * 6};
  for (int i = 0; i < 7; i++) {
    ID2D1PathGeometry *copy = NULL;
    ID2D1GeometrySink *out = NULL;
    paths_check(ID2D1Factory_CreatePathGeometry(f, &copy));
    paths_check(ID2D1PathGeometry_Open(copy, &out));
    ID2D1SimplifiedGeometrySink *s = (ID2D1SimplifiedGeometrySink *)out;
    if (i == 6) {
      paths_check(ID2D1Geometry_Widen(b, 2, NULL, NULL, .1f, s));
    } else if (i == 5) {
      paths_check(ID2D1PathGeometry_Stream(p, out));
    } else if (i == 4) {
      paths_check(ID2D1Geometry_Outline(g, NULL, .1f, s));
    } else {
      paths_check(
          ID2D1Geometry_CombineWithGeometry(g, b, (D2D1_COMBINE_MODE)i, NULL, .1f, s));
    }
    paths_check(ID2D1GeometrySink_Close(out));
    ID2D1GeometrySink_Release(out);
    paths_check(ID2D1PathGeometry_ComputeArea(copy, NULL, .1f, &area));
    if (area != expected[i]) {
      abort();
    }
    ID2D1PathGeometry_Release(copy);
  }
  ID2D1RectangleGeometry_Release(rect);
  ID2D1TessellationSink *ts = NULL;
  paths_check(ID2D1Mesh_Open(mesh, &ts));
  paths_check(ID2D1Geometry_Tessellate(g, NULL, .1f, ts));
  D2D1_TRIANGLE tri = {{24, 20}, {24, 30}, {34, 20}};
  ID2D1TessellationSink_AddTriangles(ts, &tri, 1);
  paths_check(ID2D1TessellationSink_Close(ts));
  ID2D1TessellationSink_Release(ts);
  ID2D1SolidColorBrush *brush = NULL;
  D2D1_COLOR_F red = {1, 0, 0, 1};
  paths_check(ID2D1RenderTarget_CreateSolidColorBrush(t, &red, NULL, &brush));
  ID2D1RenderTarget_SetAntialiasMode(t, D2D1_ANTIALIAS_MODE_ALIASED);
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_FillMesh(t, mesh, (ID2D1Brush *)brush);
  paths_check(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  BYTE pixels[64 * 64 * 4];
  paths_check(IWICBitmap_CopyPixels(bitmap, NULL, 256, sizeof pixels, pixels));
  if (pixels[(6 * 64 + 8) * 4 + 2] != 255 || pixels[(21 * 64 + 25) * 4 + 2] != 255 ||
      pixels[(29 * 64 + 33) * 4 + 3]) {
    abort();
  }
  ID2D1SolidColorBrush_Release(brush);
}
#endif
/* To verify the table independently, compile the MinGW standalone program
 * with -DPATH_REGION_REFERENCE and link -lgdi32. Wine returns E_NOTIMPL for
 * CompareWithGeometry, CombineWithGeometry and Outline, so these GDI
 * comparisons remain unscored and produce no method observations.
 * Unit-cell areas and exposed edges are exact for these axis-aligned inputs. */
#if !defined(_WIN32) || defined(PATH_REGION_REFERENCE)
static void paths_boundaries(ID2D1Factory *f) {
  /* Recorded with CreateRectRgn, CombineRgn and PtInRegion. Each row is
   * relation followed by area and perimeter for union, intersection, XOR,
   * and exclusion. Equality satisfies both containment directions. */
  const int expected[][9] = {
      {4, 184, 58, 56, 30, 128, 88, 64, 44}, {3, 120, 44, 16, 16, 104, 60, 104, 60},
      {1, 190, 58, 0, 0, 190, 58, 120, 44},  {1, 140, 62, 0, 0, 140, 62, 120, 44},
      {1, 132, 58, 0, 0, 132, 58, 120, 44},  {3, 120, 44, 120, 44, 0, 0, 0, 0},
      {2, 288, 68, 120, 44, 168, 112, 0, 0}};
  const int boxes[][4] = {{8, 7, 20, 17},   {6, 5, 10, 9},  {16, 4, 23, 14},
                          {16, 14, 21, 18}, {19, 6, 23, 9}, {4, 4, 16, 14},
                          {2, 1, 20, 17}};
#ifdef _WIN32
  (void)f;
  const int operations[] = {RGN_OR, RGN_AND, RGN_XOR, RGN_DIFF};
  HRGN left = CreateRectRgn(4, 4, 16, 14);
#else
  D2D1_RECT_F box = {4, 4, 16, 14};
  ID2D1RectangleGeometry *rect = NULL;
  paths_check(ID2D1Factory_CreateRectangleGeometry(f, &box, &rect));
  ID2D1Geometry *left = (ID2D1Geometry *)rect;
#endif
  for (int i = 0; i < 7; i++) {
    const int *b = boxes[i];
#ifdef _WIN32
    HRGN right = CreateRectRgn(b[0], b[1], b[2], b[3]),
         result = CreateRectRgn(0, 0, 0, 0);
    if (!left || !right || !result) {
      abort();
    }
    int relation;
    int kind = CombineRgn(result, left, right, RGN_AND);
    if (kind == ERROR) {
      abort();
    }
    if (kind == NULLREGION) {
      relation = D2D1_GEOMETRY_RELATION_DISJOINT;
    } else if (EqualRgn(result, right)) {
      relation = D2D1_GEOMETRY_RELATION_CONTAINS;
    } else if (EqualRgn(result, left)) {
      relation = D2D1_GEOMETRY_RELATION_IS_CONTAINED;
    } else {
      relation = D2D1_GEOMETRY_RELATION_OVERLAP;
    }
#else
    /* Only the second operand receives the translation. */
    D2D1_MATRIX_3X2_F shift = {1, 0, 0, 1, 3, -2};
    D2D1_RECT_F source = {b[0] - 3, b[1] + 2, b[2] - 3, b[3] + 2};
    ID2D1RectangleGeometry *other = NULL;
    paths_check(ID2D1Factory_CreateRectangleGeometry(f, &source, &other));
    ID2D1Geometry *right = (ID2D1Geometry *)other;
    D2D1_GEOMETRY_RELATION relation;
    paths_check(
        ID2D1Geometry_CompareWithGeometry(left, right, &shift, .01f, &relation));
#endif
    if ((int)relation != expected[i][0]) {
      abort();
    }
    for (int op = 0; op < 4; op++) {
#ifdef _WIN32
      if (CombineRgn(result, left, right, operations[op]) == ERROR) {
        abort();
      }
      int area = 0, length = 0;
      for (int y = 0; y < 20; y++) {
        for (int x = 0; x < 25; x++) {
          if (PtInRegion(result, x, y)) {
            area++;
            length += !PtInRegion(result, x - 1, y) + !PtInRegion(result, x + 1, y) +
                      !PtInRegion(result, x, y - 1) + !PtInRegion(result, x, y + 1);
          }
        }
      }
      if (area != expected[i][1 + 2 * op] || length != expected[i][2 + 2 * op]) {
        abort();
      }
#else
      FLOAT area = 0, length = 0;
      ID2D1PathGeometry *combined = NULL;
      for (int pass = 0; pass < 2; pass++) {
        ID2D1PathGeometry *dest = NULL;
        ID2D1GeometrySink *out = NULL;
        paths_check(ID2D1Factory_CreatePathGeometry(f, &dest));
        paths_check(ID2D1PathGeometry_Open(dest, &out));
        ID2D1SimplifiedGeometrySink *sink = (ID2D1SimplifiedGeometrySink *)out;
        if (!pass) {
          paths_check(ID2D1Geometry_CombineWithGeometry(
              left, right, (D2D1_COMBINE_MODE)op, &shift, .01f, sink));
        } else {
          paths_check(
              ID2D1Geometry_Outline((ID2D1Geometry *)combined, NULL, .01f, sink));
        }
        paths_check(ID2D1GeometrySink_Close(out));
        ID2D1GeometrySink_Release(out);
        paths_check(ID2D1PathGeometry_ComputeArea(dest, NULL, .01f, &area));
        paths_check(ID2D1PathGeometry_ComputeLength(dest, NULL, .01f, &length));
        if (area != expected[i][1 + 2 * op] || length != expected[i][2 + 2 * op]) {
          abort();
        }
        if (pass) {
          ID2D1PathGeometry_Release(dest);
        } else {
          combined = dest;
        }
      }
      ID2D1PathGeometry_Release(combined);
#endif
    }
#ifdef _WIN32
    DeleteObject(result);
    DeleteObject(right);
#else
    ID2D1RectangleGeometry_Release(other);
#endif
  }
#ifdef _WIN32
  DeleteObject(left);
#else
  ID2D1RectangleGeometry_Release(rect);
  /* The diagonals of a bow tie meet between input vertices. Outlining the
   * two touching triangles must not add a horizontal edge at the crossing. */
  ID2D1PathGeometry *bow = NULL, *outline = NULL;
  ID2D1GeometrySink *writer = NULL;
  paths_check(ID2D1Factory_CreatePathGeometry(f, &bow));
  paths_check(ID2D1PathGeometry_Open(bow, &writer));
  D2D1_POINT_2F first = {2, 2}, points[] = {{10, 10}, {2, 10}, {10, 2}};
  ID2D1GeometrySink_BeginFigure(writer, first, D2D1_FIGURE_BEGIN_FILLED);
  ID2D1GeometrySink_AddLines(writer, points, 3);
  ID2D1GeometrySink_EndFigure(writer, D2D1_FIGURE_END_CLOSED);
  paths_check(ID2D1GeometrySink_Close(writer));
  ID2D1GeometrySink_Release(writer);
  paths_check(ID2D1Factory_CreatePathGeometry(f, &outline));
  paths_check(ID2D1PathGeometry_Open(outline, &writer));
  paths_check(ID2D1Geometry_Outline((ID2D1Geometry *)bow, NULL, .01f,
                                    (ID2D1SimplifiedGeometrySink *)writer));
  paths_check(ID2D1GeometrySink_Close(writer));
  ID2D1GeometrySink_Release(writer);
  UINT32 figures = 0;
  FLOAT area = 0, length = 0;
  paths_check(ID2D1PathGeometry_GetFigureCount(outline, &figures));
  paths_check(ID2D1PathGeometry_ComputeArea(outline, NULL, .01f, &area));
  paths_check(ID2D1PathGeometry_ComputeLength(outline, NULL, .01f, &length));
  if (figures != 2 || area != 32 || length < 38.6273f || length > 38.6275f) {
    abort();
  }
  ID2D1PathGeometry_Release(outline);
  ID2D1PathGeometry_Release(bow);
#endif
}
#endif
/* Wine's mesh sink is unavailable. Compare the tessellated fill against
 * Direct2D filling the source path, with a separate pixel-by-pixel oracle.
 * Keep the mesh checks out of the method observations. */
static void paths_clipped_spans(ID2D1Factory *f, ID2D1RenderTarget *t,
                                IWICBitmap *bitmap) {
  D2D1_COLOR_F background = {0, 1, 0, 1};
  D2D1_MATRIX_3X2_F identity = {1, 0, 0, 1, 0, 0}, transform = {-2, 0, 0, 1, 50, 3};
  D2D1_RECT_F clip = {7, 8, 43, 36};
  ID2D1RenderTarget_SetAntialiasMode(t, D2D1_ANTIALIAS_MODE_ALIASED);
  for (int mode = 0; mode < 2; mode++) {
    ID2D1PathGeometry *path = NULL;
    ID2D1GeometrySink *sink = NULL;
    paths_check(ID2D1Factory_CreatePathGeometry(f, &path));
    paths_check(ID2D1PathGeometry_Open(path, &sink));
    ID2D1GeometrySink_SetFillMode(sink, (D2D1_FILL_MODE)mode);
    for (int inner = 0; inner < 2; inner++) {
      D2D1_POINT_2F start = {inner ? 7 : 1, inner ? 11 : 1};
      FLOAT right = inner ? 17 : 27, bottom = inner ? 24 : 39;
      D2D1_POINT_2F edges[] = {{right, start.y}, {right, bottom}, {start.x, bottom}};
      ID2D1GeometrySink_BeginFigure(sink, start, D2D1_FIGURE_BEGIN_FILLED);
      ID2D1GeometrySink_AddLines(sink, edges, 3);
      ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
    }
    paths_check(ID2D1GeometrySink_Close(sink));
    ID2D1GeometrySink_Release(sink);
    ID2D1Geometry *g = (ID2D1Geometry *)path;
#ifndef _WIN32
    ID2D1Mesh *mesh = NULL;
    ID2D1TessellationSink *ts = NULL;
    paths_check(ID2D1RenderTarget_CreateMesh(t, &mesh));
    paths_check(ID2D1Mesh_Open(mesh, &ts));
    paths_check(ID2D1Geometry_Tessellate(g, NULL, .1f, ts));
    paths_check(ID2D1TessellationSink_Close(ts));
    ID2D1TessellationSink_Release(ts);
#endif
    for (int alpha = 255; alpha >= 128; alpha -= 127) {
      D2D1_COLOR_F magenta = {1, 0, 1, alpha / 255.0f};
      ID2D1SolidColorBrush *solid = NULL;
      paths_check(ID2D1RenderTarget_CreateSolidColorBrush(t, &magenta, NULL, &solid));
      ID2D1Brush *brush = (ID2D1Brush *)solid;
#ifdef _WIN32
      int draws = 1;
#else
      int draws = 2;
#endif
      for (int draw = 0; draw < draws; draw++) {
        ID2D1RenderTarget_BeginDraw(t);
        ID2D1RenderTarget_Clear(t, &background);
        ID2D1RenderTarget_PushAxisAlignedClip(t, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
        ID2D1RenderTarget_SetTransform(t, &transform);
        if (!draw) {
          ID2D1RenderTarget_FillGeometry(t, g, brush, NULL);
        }
#ifndef _WIN32
        else {
          ID2D1RenderTarget_FillMesh(t, mesh, brush);
        }
#endif
        ID2D1RenderTarget_SetTransform(t, &identity);
        ID2D1RenderTarget_PopAxisAlignedClip(t);
        paths_check(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
        BYTE pixels[64 * 64 * 4];
        paths_check(IWICBitmap_CopyPixels(bitmap, NULL, 256, sizeof pixels, pixels));
#ifdef REGION_BENCH
        unsigned hash = 2166136261u;
#endif
        for (int y = 0; y < 64; y++) {
          for (int x = 0; x < 64; x++) {
            int hole = !mode && x >= 16 && x < 36 && y >= 14 && y < 27;
            int value = !hole && x >= 7 && x < 43 && y >= 8 && y < 36 ? alpha : 0;
            BYTE *px = pixels + 4 * (64 * y + x);
            if (px[0] != value || px[1] != 255 - value || px[2] != value ||
                px[3] != 255) {
              abort();
            }
#ifdef REGION_BENCH
            for (int j = 0; j < 4; j++) {
              hash = (hash ^ px[j]) * 16777619u;
            }
#endif
          }
        }
#ifdef REGION_BENCH
        fprintf(stderr, "mode %d alpha %d mesh %d BGRA %08x\n", mode, alpha, draw,
                hash);
#endif
      }
      ID2D1SolidColorBrush_Release(solid);
    }
#ifndef _WIN32
    ID2D1Mesh_Release(mesh);
#endif
    ID2D1PathGeometry_Release(path);
  }
}

static void paths_cases(void) {
  ID2D1Factory *f = NULL;
  ID2D1PathGeometry *p = NULL, *copy = NULL;
  ID2D1GeometrySink *s = NULL, *out = NULL;
  paths_check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory,
                                NULL, (void **)&f));
#if !defined(_WIN32) || defined(PATH_REGION_REFERENCE)
  paths_boundaries(f);
#endif
  HRESULT hr = ID2D1Factory_CreatePathGeometry(f, &p);
  paths_check(hr);
  printf("ID2D1Factory_CreatePathGeometry %d %d\n", (int)hr, p != NULL);
  UINT32 n = 0, k = 0;
  HRESULT early = ID2D1PathGeometry_GetFigureCount(p, &n);
  paths_check(ID2D1PathGeometry_Open(p, &s));
  D2D1_POINT_2F a = {2, 3}, b = {14, 3}, edges[] = {{14, 11}, {2, 11}};
  ID2D1SimplifiedGeometrySink *simple = (ID2D1SimplifiedGeometrySink *)s;
  ID2D1SimplifiedGeometrySink_SetFillMode(simple, D2D1_FILL_MODE_WINDING);
  ID2D1SimplifiedGeometrySink_BeginFigure(simple, a, D2D1_FIGURE_BEGIN_FILLED);
  ID2D1GeometrySink_AddLine(s, b);
  ID2D1SimplifiedGeometrySink_AddLines(simple, edges, 2);
  ID2D1SimplifiedGeometrySink_EndFigure(simple, D2D1_FIGURE_END_CLOSED);
  paths_check(ID2D1SimplifiedGeometrySink_Close(simple));
  hr = ID2D1SimplifiedGeometrySink_Close(simple);
  printf("ID2D1SimplifiedGeometrySink_Close %d\n", (int)hr);
  ID2D1GeometrySink_Release(s);
  hr = ID2D1PathGeometry_Open(p, &s);
  printf("ID2D1PathGeometry_Open %d\n", (int)hr);
  paths_check(ID2D1PathGeometry_GetFigureCount(p, &n));
  paths_check(ID2D1PathGeometry_GetSegmentCount(p, &k));
  printf("ID2D1PathGeometry_GetFigureCount %d %u\n", (int)early, n);
  printf("ID2D1PathGeometry_GetSegmentCount %u\n", k);
  ID2D1Geometry *g = (ID2D1Geometry *)p;
  D2D1_MATRIX_3X2_F m = {2, 0, 0, 3, 5, 1};
  D2D1_RECT_F r = {0};
  paths_check(ID2D1Geometry_GetBounds(g, &m, &r));
  printf("ID2D1SimplifiedGeometrySink_BeginFigure %u %d %d\n", n, (int)r.left,
         (int)r.top);
  printf("ID2D1SimplifiedGeometrySink_AddLines %d %d\n", (int)r.right, (int)r.bottom);
  printf("ID2D1SimplifiedGeometrySink_EndFigure %u\n", k);
  paths_check(ID2D1Factory_CreatePathGeometry(f, &copy));
  paths_check(ID2D1PathGeometry_Open(copy, &out));
  hr = ID2D1Geometry_Simplify(g, D2D1_GEOMETRY_SIMPLIFICATION_OPTION_LINES, &m, .1f,
                              (ID2D1SimplifiedGeometrySink *)out);
  if (SUCCEEDED(hr)) {
    paths_check(ID2D1GeometrySink_Close(out));
    paths_check(ID2D1PathGeometry_GetSegmentCount(copy, &k));
    paths_check(ID2D1PathGeometry_GetBounds(copy, NULL, &r));
    printf("ID2D1Geometry_Simplify %u %d %d\n", k, (int)r.left, (int)r.bottom);
  }
  ID2D1GeometrySink_Release(out);
  ID2D1PathGeometry_Release(copy);
  D2D1_RECT_F box = {7, 5, 17, 13};
  ID2D1RectangleGeometry *rect = NULL;
  paths_check(ID2D1Factory_CreateRectangleGeometry(f, &box, &rect));
  ID2D1Geometry *src[] = {g, (ID2D1Geometry *)rect}, *got[2] = {0};
  ID2D1GeometryGroup *group = NULL;
  hr = ID2D1Factory_CreateGeometryGroup(f, D2D1_FILL_MODE_ALTERNATE, src, 2, &group);
  if (SUCCEEDED(hr)) {
    printf("ID2D1Factory_CreateGeometryGroup %d %d\n", (int)hr, group != NULL);
    printf("ID2D1GeometryGroup_GetFillMode %d\n",
           ID2D1GeometryGroup_GetFillMode(group));
    printf("ID2D1GeometryGroup_GetSourceGeometryCount %u\n",
           ID2D1GeometryGroup_GetSourceGeometryCount(group));
    ID2D1GeometryGroup_GetSourceGeometries(group, got, 2);
    printf("ID2D1GeometryGroup_GetSourceGeometries %d %d\n", got[0] == src[0],
           got[1] == src[1]);
    ID2D1Geometry_Release(got[0]);
    ID2D1Geometry_Release(got[1]);
    ID2D1GeometryGroup_Release(group);
  }
  ID2D1RectangleGeometry_Release(rect);
  D2D1_BEZIER_SEGMENT c[] = {
      {{3, 0}, {5, 0}, {6, 3}}, {{7, 6}, {8, 6}, {9, 3}}, {{10, 0}, {11, 0}, {12, 3}}};
  D2D1_QUADRATIC_BEZIER_SEGMENT q[] = {
      {{13, 6}, {14, 3}}, {{15, 0}, {16, 3}}, {{17, 6}, {18, 3}}};
  D2D1_ARC_SEGMENT arc = {
      {22, 3}, {2, 2}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL};
  const char *names[] = {"ID2D1GeometrySink_AddLine",
                         "ID2D1GeometrySink_AddBezier",
                         "ID2D1SimplifiedGeometrySink_AddBeziers",
                         "ID2D1GeometrySink_AddQuadraticBezier",
                         "ID2D1GeometrySink_AddQuadraticBeziers",
                         "ID2D1GeometrySink_AddArc"};
  for (int i = 0; i < 6; i++) {
    paths_check(ID2D1Factory_CreatePathGeometry(f, &copy));
    paths_check(ID2D1PathGeometry_Open(copy, &s));
    simple = (ID2D1SimplifiedGeometrySink *)s;
    ID2D1SimplifiedGeometrySink_BeginFigure(simple, a, D2D1_FIGURE_BEGIN_FILLED);
    ID2D1SimplifiedGeometrySink_SetSegmentFlags(simple,
                                                D2D1_PATH_SEGMENT_FORCE_UNSTROKED);
    switch (i) {
    case 0:
      ID2D1GeometrySink_AddLine(s, b);
      break;
    case 1:
      ID2D1GeometrySink_AddBezier(s, c);
      break;
    case 2:
      ID2D1SimplifiedGeometrySink_AddBeziers(simple, c, 3);
      break;
    case 3:
      ID2D1GeometrySink_AddQuadraticBezier(s, q);
      break;
    case 4:
      ID2D1GeometrySink_AddQuadraticBeziers(s, q, 3);
      break;
    case 5:
      ID2D1GeometrySink_AddArc(s, &arc);
      break;
    }
    D2D1_POINT_2F tail = {4, 12};
    ID2D1GeometrySink_AddLine(s, tail);
    ID2D1SimplifiedGeometrySink_EndFigure(simple, D2D1_FIGURE_END_OPEN);
    paths_check(ID2D1SimplifiedGeometrySink_Close(simple));
    paths_check(ID2D1PathGeometry_GetSegmentCount(copy, &k));
    paths_check(ID2D1PathGeometry_GetBounds(copy, NULL, &r));
#ifndef _WIN32
    /* Wine ignores FORCE_UNSTROKED on the same edge. */
    if (i == 0) {
      BOOL hit = 0, regular = 0;
      D2D1_POINT_2F test = {8, 3};
      ID2D1Geometry *flagged = (ID2D1Geometry *)copy;
      paths_check(flagged->lpVtbl->StrokeContainsPoint(flagged, test, 2, NULL, NULL,
                                                       .1f, &hit));
      paths_check(
          g->lpVtbl->StrokeContainsPoint(g, test, 2, NULL, NULL, .1f, &regular));
      if (!regular || hit) {
        abort();
      }
    }
#endif
    printf("%s %u %d %d\n", names[i], k, (int)r.left, (int)r.right);
    ID2D1GeometrySink_Release(s);
    ID2D1PathGeometry_Release(copy);
  }
  for (int mode = 0; mode < 2; mode++) {
    paths_check(ID2D1Factory_CreatePathGeometry(f, &copy));
    paths_check(ID2D1PathGeometry_Open(copy, &s));
    simple = (ID2D1SimplifiedGeometrySink *)s;
    ID2D1SimplifiedGeometrySink_SetFillMode(simple, (D2D1_FILL_MODE)mode);
    for (int i = 0; i < 2; i++) {
      D2D1_POINT_2F v = {2 + i * 4, 3},
                    pts[] = {{14 + i * 4, 3}, {14 + i * 4, 11}, {2 + i * 4, 11}};
      ID2D1SimplifiedGeometrySink_BeginFigure(simple, v, D2D1_FIGURE_BEGIN_FILLED);
      ID2D1SimplifiedGeometrySink_AddLines(simple, pts, 3);
      ID2D1SimplifiedGeometrySink_EndFigure(simple, D2D1_FIGURE_END_CLOSED);
    }
    paths_check(ID2D1SimplifiedGeometrySink_Close(simple));
    BOOL inside = 0;
    D2D1_POINT_2F mid = {9, 7};
    ID2D1Geometry *overlap = (ID2D1Geometry *)copy;
    paths_check(overlap->lpVtbl->FillContainsPoint(overlap, mid, NULL, .1f, &inside));
    if (!mode) {
      printf("ID2D1SimplifiedGeometrySink_SetFillMode %d", inside);
    } else {
      printf(" %d\n", inside);
    }
    ID2D1GeometrySink_Release(s);
    ID2D1PathGeometry_Release(copy);
  }
  IWICImagingFactory *wic = NULL;
  IWICBitmap *bitmap = NULL;
  ID2D1RenderTarget *t = NULL;
  D2D1_RENDER_TARGET_PROPERTIES props = {0};
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IWICImagingFactory, (void **)&wic)) ||
      FAILED(IWICImagingFactory_CreateBitmap(wic, 64, 64,
                                             &GUID_WICPixelFormat32bppPBGRA,
                                             WICBitmapCacheOnLoad, &bitmap)) ||
      FAILED(ID2D1Factory_CreateWicBitmapRenderTarget(f, bitmap, &props, &t))) {
    abort();
  }
  ID2D1Mesh *mesh = NULL;
  hr = ID2D1RenderTarget_CreateMesh(t, &mesh);
  if (SUCCEEDED(hr)) {
    printf("ID2D1RenderTarget_CreateMesh %d %d\n", (int)hr, mesh != NULL);
#ifndef _WIN32
    paths_portable(f, p, t, bitmap, mesh);
    ID2D1Mesh_Release(mesh);
    paths_check(ID2D1RenderTarget_CreateMesh(t, &mesh));
#endif
#if !defined(_WIN32) || defined(REGION_RECORD)
    region_cases(f, t, bitmap, mesh);
#endif
    ID2D1Mesh_Release(mesh);
  }
  paths_clipped_spans(f, t, bitmap);
  ID2D1PathGeometry_Release(p);
  ID2D1RenderTarget_Release(t);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(f);
  CoUninitialize();
}
#ifndef D2D_SUITE
int main(void) {
  paths_cases();
  return 0;
}
#endif
