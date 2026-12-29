#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

/* One line per inventory feature: the feature name, then its observation.
 * Numbers are scaled to thousandths; drawings print "ink" statistics. */

enum { EDGE = 64 };

static ID2D1Factory *factory;
static IWICBitmap *bitmap;
static ID2D1RenderTarget *target;
static ID2D1SolidColorBrush *brush;

static long k(double v) {
  return (long)floor(v * 1000 + 0.5);
}

static void hr(const char *name, HRESULT result) {
  printf("%s %08lx\n", name, (unsigned long)(uint32_t)result);
}

static void matrix(const char *name, const D2D1_MATRIX_3X2_F *m) {
  printf("%s %ld %ld %ld %ld %ld %ld\n", name, k(m->_11), k(m->_12), k(m->_21),
         k(m->_22), k(m->_31), k(m->_32));
}

static void rect(const char *name, HRESULT result, const D2D1_RECT_F *r) {
  printf("%s %08lx %ld %ld %ld %ld\n", name, (unsigned long)(uint32_t)result,
         k(r->left), k(r->top), k(r->right), k(r->bottom));
}

static void wide(WCHAR *out, const char *s) {
  while ((*out++ = (WCHAR)(unsigned char)*s++)) {
  }
}

static void narrow(char *out, const WCHAR *s) {
  while ((*out++ = (char)*s++)) {
  }
}

/* Pixels that differ from the white background by more than 32 levels:
 * count, bounds, centroid in tenths and mean colour. */
static void ink(const char *name) {
  static BYTE pixels[EDGE * EDGE * 4];
  HRESULT copied = IWICBitmap_CopyPixels(bitmap, NULL, EDGE * 4, sizeof pixels, pixels);
  long count = 0, sx = 0, sy = 0, r = 0, g = 0, b = 0;
  int x0 = EDGE, y0 = EDGE, x1 = 0, y1 = 0;
  for (int y = 0; SUCCEEDED(copied) && y < EDGE; y++) {
    for (int x = 0; x < EDGE; x++) {
      const BYTE *p = pixels + 4 * (y * EDGE + x);
      int d = 255 - p[0];
      d = 255 - p[1] > d ? 255 - p[1] : d;
      d = 255 - p[2] > d ? 255 - p[2] : d;
      if (d <= 32) {
        continue;
      }
      count++;
      sx += x;
      sy += y;
      b += p[0];
      g += p[1];
      r += p[2];
      x0 = x < x0 ? x : x0;
      y0 = y < y0 ? y : y0;
      x1 = x + 1 > x1 ? x + 1 : x1;
      y1 = y + 1 > y1 ? y + 1 : y1;
    }
  }
  if (!count) {
    printf("%s ink 0 0 0 0 0 0 0 0 0 0\n", name);
    return;
  }
  printf("%s ink %ld %d %d %d %d %ld %ld %ld %ld %ld\n", name, count, x0, y0, x1, y1,
         (sx * 10 + count / 2) / count, (sy * 10 + count / 2) / count,
         (r + count / 2) / count, (g + count / 2) / count, (b + count / 2) / count);
}

static const D2D1_COLOR_F white = {1, 1, 1, 1};

