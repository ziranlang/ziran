#include <stdio.h>
#include <raylib.h>
#define RAYGUI_IMPLEMENTATION
#include <raygui.h>

static RenderTexture2D screen;

static void mouse(int type, int a, int b) {
  AutomationEvent e = {0, type, {a, b, 0, 0}};
  PlayAutomationEvent(e);
}

static void frame(void) {
  BeginTextureMode(screen);
  ClearBackground(BLANK);
}

static void pixel(const char *name, int x, int y) {
  EndTextureMode();
  Image im = LoadImageFromTexture(screen.texture);
  Color c = GetImageColor(im, x, im.height - 1 - y);
  printf("%s %d %d %d %d\n", name, c.r, c.g, c.b, c.a);
  UnloadImage(im);
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  SetConfigFlags(FLAG_WINDOW_HIDDEN);
  InitWindow(48, 40, "controls");
  screen = LoadRenderTexture(48, 40);
  GuiLoadStyleDefault();
  printf("GuiLoadStyleDefault %d %d\n", GuiGetStyle(DEFAULT, TEXT_SIZE),
         GuiGetStyle(BUTTON, BORDER_WIDTH));
  GuiSetStyle(DEFAULT, BORDER_WIDTH, 2);
  printf("GuiSetStyle %d %d\n", GuiGetStyle(BUTTON, BORDER_WIDTH),
         GuiGetStyle(LABEL, BORDER_WIDTH));
  GuiSetStyle(BUTTON, BORDER_WIDTH, 3);
  printf("GuiGetStyle %d %d\n", GuiGetStyle(BUTTON, BORDER_WIDTH),
         GuiGetStyle(DEFAULT, BORDER_WIDTH));
  GuiDisable();
  printf("GuiDisable %d\n", GuiGetState());
  GuiEnable();
  printf("GuiEnable %d\n", GuiGetState());
  GuiSetState(STATE_FOCUSED);
  printf("GuiSetState %d\n", GuiGetState());
  GuiSetState(STATE_PRESSED);
  printf("GuiGetState %d\n", GuiGetState());
  GuiSetState(STATE_NORMAL);
  GuiLock();
  printf("GuiLock %d\n", GuiIsLocked());
  int locked = GuiIsLocked();
  GuiUnlock();
  printf("GuiUnlock %d\n", GuiIsLocked());
  printf("GuiIsLocked %d %d\n", locked, GuiIsLocked());
  printf("GuiIconText %s\n", GuiIconText(17, "open"));
  Image atlas = GenImageColor(6, 6, WHITE);
  Texture2D tex = LoadTextureFromImage(atlas);
  GlyphInfo glyphs[2] = {0};
  glyphs[0].value = 63;
  glyphs[1].value = 'A';
  glyphs[1].advanceX = 5;
  Rectangle rectangles[] = {{0, 0, 2, 4}, {0, 0, 4, 5}};
  Font font = {6, 2, 0, tex, rectangles, glyphs};
  GuiSetFont(font);
  Font read = GuiGetFont();
  printf("GuiSetFont %d %d\n", read.texture.id == tex.id, read.glyphCount);
  printf("GuiGetFont %d %d\n", read.baseSize, read.glyphs[1].advanceX);
  printf("GuiGetTextWidth %d %d\n", GuiGetTextWidth("AA"), GuiGetTextWidth("AA\nAAA"));
  Rectangle bounds = {4, 4, 32, 18};
  mouse(7, 12, 10);
  mouse(6, 0, 0);
  frame();
  int press = GuiButton(bounds, NULL);
  EndTextureMode();
  PollInputEvents();
  mouse(7, 12, 10);
  mouse(5, 0, 0);
  frame();
  int click = GuiButton(bounds, NULL);
  GuiLock();
  int blocked = GuiButton(bounds, NULL);
  GuiUnlock();
  printf("GuiButton %d %d %d\n", press, click, blocked);
  printf("GuiLabelButton %d\n", GuiLabelButton(bounds, "AA"));
  bool active = false;
  int toggled = GuiToggle(bounds, NULL, &active);
  printf("GuiToggle %d %d\n", toggled, active);
  bool checked = false;
  int changed = GuiCheckBox(bounds, NULL, &checked);
  printf("GuiCheckBox %d %d\n", changed, checked);
  EndTextureMode();
  PollInputEvents();
  mouse(7, 42, 30);
  frame();
  GuiSetAlpha(0.5f);
  GuiButton(bounds, NULL);
  pixel("GuiSetAlpha", 12, 12);
  GuiSetAlpha(1.0f);
  frame();
  GuiPanel(bounds, NULL);
  pixel("GuiPanel", 12, 12);
  frame();
  GuiStatusBar(bounds, NULL);
  pixel("GuiStatusBar", 10, 10);
  frame();
  GuiLine(bounds, NULL);
  pixel("GuiLine", 12, 13);
  frame();
  GuiGroupBox(bounds, NULL);
  pixel("GuiGroupBox", 4, 12);
  frame();
  GuiDummyRec(bounds, NULL);
  pixel("GuiDummyRec", 12, 12);
  frame();
  GuiLabel(bounds, "AA");
  pixel("GuiLabel", 8, 12);
  float progress = 0.55f;
  frame();
  GuiProgressBar(bounds, NULL, NULL, &progress, 0, 1);
  pixel("GuiProgressBar", 10, 12);
  mouse(7, 26, 11);
  mouse(6, 0, 0);
  float value = 0;
  frame();
  GuiSlider(bounds, NULL, NULL, &value, 0, 100);
  printf("GuiSlider %d\n", (int)(value * 100));
  mouse(5, 0, 0);
  GuiSlider(bounds, NULL, NULL, &value, 0, 100);
  mouse(6, 0, 0);
  value = 0;
  GuiSliderBar(bounds, NULL, NULL, &value, 0, 100);
  printf("GuiSliderBar %d\n", (int)(value * 100));
  mouse(5, 0, 0);
  GuiSliderBar(bounds, NULL, NULL, &value, 0, 100);
  Vector2 cell = {-1, -1};
  GuiGrid(bounds, NULL, 8, 2, &cell);
  printf("GuiGrid %d %d\n", (int)cell.x, (int)cell.y);
  {
    float v = 0.1f;
    mouse(6, 0, 0);
    int result = GuiColorBarAlpha(bounds, NULL, &v);
    printf("GuiColorBarAlpha %d %d\n", result, (int)(v * 10000));
    mouse(5, 0, 0);
    GuiColorBarAlpha(bounds, NULL, &v);
  }
  {
    float v = 30;
    mouse(6, 0, 0);
    int result = GuiColorBarHue(bounds, NULL, &v);
    printf("GuiColorBarHue %d %d\n", result, (int)(v * 100));
    mouse(5, 0, 0);
    GuiColorBarHue(bounds, NULL, &v);
  }
  {
    Vector3 v = {120, 0.1f, 0.2f};
    mouse(6, 0, 0);
    int result = GuiColorPanelHSV(bounds, NULL, &v);
    printf("GuiColorPanelHSV %d %d %d %d\n", result, (int)v.x, (int)(v.y * 1000),
           (int)(v.z * 1000));
    mouse(5, 0, 0);
    GuiColorPanelHSV(bounds, NULL, &v);
  }
  {
    Vector3 v = {240, 0.4f, 0.7f};
    mouse(6, 0, 0);
    int result = GuiColorPickerHSV(bounds, NULL, &v);
    printf("GuiColorPickerHSV %d %d %d %d\n", result, (int)v.x, (int)(v.y * 1000),
           (int)(v.z * 1000));
    mouse(5, 0, 0);
    GuiColorPickerHSV(bounds, NULL, &v);
  }
  {
    Color v = RED;
    mouse(6, 0, 0);
    int result = GuiColorPanel(bounds, NULL, &v);
    printf("GuiColorPanel %d %d %d %d %d\n", result, v.r, v.g, v.b, v.a);
    mouse(5, 0, 0);
    GuiColorPanel(bounds, NULL, &v);
  }
  {
    Color v = BLUE;
    mouse(6, 0, 0);
    int result = GuiColorPicker(bounds, NULL, &v);
    printf("GuiColorPicker %d %d %d %d %d\n", result, v.r, v.g, v.b, v.a);
    mouse(5, 0, 0);
    GuiColorPicker(bounds, NULL, &v);
  }
  EndTextureMode();
  unsigned int *icons = GuiGetIcons();
  unsigned int saved = icons[8];
  icons[8] = 1u << 5;
  printf("GuiGetIcons %u\n", GuiGetIcons()[8]);
  frame();
  GuiDrawIcon(1, 2, 2, 2, RED);
  pixel("GuiDrawIcon", 12, 2);
  icons[8] = saved;
  UnloadTexture(tex);
  UnloadImage(atlas);
  UnloadRenderTexture(screen);
  CloseWindow();
  return 0;
}
