// Each expression is compiled by both C implementations. Keep the name distinct
// from the observation so a missing comparison cannot earn declaration credit.
#define HEADER(name, expression) printf("header/%s %d\n", #name, (int)(expression))

static int pixel_sizes(PixelFormat format) {
  int sizes[][2] = {{1, 1}, {1, 2}, {2, 2},  {3, 3}, {2, 4},   {4, 2},  {3, 4},
                    {4, 4}, {5, 5}, {7, 11}, {8, 8}, {16, 16}, {32, 32}};
  int digest = format;
  for (int i = 0; i < 13; i++) {
    int bytes = GetPixelDataSize(sizes[i][0], sizes[i][1], format);
    digest = (digest * 31 + bytes) % 10000019;
  }
  return digest;
}

static int key_event(KeyboardKey key) {
  event(2, key, 0, 0);
  int down = IsKeyDown(key);
  int queued = GetKeyPressed();
  event(1, key, 0, 0);
  return queued * 4 + down * 2 + IsKeyUp(key);
}

static int mouse_event(MouseButton button) {
  event(6, button, 0, 0);
  int down = IsMouseButtonDown(button);
  event(5, button, 0, 0);
  return button * 4 + down * 2 + IsMouseButtonUp(button);
}

static int pad_event(GamepadButton button) {
  event(12, 0, button, 0);
  int down = IsGamepadButtonDown(0, button);
  event(11, 0, button, 0);
  return button * 4 + down * 2 + IsGamepadButtonUp(0, button);
}

static int axis_event(GamepadAxis axis) {
  event(13, 0, axis, 16384);
  int moved = scaled(GetGamepadAxisMovement(0, axis));
  event(13, 0, axis, 0);
  return axis * 10000 + moved;
}

static int gesture_event(Gesture gesture) {
  SetGesturesEnabled(gesture);
  event(17, gesture, 0, 0);
  return GetGestureDetected() * 2 + IsGestureDetected(gesture);
}

static int trace_level(TraceLogLevel level) {
  SetTraceLogLevel(level);
  logged = 0;
  for (int i = LOG_TRACE; i <= LOG_ERROR; i++) {
    TraceLog(i, "message %d", 17);
  }
  return level * 100 + logged;
}

static int map_slot(Material *material, MaterialMapIndex slot, Texture2D texture) {
  Texture2D previous = material->maps[slot].texture;
  SetMaterialTexture(material, slot, texture);
  int result = -1;
  for (int i = MATERIAL_MAP_ALBEDO; i <= MATERIAL_MAP_BRDF; i++) {
    if (material->maps[i].texture.id == texture.id) {
      result = i;
    }
  }
  SetMaterialTexture(material, slot, previous);
  return result;
}

