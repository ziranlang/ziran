#define ZIRAN_RAYLIB_OFFSCREEN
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

static void controls(void) {
  Rectangle area = {0, 0, 44, 14};
  char *items[] = {"A", "AA"};
  int active = 1, scroll = 0, focus = -1;
  char text[32] = "12.5";
  float number = 0;
  PollInputEvents();
  mouse(7, 10, 10);
  GuiSetTooltip("A");
  GuiEnableTooltip();
  frame();
  GuiButton(area, NULL);
  pixel("GuiEnableTooltip", 4, 20);
  GuiSetTooltip("AAA");
  frame();
  GuiButton(area, NULL);
  pixel("GuiSetTooltip", 30, 20);
  GuiDisableTooltip();
  frame();
  GuiButton(area, NULL);
  pixel("GuiDisableTooltip", 4, 20);
  frame();
  mouse(6, 0, 0);
  int result = GuiDropdownBox(area, "A;AA", &active, false);
  printf("GuiDropdownBox %d %d\n", result, active);
  result = GuiComboBox((Rectangle){0, 0, 100, 22}, "A;AA", &active);
  printf("GuiComboBox %d %d\n", result, active);
  result = GuiTextBox(area, text, 32, false);
  printf("GuiTextBox %d %s\n", result, text);
  result = GuiValueBoxFloat(area, NULL, text, &number, false);
  printf("GuiValueBoxFloat %d %s %d\n", result, text, (int)(number * 100));
  int value = 20;
  result = GuiValueBox(area, NULL, &value, 0, 10, false);
  printf("GuiValueBox %d %d\n", result, value);
  active = 1;
  result = GuiListView((Rectangle){0, 0, 44, 80}, "A;AA", &scroll, &active);
  printf("GuiListView %d %d %d\n", result, scroll, active);
  active = 1;
  result = GuiListViewEx((Rectangle){0, 0, 44, 80}, items, 2, &scroll, &active, &focus);
  printf("GuiListViewEx %d %d %d %d\n", result, scroll, active, focus);
  PollInputEvents();
  mouse(7, 10, 10);
  mouse(5, 0, 0);
  active = 1;
  result = GuiToggleGroup((Rectangle){0, 0, 20, 20}, "A;AA", &active);
  printf("GuiToggleGroup %d %d\n", result, active);
  result = GuiToggleSlider(area, "A;AA", &active);
  printf("GuiToggleSlider %d %d\n", result, active);
  GuiSetStyle(TABBAR, TAB_ITEMS_WIDTH, 20);
  GuiSetStyle(TABBAR, TAB_CLOSE_BUTTON, 0);
  active = 1;
  result = GuiTabBar(area, "A;AA", &scroll, &active);
  printf("GuiTabBar %d %d\n", result, active);
  active = 1;
  result = GuiTabBarEx(area, items, 2, &scroll, &active, &focus);
  printf("GuiTabBarEx %d %d %d\n", result, active, focus);
  value = 5;
  result = GuiSpinner((Rectangle){0, 0, 90, 24}, NULL, &value, 0, 10, false);
  printf("GuiSpinner %d %d\n", result, value);
  mouse(7, 34, 10);
  printf("GuiWindowBox %d\n", GuiWindowBox((Rectangle){0, 0, 48, 48}, "A"));
  Rectangle dialog = {0, 0, 96, 100};
  mouse(7, 24, 72);
  active = -1;
  result = GuiMessageBox(dialog, "A", "AA", "A;AA", &active);
  printf("GuiMessageBox %d %d\n", result, active);
  active = -1;
  result = GuiTextInputBox(dialog, "A", NULL, text, 32, "A;AA", &active, NULL);
  printf("GuiTextInputBox %d %d %s\n", result, active, text);
  Rectangle view = {0};
  Vector2 offset = {-120, -100};
  result = GuiScrollPanel((Rectangle){0, 0, 80, 60}, NULL, (Rectangle){0, 0, 128, 96},
                          &offset, &view);
  printf("GuiScrollPanel %d %d %d %d %d\n", result, (int)offset.x, (int)offset.y,
         (int)view.width, (int)view.height);
  EndTextureMode();
}

static void resources(void) {
  unsigned char style[24] = {'r', 'G', 'S',    ' ', 88,           2, 0, 0, 1, 0,
                             0,   0,   BUTTON, 0,   BORDER_WIDTH, 0, 7};
  GuiLoadStyleFromMemory(style, sizeof(style));
  printf("GuiLoadStyleFromMemory %d\n", GuiGetStyle(BUTTON, BORDER_WIDTH));
  SaveFileText("colors.rgs", "# theme\np 2 12 0x00000005 BORDER_WIDTH\n");
  GuiLoadStyle("colors.rgs");
  printf("GuiLoadStyle %d\n", GuiGetStyle(BUTTON, BORDER_WIDTH));
  FileRemove("colors.rgs");
  unsigned char data[76] = {'r', 'G', 'I', ' ', 244, 1,   0,  0,
                            1,   0,   16,  0,   's', 'u', 'n'};
  data[44] = 128;
  char **names = GuiLoadIconsFromMemory(data, sizeof(data), true);
  printf("GuiLoadIconsFromMemory %s %u\n", names[0], GuiGetIcons()[0]);
  MemFree(names[0]);
  MemFree(names);
  data[44] = 9;
  SaveFileData("mono.rgi", data, sizeof(data));
  GuiLoadIcons("mono.rgi", false);
  printf("GuiLoadIcons %u\n", GuiGetIcons()[0]);
  FileRemove("mono.rgi");
}

#include "members.h"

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
  GuiSetIconScale(2);
  frame();
  GuiLabel((Rectangle){0, 0, 44, 36}, "#001#");
  pixel("GuiSetIconScale", 12, 2);
  GuiSetIconScale(1);
  icons[8] = saved;
  controls();
  gui_members();
  resources();
  UnloadTexture(tex);
  UnloadImage(atlas);
  UnloadRenderTexture(screen);
  CloseWindow();
  return 0;
}
