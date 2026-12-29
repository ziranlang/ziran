/* A real HWND and D3D11 texture on Wine. The portable host consumes BGRA
 * frames and provides the mapped storage for a shared surface. */
#include <d2d1.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <d3d11.h>
#endif

static void present_ok(HRESULT hr) {
  if (FAILED(hr)) {
    printf("presentation error %08x\n", (unsigned)hr);
    fflush(stdout);
    abort();
  }
}

#ifndef _WIN32
typedef struct {
  UINT32 frames, width, height;
  BYTE last[4];
  BOOL hidden;
} Frame;

static HRESULT present_frame(void *context, const BYTE *pixels, UINT32 width,
                             UINT32 height, UINT32 stride,
                             D2D1_PRESENT_OPTIONS options) {
  Frame *f = (Frame *)context;
  if (!width || !height || stride < 4 * width || options != D2D1_PRESENT_OPTIONS_NONE) {
    return E_INVALIDARG;
  }
  f->frames++;
  f->width = width;
  f->height = height;
  memcpy(f->last, pixels + (height - 1) * stride + (width - 1) * 4, 4);
  return S_OK;
}

static D2D1_WINDOW_STATE window_state(void *context) {
  return ((Frame *)context)->hidden ? D2D1_WINDOW_STATE_OCCLUDED
                                    : D2D1_WINDOW_STATE_NONE;
}
#endif

static void window_cases(ID2D1Factory *f) {
#ifdef _WIN32
  HWND handle = CreateWindowExW(0, L"STATIC", L"D2D", WS_POPUP | WS_VISIBLE, 0, 0, 56,
                                42, NULL, NULL, GetModuleHandleW(NULL), NULL);
  if (!handle) {
    abort();
  }
#else
  Frame frame = {0};
  D2dWindow window = {&frame, window_state, present_frame};
  HWND handle = &window;
#endif
  D2D1_RENDER_TARGET_PROPERTIES props = {0};
  D2D1_HWND_RENDER_TARGET_PROPERTIES win = {
      handle, {37, 21}, D2D1_PRESENT_OPTIONS_NONE};
  ID2D1HwndRenderTarget *hwnd = NULL;
  HRESULT hr = ID2D1Factory_CreateHwndRenderTarget(f, &props, &win, &hwnd);
  present_ok(hr);
  ID2D1RenderTarget *t = (ID2D1RenderTarget *)hwnd;
  D2D1_SIZE_U size = ID2D1RenderTarget_GetPixelSize(t);
  D2D1_PIXEL_FORMAT fmt = ID2D1RenderTarget_GetPixelFormat(t);
  printf("ID2D1Factory_CreateHwndRenderTarget %d %u %u %d %d\n", (int)hr,
         (unsigned)size.width, (unsigned)size.height, fmt.format, fmt.alphaMode);
  int same = ID2D1HwndRenderTarget_GetHwnd(hwnd) == handle;
  D2D1_WINDOW_STATE state = ID2D1HwndRenderTarget_CheckWindowState(hwnd);
  D2D1_COLOR_F blue = {0, 0, 1, 1};
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, &blue);
  present_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  ID2D1RenderTarget_SetDpi(t, 192, 144);
  D2D1_SIZE_U next = {52, 33};
  hr = ID2D1HwndRenderTarget_Resize(hwnd, &next);
  present_ok(hr);
  size = ID2D1RenderTarget_GetPixelSize(t);
  D2D1_SIZE_F dips = ID2D1RenderTarget_GetSize(t);
  D2D1_COLOR_F red = {1, 0, 0, 1};
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, &red);
  present_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  printf("ID2D1HwndRenderTarget_Resize %d %u %u %.0f %.0f\n", (int)hr,
         (unsigned)size.width, (unsigned)size.height, dips.width, dips.height);
  printf("ID2D1HwndRenderTarget_GetHwnd %d %d\n", same,
         ID2D1HwndRenderTarget_GetHwnd(hwnd) == handle);
  printf("ID2D1HwndRenderTarget_CheckWindowState %d %d\n", state,
         ID2D1HwndRenderTarget_CheckWindowState(hwnd));
  fflush(stdout);
#ifndef _WIN32
  D2D1_SIZE_U invalid = {0xffffffffu, 42};
  if (SUCCEEDED(ID2D1HwndRenderTarget_Resize(hwnd, &invalid)) ||
      ID2D1RenderTarget_GetPixelSize(t).width != next.width) {
    abort();
  }
  frame.hidden = TRUE;
  if (ID2D1HwndRenderTarget_CheckWindowState(hwnd) != D2D1_WINDOW_STATE_OCCLUDED ||
      frame.frames != 2 || frame.width != next.width || frame.height != next.height ||
      frame.last[2] != 255 || frame.last[0] || frame.last[1] || frame.last[3] != 255) {
    abort();
  }