static void header_inputs(void) {
  PollInputEvents();
  event(9, 0, 0, 0);
  SetTraceLogCallback(capture_log);
  HEADER(TraceLogLevel, trace_level((TraceLogLevel)LOG_ALL));
  HEADER(LOG_ALL, trace_level(LOG_ALL));
  HEADER(LOG_TRACE, trace_level(LOG_TRACE));
  HEADER(LOG_DEBUG, trace_level(LOG_DEBUG));
  HEADER(LOG_INFO, trace_level(LOG_INFO));
  HEADER(LOG_WARNING, trace_level(LOG_WARNING));
  HEADER(LOG_ERROR, trace_level(LOG_ERROR));
  HEADER(LOG_FATAL, trace_level(LOG_FATAL));
  HEADER(LOG_NONE, trace_level(LOG_NONE));
  HEADER(KeyboardKey, key_event((KeyboardKey)KEY_VOLUME_DOWN));
  HEADER(KEY_NULL, key_event(KEY_NULL));
  HEADER(KEY_APOSTROPHE, key_event(KEY_APOSTROPHE));
  HEADER(KEY_COMMA, key_event(KEY_COMMA));
  HEADER(KEY_MINUS, key_event(KEY_MINUS));
  HEADER(KEY_PERIOD, key_event(KEY_PERIOD));
  HEADER(KEY_SLASH, key_event(KEY_SLASH));
  HEADER(KEY_ZERO, key_event(KEY_ZERO));
  HEADER(KEY_ONE, key_event(KEY_ONE));
  HEADER(KEY_TWO, key_event(KEY_TWO));
  HEADER(KEY_THREE, key_event(KEY_THREE));
  HEADER(KEY_FOUR, key_event(KEY_FOUR));
  HEADER(KEY_FIVE, key_event(KEY_FIVE));
  HEADER(KEY_SIX, key_event(KEY_SIX));
  HEADER(KEY_SEVEN, key_event(KEY_SEVEN));
  HEADER(KEY_EIGHT, key_event(KEY_EIGHT));
  HEADER(KEY_NINE, key_event(KEY_NINE));
  HEADER(KEY_SEMICOLON, key_event(KEY_SEMICOLON));
  HEADER(KEY_EQUAL, key_event(KEY_EQUAL));
  HEADER(KEY_A, key_event(KEY_A));
  HEADER(KEY_B, key_event(KEY_B));
  HEADER(KEY_C, key_event(KEY_C));
  HEADER(KEY_D, key_event(KEY_D));
  HEADER(KEY_E, key_event(KEY_E));
  HEADER(KEY_F, key_event(KEY_F));
  HEADER(KEY_G, key_event(KEY_G));
  HEADER(KEY_H, key_event(KEY_H));
  HEADER(KEY_I, key_event(KEY_I));
  HEADER(KEY_J, key_event(KEY_J));
  HEADER(KEY_K, key_event(KEY_K));
  HEADER(KEY_L, key_event(KEY_L));
  HEADER(KEY_M, key_event(KEY_M));
  HEADER(KEY_N, key_event(KEY_N));
  HEADER(KEY_O, key_event(KEY_O));
  HEADER(KEY_P, key_event(KEY_P));
  HEADER(KEY_Q, key_event(KEY_Q));
  HEADER(KEY_R, key_event(KEY_R));
  HEADER(KEY_S, key_event(KEY_S));
  HEADER(KEY_T, key_event(KEY_T));
  HEADER(KEY_U, key_event(KEY_U));
  HEADER(KEY_V, key_event(KEY_V));
  HEADER(KEY_W, key_event(KEY_W));
  HEADER(KEY_X, key_event(KEY_X));
  HEADER(KEY_Y, key_event(KEY_Y));
  HEADER(KEY_Z, key_event(KEY_Z));
  HEADER(KEY_LEFT_BRACKET, key_event(KEY_LEFT_BRACKET));
  HEADER(KEY_BACKSLASH, key_event(KEY_BACKSLASH));
  HEADER(KEY_RIGHT_BRACKET, key_event(KEY_RIGHT_BRACKET));
  HEADER(KEY_GRAVE, key_event(KEY_GRAVE));
  HEADER(KEY_SPACE, key_event(KEY_SPACE));
  HEADER(KEY_ESCAPE, key_event(KEY_ESCAPE));
  HEADER(KEY_ENTER, key_event(KEY_ENTER));
  HEADER(KEY_TAB, key_event(KEY_TAB));
  HEADER(KEY_BACKSPACE, key_event(KEY_BACKSPACE));
  HEADER(KEY_INSERT, key_event(KEY_INSERT));
  HEADER(KEY_DELETE, key_event(KEY_DELETE));
  HEADER(KEY_RIGHT, key_event(KEY_RIGHT));
  HEADER(KEY_LEFT, key_event(KEY_LEFT));
  HEADER(KEY_DOWN, key_event(KEY_DOWN));
  HEADER(KEY_UP, key_event(KEY_UP));
  HEADER(KEY_PAGE_UP, key_event(KEY_PAGE_UP));
  HEADER(KEY_PAGE_DOWN, key_event(KEY_PAGE_DOWN));
  HEADER(KEY_HOME, key_event(KEY_HOME));
  HEADER(KEY_END, key_event(KEY_END));
  HEADER(KEY_CAPS_LOCK, key_event(KEY_CAPS_LOCK));
  HEADER(KEY_SCROLL_LOCK, key_event(KEY_SCROLL_LOCK));
  HEADER(KEY_NUM_LOCK, key_event(KEY_NUM_LOCK));
  HEADER(KEY_PRINT_SCREEN, key_event(KEY_PRINT_SCREEN));
  HEADER(KEY_PAUSE, key_event(KEY_PAUSE));
  HEADER(KEY_F1, key_event(KEY_F1));
  HEADER(KEY_F2, key_event(KEY_F2));
  HEADER(KEY_F3, key_event(KEY_F3));
  HEADER(KEY_F4, key_event(KEY_F4));
  HEADER(KEY_F5, key_event(KEY_F5));
  HEADER(KEY_F6, key_event(KEY_F6));
  HEADER(KEY_F7, key_event(KEY_F7));
  HEADER(KEY_F8, key_event(KEY_F8));
  HEADER(KEY_F9, key_event(KEY_F9));
  HEADER(KEY_F10, key_event(KEY_F10));
  HEADER(KEY_F11, key_event(KEY_F11));
  HEADER(KEY_F12, key_event(KEY_F12));
  HEADER(KEY_LEFT_SHIFT, key_event(KEY_LEFT_SHIFT));
  HEADER(KEY_LEFT_CONTROL, key_event(KEY_LEFT_CONTROL));
  HEADER(KEY_LEFT_ALT, key_event(KEY_LEFT_ALT));
  HEADER(KEY_LEFT_SUPER, key_event(KEY_LEFT_SUPER));
  HEADER(KEY_RIGHT_SHIFT, key_event(KEY_RIGHT_SHIFT));
  HEADER(KEY_RIGHT_CONTROL, key_event(KEY_RIGHT_CONTROL));
  HEADER(KEY_RIGHT_ALT, key_event(KEY_RIGHT_ALT));
  HEADER(KEY_RIGHT_SUPER, key_event(KEY_RIGHT_SUPER));
  HEADER(KEY_KB_MENU, key_event(KEY_KB_MENU));
  HEADER(KEY_KP_0, key_event(KEY_KP_0));
  HEADER(KEY_KP_1, key_event(KEY_KP_1));
  HEADER(KEY_KP_2, key_event(KEY_KP_2));
  HEADER(KEY_KP_3, key_event(KEY_KP_3));
  HEADER(KEY_KP_4, key_event(KEY_KP_4));
  HEADER(KEY_KP_5, key_event(KEY_KP_5));
  HEADER(KEY_KP_6, key_event(KEY_KP_6));
  HEADER(KEY_KP_7, key_event(KEY_KP_7));
  HEADER(KEY_KP_8, key_event(KEY_KP_8));
  HEADER(KEY_KP_9, key_event(KEY_KP_9));
  HEADER(KEY_KP_DECIMAL, key_event(KEY_KP_DECIMAL));
  HEADER(KEY_KP_DIVIDE, key_event(KEY_KP_DIVIDE));
  HEADER(KEY_KP_MULTIPLY, key_event(KEY_KP_MULTIPLY));
  HEADER(KEY_KP_SUBTRACT, key_event(KEY_KP_SUBTRACT));
  HEADER(KEY_KP_ADD, key_event(KEY_KP_ADD));
  HEADER(KEY_KP_ENTER, key_event(KEY_KP_ENTER));
  HEADER(KEY_KP_EQUAL, key_event(KEY_KP_EQUAL));
  HEADER(KEY_BACK, key_event(KEY_BACK));
  HEADER(KEY_MENU, key_event(KEY_MENU));
  HEADER(KEY_VOLUME_UP, key_event(KEY_VOLUME_UP));
  HEADER(KEY_VOLUME_DOWN, key_event(KEY_VOLUME_DOWN));
  HEADER(MouseButton, mouse_event((MouseButton)MOUSE_BUTTON_LEFT));
  HEADER(MOUSE_BUTTON_LEFT, mouse_event(MOUSE_BUTTON_LEFT));
  HEADER(MOUSE_BUTTON_RIGHT, mouse_event(MOUSE_BUTTON_RIGHT));
  HEADER(MOUSE_BUTTON_MIDDLE, mouse_event(MOUSE_BUTTON_MIDDLE));
  HEADER(MOUSE_BUTTON_SIDE, mouse_event(MOUSE_BUTTON_SIDE));
  HEADER(MOUSE_BUTTON_EXTRA, mouse_event(MOUSE_BUTTON_EXTRA));
  HEADER(MOUSE_BUTTON_FORWARD, mouse_event(MOUSE_BUTTON_FORWARD));
  HEADER(MOUSE_BUTTON_BACK, mouse_event(MOUSE_BUTTON_BACK));
  HEADER(MOUSE_LEFT_BUTTON, mouse_event(MOUSE_LEFT_BUTTON));
  HEADER(MOUSE_RIGHT_BUTTON, mouse_event(MOUSE_RIGHT_BUTTON));
  HEADER(MOUSE_MIDDLE_BUTTON, mouse_event(MOUSE_MIDDLE_BUTTON));
  HEADER(GamepadButton, pad_event((GamepadButton)GAMEPAD_BUTTON_UNKNOWN));
  HEADER(GAMEPAD_BUTTON_UNKNOWN, pad_event(GAMEPAD_BUTTON_UNKNOWN));
  HEADER(GAMEPAD_BUTTON_LEFT_FACE_UP, pad_event(GAMEPAD_BUTTON_LEFT_FACE_UP));
  HEADER(GAMEPAD_BUTTON_LEFT_FACE_RIGHT, pad_event(GAMEPAD_BUTTON_LEFT_FACE_RIGHT));
  HEADER(GAMEPAD_BUTTON_LEFT_FACE_DOWN, pad_event(GAMEPAD_BUTTON_LEFT_FACE_DOWN));
  HEADER(GAMEPAD_BUTTON_LEFT_FACE_LEFT, pad_event(GAMEPAD_BUTTON_LEFT_FACE_LEFT));
  HEADER(GAMEPAD_BUTTON_RIGHT_FACE_UP, pad_event(GAMEPAD_BUTTON_RIGHT_FACE_UP));
  HEADER(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, pad_event(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT));
  HEADER(GAMEPAD_BUTTON_RIGHT_FACE_DOWN, pad_event(GAMEPAD_BUTTON_RIGHT_FACE_DOWN));
  HEADER(GAMEPAD_BUTTON_RIGHT_FACE_LEFT, pad_event(GAMEPAD_BUTTON_RIGHT_FACE_LEFT));
  HEADER(GAMEPAD_BUTTON_LEFT_TRIGGER_1, pad_event(GAMEPAD_BUTTON_LEFT_TRIGGER_1));
  HEADER(GAMEPAD_BUTTON_LEFT_TRIGGER_2, pad_event(GAMEPAD_BUTTON_LEFT_TRIGGER_2));
  HEADER(GAMEPAD_BUTTON_RIGHT_TRIGGER_1, pad_event(GAMEPAD_BUTTON_RIGHT_TRIGGER_1));
  HEADER(GAMEPAD_BUTTON_RIGHT_TRIGGER_2, pad_event(GAMEPAD_BUTTON_RIGHT_TRIGGER_2));
  HEADER(GAMEPAD_BUTTON_MIDDLE_LEFT, pad_event(GAMEPAD_BUTTON_MIDDLE_LEFT));
  HEADER(GAMEPAD_BUTTON_MIDDLE, pad_event(GAMEPAD_BUTTON_MIDDLE));
  HEADER(GAMEPAD_BUTTON_MIDDLE_RIGHT, pad_event(GAMEPAD_BUTTON_MIDDLE_RIGHT));
  HEADER(GAMEPAD_BUTTON_LEFT_THUMB, pad_event(GAMEPAD_BUTTON_LEFT_THUMB));
  HEADER(GAMEPAD_BUTTON_RIGHT_THUMB, pad_event(GAMEPAD_BUTTON_RIGHT_THUMB));
  HEADER(GamepadAxis, axis_event((GamepadAxis)GAMEPAD_AXIS_LEFT_X));
  HEADER(GAMEPAD_AXIS_LEFT_X, axis_event(GAMEPAD_AXIS_LEFT_X));
  HEADER(GAMEPAD_AXIS_LEFT_Y, axis_event(GAMEPAD_AXIS_LEFT_Y));
  HEADER(GAMEPAD_AXIS_RIGHT_X, axis_event(GAMEPAD_AXIS_RIGHT_X));
  HEADER(GAMEPAD_AXIS_RIGHT_Y, axis_event(GAMEPAD_AXIS_RIGHT_Y));
  HEADER(GAMEPAD_AXIS_LEFT_TRIGGER, axis_event(GAMEPAD_AXIS_LEFT_TRIGGER));
  HEADER(GAMEPAD_AXIS_RIGHT_TRIGGER, axis_event(GAMEPAD_AXIS_RIGHT_TRIGGER));
  HEADER(Gesture, gesture_event((Gesture)GESTURE_NONE));
  HEADER(GESTURE_NONE, gesture_event(GESTURE_NONE));
  HEADER(GESTURE_TAP, gesture_event(GESTURE_TAP));
  HEADER(GESTURE_DOUBLETAP, gesture_event(GESTURE_DOUBLETAP));
  HEADER(GESTURE_HOLD, gesture_event(GESTURE_HOLD));
  HEADER(GESTURE_DRAG, gesture_event(GESTURE_DRAG));
  HEADER(GESTURE_SWIPE_RIGHT, gesture_event(GESTURE_SWIPE_RIGHT));
  HEADER(GESTURE_SWIPE_LEFT, gesture_event(GESTURE_SWIPE_LEFT));
  HEADER(GESTURE_SWIPE_UP, gesture_event(GESTURE_SWIPE_UP));
  HEADER(GESTURE_SWIPE_DOWN, gesture_event(GESTURE_SWIPE_DOWN));
  HEADER(GESTURE_PINCH_IN, gesture_event(GESTURE_PINCH_IN));
  HEADER(GESTURE_PINCH_OUT, gesture_event(GESTURE_PINCH_OUT));
  SetTraceLogLevel(LOG_NONE);
  SetTraceLogCallback(NULL);
  event(10, 0, 0, 0);
  SetGesturesEnabled(0x3ff);
}

