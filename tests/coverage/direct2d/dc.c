#include <d2d1.h>
#include <dwrite.h>
#include <stdio.h>
#include <stdlib.h>

static void dc_ok(HRESULT hr) {
  if (FAILED(hr)) {
    printf("dc error %08x\n", (unsigned)hr);
    fflush(stdout);
    abort();
  }
}

static void dc_cases(void) {
  IDWriteFactory *dw = NULL;
  IDWriteGdiInterop *gdi = NULL;
  IDWriteBitmapRenderTarget *mem = NULL;
  dc_ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                            (IUnknown **)&dw));
  dc_ok(IDWriteFactory_GetGdiInterop(dw, &gdi));
  dc_ok(IDWriteGdiInterop_CreateBitmapRenderTarget(gdi, NULL, 24, 16, &mem));
  HDC dc = IDWriteBitmapRenderTarget_GetMemoryDC(mem);
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 24; x++) {
      SetPixel(dc, x, y, 0xff0000);
    }
  }
  ID2D1Factory *f = NULL;
  dc_ok(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL,
                          (void **)&f));
  D2D1_RENDER_TARGET_PROPERTIES props = {0};
  props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
  props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
  props.usage = D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE;
  ID2D1DCRenderTarget *rt = NULL;
  HRESULT hr = ID2D1Factory_CreateDCRenderTarget(f, &props, &rt);
  dc_ok(hr);
  printf("ID2D1Factory_CreateDCRenderTarget %d %d\n", (int)hr, rt != NULL);
  RECT region = {3, 4, 18, 12};
  dc_ok(ID2D1DCRenderTarget_BindDC(rt, dc, &region));
  ID2D1DCRenderTarget_BeginDraw(rt);
  D2D1_COLOR_F red = {1, 0, 0, 1};
  ID2D1DCRenderTarget_Clear(rt, &red);
  dc_ok(ID2D1DCRenderTarget_EndDraw(rt, NULL, NULL));
  unsigned hash = 0, count = 0;
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 24; x++) {
      COLORREF pixel = GetPixel(dc, x, y);
      count += pixel == 255;
      hash = hash * 31 + pixel;
    }
  }
  printf("ID2D1DCRenderTarget_BindDC %u %u\n", count, hash);
  fflush(stdout);
  ID2D1GdiInteropRenderTarget *interop = NULL;
  dc_ok(ID2D1RenderTarget_QueryInterface(
      ((ID2D1RenderTarget *)rt), &IID_ID2D1GdiInteropRenderTarget, (void **)&interop));
  ID2D1DCRenderTarget_BeginDraw(rt);
  ID2D1DCRenderTarget_Clear(rt, &red);
  HDC capture = NULL;
  dc_ok(ID2D1GdiInteropRenderTarget_GetDC(interop, D2D1_DC_INITIALIZE_MODE_COPY,
                                          &capture));
  printf("ID2D1GdiInteropRenderTarget_GetDC %u\n", (unsigned)GetPixel(capture, 1, 2));
  SetPixel(capture, 1, 2, 0xff00);
  dc_ok(ID2D1GdiInteropRenderTarget_ReleaseDC(interop, NULL));
  dc_ok(ID2D1DCRenderTarget_EndDraw(rt, NULL, NULL));
  printf("ID2D1GdiInteropRenderTarget_ReleaseDC %u %u\n", (unsigned)GetPixel(dc, 4, 6),
         (unsigned)GetPixel(dc, 5, 6));
  ID2D1GdiInteropRenderTarget_Release(interop);
  ID2D1DCRenderTarget_Release(rt);
  ID2D1Factory_Release(f);
  IDWriteBitmapRenderTarget_Release(mem);
  IDWriteGdiInterop_Release(gdi);
  IDWriteFactory_Release(dw);
}
#ifndef D2D_SUITE
int main(void) {
  dc_cases();
  return 0;
}
#endif