#endif
  ID2D1HwndRenderTarget_Release(hwnd);
#ifdef _WIN32
  DestroyWindow(handle);
#endif
}

static void surface_cases(ID2D1Factory *f) {
  IDXGISurface *surface = NULL;
#ifdef _WIN32
  ID3D11Device *device = NULL;
  ID3D11DeviceContext *context = NULL;
  present_ok(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL,
                               D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0,
                               D3D11_SDK_VERSION, &device, NULL, &context));
  D3D11_TEXTURE2D_DESC desc = {0};
  desc.Width = 19;
  desc.Height = 13;
  desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  ID3D11Texture2D *texture = NULL, *readback = NULL;
  present_ok(ID3D11Device_CreateTexture2D(device, &desc, NULL, &texture));
  present_ok(
      ID3D11Texture2D_QueryInterface(texture, &IID_IDXGISurface, (void **)&surface));
#else
  if (SUCCEEDED(d2d_create_surface(19, 13, 75, &surface)) || surface) {
    abort();
  }
  present_ok(d2d_create_surface(19, 13, 96, &surface));
#endif
  D2D1_RENDER_TARGET_PROPERTIES p = {0};
  p.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
  p.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
  p.dpiX = p.dpiY = 96;
  ID2D1RenderTarget *target = NULL;
  HRESULT hr = ID2D1Factory_CreateDxgiSurfaceRenderTarget(f, surface, &p, &target);
  present_ok(hr);
  D2D1_SIZE_U size = ID2D1RenderTarget_GetPixelSize(target);
  D2D1_COLOR_F blue = {0, 0, 1, 1}, red = {1, 0, 0, 1};
  ID2D1SolidColorBrush *brush = NULL;
  present_ok(ID2D1RenderTarget_CreateSolidColorBrush(target, &red, NULL, &brush));
  ID2D1RenderTarget_BeginDraw(target);
  ID2D1RenderTarget_Clear(target, &blue);
  D2D1_RECT_F box = {2, 4, 15, 12};
  ID2D1RenderTarget_FillRectangle(target, &box, (ID2D1Brush *)brush);
  present_ok(ID2D1RenderTarget_EndDraw(target, NULL, NULL));
  ID2D1SolidColorBrush_Release(brush);
  ID2D1RenderTarget_Release(target);
#ifdef _WIN32
  desc.Usage = D3D11_USAGE_STAGING;
  desc.BindFlags = 0;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  present_ok(ID3D11Device_CreateTexture2D(device, &desc, NULL, &readback));
  ID3D11DeviceContext_CopyResource(context, (ID3D11Resource *)readback,
                                   (ID3D11Resource *)texture);
  D3D11_MAPPED_SUBRESOURCE data;
  present_ok(ID3D11DeviceContext_Map(context, (ID3D11Resource *)readback, 0,
                                     D3D11_MAP_READ, 0, &data));
  BYTE *pixels = data.pData;
  UINT32 pitch = data.RowPitch;
#else
  BYTE *pixels = surface->pixels;
  UINT32 pitch = surface->stride;
  for (UINT32 y = 0; y < 13; y++) {
    for (UINT32 x = 19 * 4; x < pitch; x++) {
      if (pixels[y * pitch + x]) {
        abort();
      }
    }
  }
#endif
  unsigned hash = 0, count = 0;
  for (UINT32 y = 0; y < 13; y++) {
    for (UINT32 x = 0; x < 19; x++) {
      BYTE *pixel = pixels + pitch * y + x * 4;
      count += pixel[2] == 255;
      for (int k = 0; k < 4; k++) {
        hash = hash * 31 + pixel[k];
      }
    }
  }
  printf("ID2D1Factory_CreateDxgiSurfaceRenderTarget %d %u %u %u %u\n", (int)hr,
         (unsigned)size.width, (unsigned)size.height, count, hash);
  IDXGISurface_Release(surface);
#ifdef _WIN32
  ID3D11DeviceContext_Unmap(context, (ID3D11Resource *)readback, 0);
  ID3D11Texture2D_Release(readback);
  ID3D11Texture2D_Release(texture);
  ID3D11DeviceContext_Release(context);
  ID3D11Device_Release(device);
#endif
}

static void presentation_cases(void) {
  ID2D1Factory *f = NULL;
  present_ok(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory,
                               NULL, (void **)&f));
  window_cases(f);
  surface_cases(f);
  ID2D1Factory_Release(f);
}
#ifndef D2D_SUITE
int main(void) {
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  presentation_cases();
  CoUninitialize();
  return 0;
}
#endif
