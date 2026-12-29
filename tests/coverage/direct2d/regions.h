/* Unscored pixel checks. Build paths.c with -DREGION_RECORD and the MinGW
 * system.h bindings under Wine to regenerate regions-wine.inc from stdout
 * (lines starting with a decimal digit). Wine draws the operands separately.
 * Only the portable run calls the region and mesh methods under test. */
#ifdef REGION_BENCH
#ifndef _WIN32
#include <time.h>
#endif
static double region_now(void) {
#ifdef _WIN32
  LARGE_INTEGER now, freq;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&now);
  return (double)now.QuadPart / freq.QuadPart;
#else
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec + now.tv_nsec * 1e-9;
#endif
}
#endif

static void region_read(IWICBitmap *surface, BYTE *pixels) {
  paths_check(IWICBitmap_CopyPixels(surface, NULL, 256, 16384, pixels));
}

static void region_check(int index, unsigned value) {
#ifdef _WIN32
  (void)index;
  printf("%uu,\n", value);
#else
  static const unsigned expected[] = {
#include "regions-wine.inc"
  };
  if (index >= (int)(sizeof expected / sizeof expected[0]) ||
      expected[index] != value) {
    printf("region %d got %u\n", index, value);
    abort();
  }
#endif
}

static void region_pixels(int index, const BYTE *pixels) {
  unsigned hash = 2166136261u;
  int count = 0;
  for (int i = 0; i < 16384; i++) {
    hash = (hash ^ pixels[i]) * 16777619u;
    count += pixels[i] != 0;
  }
  if (!count) {
    abort();
  }
  region_check(index, hash);
}