static void header_formats(void) {
  HEADER(PixelFormat, pixel_sizes((PixelFormat)PIXELFORMAT_UNCOMPRESSED_GRAYSCALE));
  HEADER(PIXELFORMAT_UNCOMPRESSED_GRAYSCALE,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_GRAYSCALE));
  HEADER(PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R5G6B5, pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R5G6B5));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R8G8B8, pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R8G8B8));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R5G5B5A1,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R5G5B5A1));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R4G4B4A4,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R4G4B4A4));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R8G8B8A8));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R32, pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R32));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R32G32B32,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R32G32B32));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R32G32B32A32,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R32G32B32A32));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R16, pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R16));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R16G16B16,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R16G16B16));
  HEADER(PIXELFORMAT_UNCOMPRESSED_R16G16B16A16,
         pixel_sizes(PIXELFORMAT_UNCOMPRESSED_R16G16B16A16));
  HEADER(PIXELFORMAT_COMPRESSED_DXT1_RGB, pixel_sizes(PIXELFORMAT_COMPRESSED_DXT1_RGB));
  HEADER(PIXELFORMAT_COMPRESSED_DXT1_RGBA,
         pixel_sizes(PIXELFORMAT_COMPRESSED_DXT1_RGBA));
  HEADER(PIXELFORMAT_COMPRESSED_DXT3_RGBA,
         pixel_sizes(PIXELFORMAT_COMPRESSED_DXT3_RGBA));
  HEADER(PIXELFORMAT_COMPRESSED_DXT5_RGBA,
         pixel_sizes(PIXELFORMAT_COMPRESSED_DXT5_RGBA));
  HEADER(PIXELFORMAT_COMPRESSED_ETC1_RGB, pixel_sizes(PIXELFORMAT_COMPRESSED_ETC1_RGB));
  HEADER(PIXELFORMAT_COMPRESSED_ETC2_RGB, pixel_sizes(PIXELFORMAT_COMPRESSED_ETC2_RGB));
  HEADER(PIXELFORMAT_COMPRESSED_ETC2_EAC_RGBA,
         pixel_sizes(PIXELFORMAT_COMPRESSED_ETC2_EAC_RGBA));
  HEADER(PIXELFORMAT_COMPRESSED_PVRT_RGB, pixel_sizes(PIXELFORMAT_COMPRESSED_PVRT_RGB));
  HEADER(PIXELFORMAT_COMPRESSED_PVRT_RGBA,
         pixel_sizes(PIXELFORMAT_COMPRESSED_PVRT_RGBA));
  HEADER(PIXELFORMAT_COMPRESSED_ASTC_4x4_RGBA,
         pixel_sizes(PIXELFORMAT_COMPRESSED_ASTC_4x4_RGBA));
  HEADER(PIXELFORMAT_COMPRESSED_ASTC_8x8_RGBA,
         pixel_sizes(PIXELFORMAT_COMPRESSED_ASTC_8x8_RGBA));
  HEADER(LIGHTGRAY, ColorToInt(LIGHTGRAY));
  HEADER(GRAY, ColorToInt(GRAY));
  HEADER(DARKGRAY, ColorToInt(DARKGRAY));
  HEADER(YELLOW, ColorToInt(YELLOW));
  HEADER(GOLD, ColorToInt(GOLD));
  HEADER(ORANGE, ColorToInt(ORANGE));
  HEADER(PINK, ColorToInt(PINK));
  HEADER(RED, ColorToInt(RED));
  HEADER(MAROON, ColorToInt(MAROON));
  HEADER(GREEN, ColorToInt(GREEN));
  HEADER(LIME, ColorToInt(LIME));
  HEADER(DARKGREEN, ColorToInt(DARKGREEN));
  HEADER(SKYBLUE, ColorToInt(SKYBLUE));
  HEADER(BLUE, ColorToInt(BLUE));
  HEADER(DARKBLUE, ColorToInt(DARKBLUE));
  HEADER(PURPLE, ColorToInt(PURPLE));
  HEADER(VIOLET, ColorToInt(VIOLET));
  HEADER(DARKPURPLE, ColorToInt(DARKPURPLE));
  HEADER(BEIGE, ColorToInt(BEIGE));
  HEADER(BROWN, ColorToInt(BROWN));
  HEADER(DARKBROWN, ColorToInt(DARKBROWN));
  HEADER(WHITE, ColorToInt(WHITE));
  HEADER(BLACK, ColorToInt(BLACK));
  HEADER(BLANK, ColorToInt(BLANK));
  HEADER(MAGENTA, ColorToInt(MAGENTA));
  HEADER(RAYWHITE, ColorToInt(RAYWHITE));
  Image stamp = GenImageColor(7, 3, BLUE);
  Texture2D texture = LoadTextureFromImage(stamp);
  Material material = LoadMaterialDefault();
  HEADER(MaterialMapIndex,
         map_slot(&material, (MaterialMapIndex)MATERIAL_MAP_ALBEDO, texture));
  HEADER(MATERIAL_MAP_ALBEDO, map_slot(&material, MATERIAL_MAP_ALBEDO, texture));
  HEADER(MATERIAL_MAP_METALNESS, map_slot(&material, MATERIAL_MAP_METALNESS, texture));
  HEADER(MATERIAL_MAP_NORMAL, map_slot(&material, MATERIAL_MAP_NORMAL, texture));
  HEADER(MATERIAL_MAP_ROUGHNESS, map_slot(&material, MATERIAL_MAP_ROUGHNESS, texture));
  HEADER(MATERIAL_MAP_OCCLUSION, map_slot(&material, MATERIAL_MAP_OCCLUSION, texture));
  HEADER(MATERIAL_MAP_EMISSION, map_slot(&material, MATERIAL_MAP_EMISSION, texture));
  HEADER(MATERIAL_MAP_HEIGHT, map_slot(&material, MATERIAL_MAP_HEIGHT, texture));
  HEADER(MATERIAL_MAP_CUBEMAP, map_slot(&material, MATERIAL_MAP_CUBEMAP, texture));
  HEADER(MATERIAL_MAP_IRRADIANCE,
         map_slot(&material, MATERIAL_MAP_IRRADIANCE, texture));
  HEADER(MATERIAL_MAP_PREFILTER, map_slot(&material, MATERIAL_MAP_PREFILTER, texture));
  HEADER(MATERIAL_MAP_BRDF, map_slot(&material, MATERIAL_MAP_BRDF, texture));
  HEADER(MATERIAL_MAP_DIFFUSE, map_slot(&material, MATERIAL_MAP_DIFFUSE, texture));
  HEADER(MATERIAL_MAP_SPECULAR, map_slot(&material, MATERIAL_MAP_SPECULAR, texture));
  UnloadMaterial(material);
  UnloadTexture(texture);
  UnloadImage(stamp);
}