static void begin(void) {
  D2D1_MATRIX_3X2_F identity = {1, 0, 0, 1, 0, 0};
  ID2D1RenderTarget_BeginDraw(target);
  ID2D1RenderTarget_SetTransform(target, &identity);
  ID2D1RenderTarget_SetAntialiasMode(target, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  ID2D1RenderTarget_Clear(target, &white);
}

static void end(const char *name) {
  HRESULT result = ID2D1RenderTarget_EndDraw(target, NULL, NULL);
  if (FAILED(result)) {
    hr(name, result);
    return;
  }
  ink(name);
}

static void matrices(void) {
  D2D1_MATRIX_3X2_F m;
  D2D1_POINT_2F center = {10, 20};
  D2D1MakeRotateMatrix(30, center, &m);
  matrix("D2D1MakeRotateMatrix", &m);
  D2D1MakeSkewMatrix(10, 20, center, &m);
  matrix("D2D1MakeSkewMatrix", &m);
  D2D1_MATRIX_3X2_F singular = {1, 2, 2, 4, 0, 0};
  printf("D2D1IsMatrixInvertible %d %d\n", D2D1IsMatrixInvertible(&m) ? 1 : 0,
         D2D1IsMatrixInvertible(&singular) ? 1 : 0);
  D2D1_MATRIX_3X2_F scale = {2, 0, 0, 4, 10, 20};
  int inverted = D2D1InvertMatrix(&scale) ? 1 : 0;
  printf("D2D1InvertMatrix %d %d %ld %ld %ld %ld %ld %ld\n", inverted,
         D2D1InvertMatrix(&singular) ? 1 : 0, k(scale._11), k(scale._12), k(scale._21),
         k(scale._22), k(scale._31), k(scale._32));
}

static void geometries(void) {
  D2D1_RECT_F box = {10, 20, 50, 40}, out;
  D2D1_ROUNDED_RECT rounded = {{0, 0, 40, 20}, 4, 4}, rounded_out;
  D2D1_ELLIPSE ellipse = {{30, 30}, 20, 10}, ellipse_out;
  ID2D1RectangleGeometry *r = NULL;
  ID2D1RoundedRectangleGeometry *rr = NULL;
  ID2D1EllipseGeometry *e = NULL;
  HRESULT made = ID2D1Factory_CreateRectangleGeometry(factory, &box, &r);
  ID2D1RectangleGeometry_GetRect(r, &out);
  rect("ID2D1Factory_CreateRectangleGeometry", made, &box);
  rect("ID2D1RectangleGeometry_GetRect", S_OK, &out);
  made = ID2D1Factory_CreateRoundedRectangleGeometry(factory, &rounded, &rr);
  ID2D1RoundedRectangleGeometry_GetRoundedRect(rr, &rounded_out);
  hr("ID2D1Factory_CreateRoundedRectangleGeometry", made);
  printf("ID2D1RoundedRectangleGeometry_GetRoundedRect %ld %ld %ld %ld %ld %ld\n",
         k(rounded_out.rect.left), k(rounded_out.rect.top), k(rounded_out.rect.right),
         k(rounded_out.rect.bottom), k(rounded_out.radiusX), k(rounded_out.radiusY));
  made = ID2D1Factory_CreateEllipseGeometry(factory, &ellipse, &e);
  ID2D1EllipseGeometry_GetEllipse(e, &ellipse_out);
  hr("ID2D1Factory_CreateEllipseGeometry", made);
  printf("ID2D1EllipseGeometry_GetEllipse %ld %ld %ld %ld\n", k(ellipse_out.point.x),
         k(ellipse_out.point.y), k(ellipse_out.radiusX), k(ellipse_out.radiusY));

  ID2D1Geometry *gr = (ID2D1Geometry *)r, *grr = (ID2D1Geometry *)rr;
  ID2D1Geometry *ge = (ID2D1Geometry *)e;
  D2D1_MATRIX_3X2_F turn;
  D2D1_POINT_2F middle = {30, 30};
  D2D1MakeRotateMatrix(90, middle, &turn);
  D2D1_RECT_F a, b;
  HRESULT ha = ID2D1Geometry_GetBounds(gr, NULL, &a);
  HRESULT hb = ID2D1Geometry_GetBounds(ge, &turn, &b);
  printf("ID2D1Geometry_GetBounds %08lx %ld %ld %ld %ld %08lx %ld %ld %ld %ld\n",
         (unsigned long)(uint32_t)ha, k(a.left), k(a.top), k(a.right), k(a.bottom),
         (unsigned long)(uint32_t)hb, k(b.left), k(b.top), k(b.right), k(b.bottom));

  BOOL in[6] = {0};
  D2D1_POINT_2F inside = {30, 30}, outside = {60, 30}, corner = {1, 1}, edge = {48, 38};
  ID2D1Geometry_FillContainsPoint(gr, inside, NULL, D2D1_DEFAULT_FLATTENING_TOLERANCE,
                                  &in[0]);
  ID2D1Geometry_FillContainsPoint(gr, outside, NULL, D2D1_DEFAULT_FLATTENING_TOLERANCE,
                                  &in[1]);
  ID2D1Geometry_FillContainsPoint(ge, inside, NULL, D2D1_DEFAULT_FLATTENING_TOLERANCE,
                                  &in[2]);
  ID2D1Geometry_FillContainsPoint(ge, edge, NULL, D2D1_DEFAULT_FLATTENING_TOLERANCE,
                                  &in[3]);
  ID2D1Geometry_FillContainsPoint(grr, corner, NULL, D2D1_DEFAULT_FLATTENING_TOLERANCE,
                                  &in[4]);
  ID2D1Geometry_FillContainsPoint(grr, inside, &turn, D2D1_DEFAULT_FLATTENING_TOLERANCE,
                                  &in[5]);
  printf("ID2D1Geometry_FillContainsPoint %d %d %d %d %d %d\n", !!in[0], !!in[1],
         !!in[2], !!in[3], !!in[4], !!in[5]);

  D2D1_POINT_2F on = {10, 30}, close = {11, 30}, away = {14, 30};
  ID2D1Geometry_StrokeContainsPoint(gr, on, 4, NULL, NULL,
                                    D2D1_DEFAULT_FLATTENING_TOLERANCE, &in[0]);
  ID2D1Geometry_StrokeContainsPoint(gr, close, 4, NULL, NULL,
                                    D2D1_DEFAULT_FLATTENING_TOLERANCE, &in[1]);
  ID2D1Geometry_StrokeContainsPoint(gr, away, 4, NULL, NULL,
                                    D2D1_DEFAULT_FLATTENING_TOLERANCE, &in[2]);
  ID2D1Geometry_StrokeContainsPoint(ge, inside, 4, NULL, NULL,
                                    D2D1_DEFAULT_FLATTENING_TOLERANCE, &in[3]);
  printf("ID2D1Geometry_StrokeContainsPoint %d %d %d %d\n", !!in[0], !!in[1], !!in[2],
         !!in[3]);

  FLOAT area[3] = {0}, length[2] = {0};
  D2D1_MATRIX_3X2_F twice = {2, 0, 0, 1, 5, 5};
  ID2D1Geometry_ComputeArea(gr, &twice, 0.01f, &area[0]);
  ID2D1Geometry_ComputeArea(grr, NULL, 0.01f, &area[1]);
  ID2D1Geometry_ComputeArea(ge, NULL, 0.01f, &area[2]);
  printf("ID2D1Geometry_ComputeArea %ld %ld %ld\n", (long)floor(area[0] + 0.5),
         (long)floor(area[1] + 0.5), (long)floor(area[2] + 0.5));
  ID2D1Geometry_ComputeLength(gr, NULL, 0.01f, &length[0]);
  ID2D1Geometry_ComputeLength(ge, NULL, 0.01f, &length[1]);
  printf("ID2D1Geometry_ComputeLength %ld %ld\n", (long)floor(length[0] + 0.5),
         (long)floor(length[1] + 0.5));

  ID2D1Factory *owner = NULL;
  ID2D1Resource_GetFactory((ID2D1Resource *)r, &owner);
  printf("ID2D1Resource_GetFactory %d\n", owner == factory);
  ID2D1Factory_Release(owner);

  begin();
  ID2D1RenderTarget_FillGeometry(target, ge, (ID2D1Brush *)brush, NULL);
  end("ID2D1RenderTarget_FillGeometry");
  begin();
  ID2D1RenderTarget_DrawGeometry(target, grr, (ID2D1Brush *)brush, 3, NULL);
  end("ID2D1RenderTarget_DrawGeometry");

  ID2D1RectangleGeometry_Release(r);
  ID2D1RoundedRectangleGeometry_Release(rr);
  ID2D1EllipseGeometry_Release(e);
}

static void state(void) {
  D2D1_PIXEL_FORMAT format = ID2D1RenderTarget_GetPixelFormat(target);
  printf("ID2D1RenderTarget_GetPixelFormat %d %d\n", (int)format.format,
         (int)format.alphaMode);
  D2D1_SIZE_F size = ID2D1RenderTarget_GetSize(target);
  printf("ID2D1RenderTarget_GetSize %ld %ld\n", k(size.width), k(size.height));
  D2D1_SIZE_U pixels = ID2D1RenderTarget_GetPixelSize(target);
  printf("ID2D1RenderTarget_GetPixelSize %u %u\n", (unsigned)pixels.width,
         (unsigned)pixels.height);
  FLOAT dx = 0, dy = 0;
  ID2D1RenderTarget_GetDpi(target, &dx, &dy);
  ID2D1RenderTarget_SetDpi(target, 192, 144);
  size = ID2D1RenderTarget_GetSize(target);
  FLOAT sx = 0, sy = 0;
  ID2D1RenderTarget_GetDpi(target, &sx, &sy);
  printf("ID2D1RenderTarget_GetDpi %ld %ld %ld %ld\n", k(dx), k(dy), k(sx), k(sy));
  printf("ID2D1RenderTarget_SetDpi %ld %ld\n", k(size.width), k(size.height));
  ID2D1RenderTarget_SetDpi(target, 96, 96);

  int aa = ID2D1RenderTarget_GetAntialiasMode(target);
  ID2D1RenderTarget_SetAntialiasMode(target, D2D1_ANTIALIAS_MODE_ALIASED);
  printf("ID2D1RenderTarget_GetAntialiasMode %d %d\n", aa,
         (int)ID2D1RenderTarget_GetAntialiasMode(target));
  int text = ID2D1RenderTarget_GetTextAntialiasMode(target);
  ID2D1RenderTarget_SetTextAntialiasMode(target, D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  int text_after = ID2D1RenderTarget_GetTextAntialiasMode(target);
  ID2D1RenderTarget_SetTextAntialiasMode(target, D2D1_TEXT_ANTIALIAS_MODE_ALIASED);
  printf("ID2D1RenderTarget_GetTextAntialiasMode %d %d\n", text, text_after);
  printf("ID2D1RenderTarget_SetTextAntialiasMode %d\n",
         (int)ID2D1RenderTarget_GetTextAntialiasMode(target));
  D2D1_TAG t1 = 1, t2 = 1;
  ID2D1RenderTarget_GetTags(target, &t1, &t2);
  D2D1_TAG s1 = 0, s2 = 0;
  ID2D1RenderTarget_SetTags(target, 7, 9);
  ID2D1RenderTarget_GetTags(target, &s1, &s2);
  printf("ID2D1RenderTarget_GetTags %u %u\n", (unsigned)t1, (unsigned)t2);
  printf("ID2D1RenderTarget_SetTags %u %u\n", (unsigned)s1, (unsigned)s2);
  ID2D1RenderTarget_SetTags(target, 0, 0);

  D2D1_MATRIX_3X2_F m, got;
  D2D1_POINT_2F origin = {4, 8};
  D2D1MakeRotateMatrix(45, origin, &m);
  ID2D1RenderTarget_GetTransform(target, &got);
  ID2D1RenderTarget_SetTransform(target, &m);
  ID2D1RenderTarget_GetTransform(target, &m);
  printf("ID2D1RenderTarget_GetTransform %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld "
         "%ld\n",
         k(got._11), k(got._12), k(got._21), k(got._22), k(got._31), k(got._32),
         k(m._11), k(m._12), k(m._21), k(m._22), k(m._31), k(m._32));

  HRESULT stray = ID2D1RenderTarget_EndDraw(target, NULL, NULL);
  ID2D1RenderTarget_BeginDraw(target);
  HRESULT ended = ID2D1RenderTarget_EndDraw(target, NULL, NULL);
  printf("ID2D1RenderTarget_EndDraw %08lx %08lx\n", (unsigned long)(uint32_t)stray,
         (unsigned long)(uint32_t)ended);
}

static void brushes(void) {
  D2D1_COLOR_F red = {1, 0, 0, 1}, teal = {0, 0.5f, 0.5f, 0.75f};
  HRESULT made = ID2D1RenderTarget_CreateSolidColorBrush(target, &red, NULL, &brush);
  hr("ID2D1RenderTarget_CreateSolidColorBrush", made);
  ID2D1Brush *b = (ID2D1Brush *)brush;
  D2D1_COLOR_F c = ID2D1SolidColorBrush_GetColor(brush);
  printf("ID2D1SolidColorBrush_GetColor %ld %ld %ld %ld\n", k(c.r), k(c.g), k(c.b),
         k(c.a));
  ID2D1SolidColorBrush_SetColor(brush, &teal);
  c = ID2D1SolidColorBrush_GetColor(brush);
  printf("ID2D1SolidColorBrush_SetColor %ld %ld %ld %ld\n", k(c.r), k(c.g), k(c.b),
         k(c.a));
  ID2D1SolidColorBrush_SetColor(brush, &red);
  printf("ID2D1Brush_GetOpacity %ld\n", k(ID2D1Brush_GetOpacity(b)));
  D2D1_MATRIX_3X2_F m, scale = {2, 0, 0, 3, 1, 1};
  ID2D1Brush_GetTransform(b, &m);
  matrix("ID2D1Brush_GetTransform", &m);
  ID2D1Brush_SetTransform(b, &scale);
  ID2D1Brush_GetTransform(b, &m);
  matrix("ID2D1Brush_SetTransform", &m);

  D2D1_RECT_F half = {8, 8, 40, 40};
  ID2D1Brush_SetOpacity(b, 0.5f);
  begin();
  ID2D1RenderTarget_FillRectangle(target, &half, b);
  end("ID2D1Brush_SetOpacity");
  ID2D1Brush_SetOpacity(b, 1.0f);
}

static void drawing(void) {
  ID2D1Brush *b = (ID2D1Brush *)brush;
  D2D1_COLOR_F sky = {0.2f, 0.4f, 0.6f, 1};
  ID2D1RenderTarget_BeginDraw(target);
  ID2D1RenderTarget_Clear(target, &sky);
  ID2D1RenderTarget_EndDraw(target, NULL, NULL);
  BYTE pixel[4];
  WICRect one = {5, 7, 1, 1};
  IWICBitmap_CopyPixels(bitmap, &one, 4, 4, pixel);
  printf("ID2D1RenderTarget_Clear %d %d %d %d\n", pixel[0], pixel[1], pixel[2],
         pixel[3]);
  printf("ID2D1RenderTarget_BeginDraw %d\n", pixel[3]);

  D2D1_RECT_F r = {8, 8, 40, 24};
  begin();
  ID2D1RenderTarget_FillRectangle(target, &r, b);
  end("ID2D1RenderTarget_FillRectangle");
  D2D1_RECT_F frame = {10, 10, 50, 40};
  begin();
  ID2D1RenderTarget_DrawRectangle(target, &frame, b, 3, NULL);
  end("ID2D1RenderTarget_DrawRectangle");
  D2D1_ROUNDED_RECT rr = {{8, 8, 56, 40}, 8, 8};
  begin();
  ID2D1RenderTarget_FillRoundedRectangle(target, &rr, b);
  end("ID2D1RenderTarget_FillRoundedRectangle");
  begin();
  ID2D1RenderTarget_DrawRoundedRectangle(target, &rr, b, 2, NULL);
  end("ID2D1RenderTarget_DrawRoundedRectangle");
  D2D1_ELLIPSE e = {{32, 32}, 20, 12};
  begin();
  ID2D1RenderTarget_FillEllipse(target, &e, b);
  end("ID2D1RenderTarget_FillEllipse");
  begin();
  ID2D1RenderTarget_DrawEllipse(target, &e, b, 3, NULL);
  end("ID2D1RenderTarget_DrawEllipse");
  D2D1_POINT_2F p0 = {8, 8}, p1 = {56, 50};
  begin();
  ID2D1RenderTarget_DrawLine(target, p0, p1, b, 4, NULL);
  end("ID2D1RenderTarget_DrawLine");

  D2D1_MATRIX_3X2_F turn;
  D2D1_POINT_2F pivot = {16, 16};
  D2D1MakeRotateMatrix(30, pivot, &turn);
  D2D1_RECT_F bar = {16, 16, 48, 28};
  begin();
  ID2D1RenderTarget_SetTransform(target, &turn);
  ID2D1RenderTarget_FillRectangle(target, &bar, b);
  end("ID2D1RenderTarget_SetTransform");

  D2D1_RECT_F window = {16.5f, 16, 40, 40.5f}, small = {0, 0, 6, 6};
  D2D1_ELLIPSE big = {{32, 32}, 30, 30};
  begin();
  ID2D1RenderTarget_PushAxisAlignedClip(target, &window,
                                        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  ID2D1RenderTarget_FillEllipse(target, &big, b);
  ID2D1RenderTarget_PopAxisAlignedClip(target);
  end("ID2D1RenderTarget_PushAxisAlignedClip");
  begin();
  ID2D1RenderTarget_PushAxisAlignedClip(target, &window, D2D1_ANTIALIAS_MODE_ALIASED);
  ID2D1RenderTarget_FillEllipse(target, &big, b);
  ID2D1RenderTarget_PopAxisAlignedClip(target);
  ID2D1RenderTarget_FillRectangle(target, &small, b);
  end("ID2D1RenderTarget_PopAxisAlignedClip");

  begin();
  ID2D1RenderTarget_SetAntialiasMode(target, D2D1_ANTIALIAS_MODE_ALIASED);
  ID2D1RenderTarget_FillEllipse(target, &e, b);
  end("ID2D1RenderTarget_SetAntialiasMode");
}

static void text(void) {
  IDWriteFactory *dw = NULL;
  HRESULT made = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &IID_IDWriteFactory,
                                     (IUnknown **)&dw);
  hr("DWriteCreateFactory", made);
  WCHAR family[32], locale[16], name[32];
  char ascii[32];
  wide(family, "Segoe UI");
  wide(locale, "en-us");
  IDWriteTextFormat *f = NULL, *bad = NULL;
  HRESULT ok = IDWriteFactory_CreateTextFormat(
      dw, family, NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_ITALIC,
      DWRITE_FONT_STRETCH_NORMAL, 13.5f, locale, &f);
  HRESULT zero = IDWriteFactory_CreateTextFormat(
      dw, family, NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
      DWRITE_FONT_STRETCH_NORMAL, 0, locale, &bad);
  printf("IDWriteFactory_CreateTextFormat %08lx %08lx\n", (unsigned long)(uint32_t)ok,
         (unsigned long)(uint32_t)zero);
  printf("IDWriteTextFormat_GetFontSize %ld\n", k(IDWriteTextFormat_GetFontSize(f)));
  printf("IDWriteTextFormat_GetFontWeight %d\n",
         (int)IDWriteTextFormat_GetFontWeight(f));
  printf("IDWriteTextFormat_GetFontStyle %d\n", (int)IDWriteTextFormat_GetFontStyle(f));
  printf("IDWriteTextFormat_GetFontStretch %d\n",
         (int)IDWriteTextFormat_GetFontStretch(f));
  printf("IDWriteTextFormat_GetFontFamilyNameLength %u\n",
         (unsigned)IDWriteTextFormat_GetFontFamilyNameLength(f));
  HRESULT got = IDWriteTextFormat_GetFontFamilyName(f, name, 32);
  narrow(ascii, name);
  HRESULT tight = IDWriteTextFormat_GetFontFamilyName(f, name, 8);
  printf("IDWriteTextFormat_GetFontFamilyName %08lx %08lx %s\n",
         (unsigned long)(uint32_t)got, (unsigned long)(uint32_t)tight, ascii);
  printf("IDWriteTextFormat_GetLocaleNameLength %u\n",
         (unsigned)IDWriteTextFormat_GetLocaleNameLength(f));
  got = IDWriteTextFormat_GetLocaleName(f, name, 16);
  narrow(ascii, name);
  printf("IDWriteTextFormat_GetLocaleName %08lx %s\n", (unsigned long)(uint32_t)got,
         ascii);

  int before = IDWriteTextFormat_GetTextAlignment(f);
  HRESULT set = IDWriteTextFormat_SetTextAlignment(f, DWRITE_TEXT_ALIGNMENT_CENTER);
  printf("IDWriteTextFormat_SetTextAlignment %08lx %d\n", (unsigned long)(uint32_t)set,
         (int)IDWriteTextFormat_GetTextAlignment(f));
  printf("IDWriteTextFormat_GetTextAlignment %d\n", before);
  before = IDWriteTextFormat_GetParagraphAlignment(f);
  set = IDWriteTextFormat_SetParagraphAlignment(f, DWRITE_PARAGRAPH_ALIGNMENT_FAR);
  printf("IDWriteTextFormat_SetParagraphAlignment %08lx %d\n",
         (unsigned long)(uint32_t)set, (int)IDWriteTextFormat_GetParagraphAlignment(f));
  printf("IDWriteTextFormat_GetParagraphAlignment %d\n", before);
  before = IDWriteTextFormat_GetWordWrapping(f);
  set = IDWriteTextFormat_SetWordWrapping(f, DWRITE_WORD_WRAPPING_NO_WRAP);
  printf("IDWriteTextFormat_SetWordWrapping %08lx %d\n", (unsigned long)(uint32_t)set,
         (int)IDWriteTextFormat_GetWordWrapping(f));
  printf("IDWriteTextFormat_GetWordWrapping %d\n", before);
  before = IDWriteTextFormat_GetReadingDirection(f);
  set =
      IDWriteTextFormat_SetReadingDirection(f, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
  printf("IDWriteTextFormat_SetReadingDirection %08lx %d\n",
         (unsigned long)(uint32_t)set, (int)IDWriteTextFormat_GetReadingDirection(f));
  printf("IDWriteTextFormat_GetReadingDirection %d\n", before);
  before = IDWriteTextFormat_GetFlowDirection(f);
  set = IDWriteTextFormat_SetFlowDirection(f, DWRITE_FLOW_DIRECTION_TOP_TO_BOTTOM);
  printf("IDWriteTextFormat_SetFlowDirection %08lx %d\n", (unsigned long)(uint32_t)set,
         (int)IDWriteTextFormat_GetFlowDirection(f));
  printf("IDWriteTextFormat_GetFlowDirection %d\n", before);
  long tab = k(IDWriteTextFormat_GetIncrementalTabStop(f));
  set = IDWriteTextFormat_SetIncrementalTabStop(f, 20);
  printf("IDWriteTextFormat_SetIncrementalTabStop %08lx %ld\n",
         (unsigned long)(uint32_t)set, k(IDWriteTextFormat_GetIncrementalTabStop(f)));
  printf("IDWriteTextFormat_GetIncrementalTabStop %ld\n", tab);
  DWRITE_LINE_SPACING_METHOD method;
  FLOAT spacing = -1, baseline = -1;
  IDWriteTextFormat_GetLineSpacing(f, &method, &spacing, &baseline);
  printf("IDWriteTextFormat_GetLineSpacing %d %ld %ld\n", (int)method, k(spacing),
         k(baseline));
  set = IDWriteTextFormat_SetLineSpacing(f, DWRITE_LINE_SPACING_METHOD_UNIFORM, 20, 16);
  IDWriteTextFormat_GetLineSpacing(f, &method, &spacing, &baseline);
  printf("IDWriteTextFormat_SetLineSpacing %08lx %d %ld %ld\n",
         (unsigned long)(uint32_t)set, (int)method, k(spacing), k(baseline));
  IDWriteTextFormat_Release(f);
  IDWriteFactory_Release(dw);
}

#ifndef D2D_WINDOWS_RECORD
#define D2D_SUITE
#ifndef _WIN32
#define D2D_CHECK_TRANSFER
#endif
#include "state.c"
#include "bitmap.c"
#include "format.c"
#include "fonts.c"
#include "collection.c"
#include "layout.c"
#include "paths.c"
#include "strokes.c"
#include "renderer.c"
#include "analysis.c"
#include "glyphs.c"
#include "drawtext.c"
#include "gdi.c"
#include "dc.c"
#include "installed.c"
#include "presentation.c"
#include "declarations.c"
#endif

int main(void) {
  HRESULT made = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory,
                                   NULL, (void **)&factory);
  hr("D2D1CreateFactory", made);
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  IWICImagingFactory *wic = NULL;
  CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                   &IID_IWICImagingFactory, (void **)&wic);
  IWICImagingFactory_CreateBitmap(wic, EDGE, EDGE, &GUID_WICPixelFormat32bppPBGRA,
                                  WICBitmapCacheOnLoad, &bitmap);
  D2D1_RENDER_TARGET_PROPERTIES properties = {
      D2D1_RENDER_TARGET_TYPE_DEFAULT,
      {DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_UNKNOWN},
      0,
      0,
      D2D1_RENDER_TARGET_USAGE_NONE,
      D2D1_FEATURE_LEVEL_DEFAULT};
  made =
      ID2D1Factory_CreateWicBitmapRenderTarget(factory, bitmap, &properties, &target);
  hr("ID2D1Factory_CreateWicBitmapRenderTarget", made);
  matrices();
  brushes();
  geometries();
  state();
  drawing();
  text();
#ifndef D2D_WINDOWS_RECORD
  drawing_state(factory, target);
  bitmap_cases(target, bitmap);
  format_cases();
  fonts_cases();
  collection_cases();
  layout_cases();
  paths_cases();
  strokes_cases();
  renderer_cases();
  analysis_cases();
  glyphs_cases();
  drawtext_cases();
  gdi_cases();
  dc_cases();
  installed_cases();
  presentation_cases();
  declarations();
#endif
  ID2D1SolidColorBrush_Release(brush);
  ID2D1RenderTarget_Release(target);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(factory);
  CoUninitialize();
  return 0;
}