static void region_draw(ID2D1RenderTarget *t, ID2D1Brush *red, ID2D1Geometry *g,
                        FLOAT width) {
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  if (width) {
    ID2D1RenderTarget_DrawGeometry(t, g, red, width, NULL);
  } else {
    ID2D1RenderTarget_FillGeometry(t, g, red, NULL);
  }
  paths_check(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
}

static void region_cases(ID2D1Factory *f, ID2D1RenderTarget *t, IWICBitmap *surface,
                         ID2D1Mesh *mesh) {
  (void)mesh;
  ID2D1SolidColorBrush *solid = NULL;
  D2D1_COLOR_F color = {1, 0, 0, 1};
  paths_check(ID2D1RenderTarget_CreateSolidColorBrush(t, &color, NULL, &solid));
  ID2D1Brush *red = (ID2D1Brush *)solid;
  ID2D1RenderTarget_SetAntialiasMode(t, D2D1_ANTIALIAS_MODE_ALIASED);
  ID2D1PathGeometry *path = NULL;
  ID2D1GeometrySink *sink = NULL;
  paths_check(ID2D1Factory_CreatePathGeometry(f, &path));
  paths_check(ID2D1PathGeometry_Open(path, &sink));
  D2D1_POINT_2F start = {4, 6},
                edges[] = {{40, 6}, {40, 18}, {20, 18}, {20, 40}, {4, 40}};
  ID2D1GeometrySink_BeginFigure(sink, start, D2D1_FIGURE_BEGIN_FILLED);
  ID2D1GeometrySink_AddLines(sink, edges, 5);
  ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
  paths_check(ID2D1GeometrySink_Close(sink));
  ID2D1GeometrySink_Release(sink);
  ID2D1Geometry *a = (ID2D1Geometry *)path;
  BYTE pixels[16384];
  region_draw(t, red, a, 0);
#ifdef REGION_BENCH
  for (int trial = 0; trial < 5; trial++) {
    double before = region_now();
    for (int j = 0; j < 128; j++) {
      region_draw(t, red, a, 0);
    }
    fprintf(stderr, "clear + FillGeometry + EndDraw %.3f us/frame\n",
            (region_now() - before) * 1e6 / 128);
  }
#endif
  region_read(surface, pixels);
  region_pixels(0, pixels);
  D2D1_RECT_F boxes[] = {
      {12, 12, 32, 30}, {7, 9, 15, 27}, {2, 3, 44, 44}, {45, 28, 55, 38}};
#ifdef _WIN32
  BYTE left[16384], right[16384];
  region_read(surface, left);
#endif
  int index = 1;
  for (int n = 0; n < 4; n++) {
    ID2D1RectangleGeometry *rect = NULL;
    paths_check(ID2D1Factory_CreateRectangleGeometry(f, &boxes[n], &rect));
    ID2D1Geometry *b = (ID2D1Geometry *)rect;
    D2D1_GEOMETRY_RELATION relation;
#ifdef _WIN32
    region_draw(t, red, b, 0);
    region_read(surface, right);
    int both = 0, only_a = 0, only_b = 0;
    for (int j = 3; j < 16384; j += 4) {
      both += left[j] && right[j];
      only_a += left[j] && !right[j];
      only_b += right[j] && !left[j];
    }
    if (!both && !only_b) {
      abort();
    }
    relation = !both     ? D2D1_GEOMETRY_RELATION_DISJOINT
               : !only_a ? D2D1_GEOMETRY_RELATION_IS_CONTAINED
               : !only_b ? D2D1_GEOMETRY_RELATION_CONTAINS
                         : D2D1_GEOMETRY_RELATION_OVERLAP;
#else
    paths_check(ID2D1Geometry_CompareWithGeometry(a, b, NULL, .1f, &relation));
#endif
    region_check(index++, relation);
    if (!n) {
      D2D1_RECT_F bounds = {64, 64, 0, 0};
#ifdef _WIN32
      region_draw(t, red, b, 4);
      region_read(surface, pixels);
      for (int j = 0; j < 4096; j++) {
        if (pixels[4 * j + 3]) {
          int x = j % 64, y = j / 64;
          if (x < bounds.left) {
            bounds.left = x;
          }
          if (y < bounds.top) {
            bounds.top = y;
          }
          if (x >= bounds.right) {
            bounds.right = x + 1;
          }
          if (y >= bounds.bottom) {
            bounds.bottom = y + 1;
          }
        }
      }
#else
      paths_check(ID2D1Geometry_GetWidenedBounds(b, 4, NULL, NULL, .1f, &bounds));
#endif
      if (bounds.left != (int)bounds.left || bounds.top != (int)bounds.top ||
          bounds.right != (int)bounds.right || bounds.bottom != (int)bounds.bottom) {
        abort();
      }
      region_check(index++, (unsigned)bounds.left + 256u * (unsigned)bounds.top +
                                65536u * (unsigned)bounds.right +
                                16777216u * (unsigned)bounds.bottom);
      for (int op = 0; op < 7; op++) {
#ifdef _WIN32
        if (op < 4) {
          for (int j = 0; j < 16384; j++) {
            BYTE x = left[j], y = right[j];
            pixels[j] = op == 0 ? x | y : op == 1 ? x & y : op == 2 ? x ^ y : x & ~y;
          }
        } else if (op == 6) {
          region_draw(t, red, b, 4);
          region_read(surface, pixels);
        }
        if (op == 4 || op == 5) {
          for (int j = 0; j < 16384; j++) {
            pixels[j] = left[j];
          }
        }
#else
        ID2D1PathGeometry *result = NULL;
        paths_check(ID2D1Factory_CreatePathGeometry(f, &result));
        paths_check(ID2D1PathGeometry_Open(result, &sink));
        ID2D1SimplifiedGeometrySink *s = (ID2D1SimplifiedGeometrySink *)sink;
        if (op == 6) {
          paths_check(ID2D1Geometry_Widen(b, 4, NULL, NULL, .1f, s));
        } else if (op == 5) {
          paths_check(ID2D1PathGeometry_Stream(path, sink));
        } else if (op == 4) {
          paths_check(ID2D1Geometry_Outline(a, NULL, .1f, s));
        } else {
          paths_check(ID2D1Geometry_CombineWithGeometry(a, b, (D2D1_COMBINE_MODE)op,
                                                        NULL, .1f, s));
        }
        paths_check(ID2D1GeometrySink_Close(sink));
        ID2D1GeometrySink_Release(sink);
        region_draw(t, red, (ID2D1Geometry *)result, 0);
        region_read(surface, pixels);
        ID2D1PathGeometry_Release(result);
#endif
        region_pixels(index++, pixels);
      }
    }
    ID2D1RectangleGeometry_Release(rect);
  }
  D2D1_TRIANGLE tri = {{30, 42}, {30, 54}, {54, 42}};
#ifdef _WIN32
  ID2D1PathGeometry *extra = NULL;
  paths_check(ID2D1Factory_CreatePathGeometry(f, &extra));
  paths_check(ID2D1PathGeometry_Open(extra, &sink));
  ID2D1GeometrySink_BeginFigure(sink, tri.point1, D2D1_FIGURE_BEGIN_FILLED);
  ID2D1GeometrySink_AddLine(sink, tri.point2);
  ID2D1GeometrySink_AddLine(sink, tri.point3);
  ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
  paths_check(ID2D1GeometrySink_Close(sink));
  ID2D1GeometrySink_Release(sink);
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_FillGeometry(t, a, red, NULL);
  ID2D1RenderTarget_FillGeometry(t, (ID2D1Geometry *)extra, red, NULL);
  paths_check(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  ID2D1PathGeometry_Release(extra);
#else
  ID2D1TessellationSink *ts = NULL;
  paths_check(ID2D1Mesh_Open(mesh, &ts));
  paths_check(ID2D1Geometry_Tessellate(a, NULL, .1f, ts));
  ID2D1TessellationSink_AddTriangles(ts, &tri, 1);
  paths_check(ID2D1TessellationSink_Close(ts));
  ID2D1TessellationSink_Release(ts);
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_FillMesh(t, mesh, red);
  paths_check(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
#endif
  region_read(surface, pixels);
  region_pixels(index++, pixels);
  /* Omit the first edge. The equivalent Wine stroke is one vertical line. */
#ifdef _WIN32
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_DrawLine(t, edges[0], edges[1], red, 4, NULL);
  paths_check(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
#else
  ID2D1PathGeometry *flagged = NULL;
  paths_check(ID2D1Factory_CreatePathGeometry(f, &flagged));
  paths_check(ID2D1PathGeometry_Open(flagged, &sink));
  ID2D1SimplifiedGeometrySink *simple = (ID2D1SimplifiedGeometrySink *)sink;
  ID2D1GeometrySink_BeginFigure(sink, start, D2D1_FIGURE_BEGIN_HOLLOW);
  ID2D1SimplifiedGeometrySink_SetSegmentFlags(simple,
                                              D2D1_PATH_SEGMENT_FORCE_UNSTROKED);
  ID2D1GeometrySink_AddLine(sink, edges[0]);
  ID2D1SimplifiedGeometrySink_SetSegmentFlags(simple, D2D1_PATH_SEGMENT_NONE);
  ID2D1GeometrySink_AddLine(sink, edges[1]);
  ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_OPEN);
  paths_check(ID2D1GeometrySink_Close(sink));
  ID2D1GeometrySink_Release(sink);
  region_draw(t, red, (ID2D1Geometry *)flagged, 4);
  ID2D1PathGeometry_Release(flagged);
#endif
  region_read(surface, pixels);
  region_pixels(index++, pixels);
  /* At 42 units, the path is halfway down the second edge. Read the
   * midpoint of the Wine line from its occupied pixel boundaries. */
#ifdef _WIN32
  int first = 0, last = 4095;
  while (!pixels[4 * first + 3]) {
    first++;
  }
  while (!pixels[4 * last + 3]) {
    last--;
  }
  region_check(index++, (first % 64 + last % 64 + 1) / 2);
  region_check(index, (first / 64 + last / 64 + 1) / 2);
#else
  D2D1_POINT_2F at, tangent;
  paths_check(ID2D1Geometry_ComputePointAtLength(a, 42, NULL, .1f, &at, &tangent));
  if (at.x != (int)at.x || at.y != (int)at.y || tangent.x != 0 || tangent.y != 1) {
    abort();
  }
  region_check(index++, (unsigned)at.x);
  region_check(index, (unsigned)at.y);
#endif

  ID2D1PathGeometry_Release(path);
  ID2D1SolidColorBrush_Release(solid);
}
