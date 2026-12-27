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

static void header_cameras(void) {
  Camera3D camera = {{3, 4, 7}, {1, 0, 0}, {0, 1, 0}, 52, CAMERA_PERSPECTIVE};
  Matrix view = GetCameraMatrix(camera);
  HEADER(Matrix, scaled(view.m0 * view.m5 - view.m1 * view.m4));
  HEADER(Matrix.m0, scaled(view.m0));
  HEADER(Matrix.m1, scaled(view.m1));
  HEADER(Matrix.m2, scaled(view.m2));
  HEADER(Matrix.m3, scaled(view.m3));
  HEADER(Matrix.m4, scaled(view.m4));
  HEADER(Matrix.m5, scaled(view.m5));
  HEADER(Matrix.m6, scaled(view.m6));
  HEADER(Matrix.m7, scaled(view.m7));
  HEADER(Matrix.m8, scaled(view.m8));
  HEADER(Matrix.m9, scaled(view.m9));
  HEADER(Matrix.m10, scaled(view.m10));
  HEADER(Matrix.m11, scaled(view.m11));
  HEADER(Matrix.m12, scaled(view.m12));
  HEADER(Matrix.m13, scaled(view.m13));
  HEADER(Matrix.m14, scaled(view.m14));
  HEADER(Matrix.m15, scaled(view.m15));
  Vector2 center = GetWorldToScreenEx(camera.target, camera, 130, 90);
  HEADER(Camera3D, scaled(center.x + center.y));
  HEADER(Camera3D.target, scaled(center.x));
  Ray pick = GetScreenToWorldRayEx(center, camera, 130, 90);
  HEADER(Camera3D.position, scaled(pick.position.z - camera.position.z));
  HEADER(Camera3D.up, scaled(GetWorldToScreenEx(camera.up, camera, 130, 90).y));
  camera.fovy += 11;
  HEADER(Camera3D.fovy,
         scaled(GetWorldToScreenEx((Vector3){2, 1, 3}, camera, 130, 90).x));
  CameraProjection projection = CAMERA_ORTHOGRAPHIC;
  camera.projection = projection;
  HEADER(CameraProjection,
         scaled(GetScreenToWorldRayEx((Vector2){25, 50}, camera, 130, 90).position.x));
  HEADER(Camera3D.projection, scaled(GetWorldToScreenEx(camera.up, camera, 130, 90).x));
  camera.projection = CAMERA_PERSPECTIVE;
  HEADER(CAMERA_PERSPECTIVE,
         scaled(GetScreenToWorldRayEx((Vector2){23, 11}, camera, 130, 90).direction.y));
  camera.projection = CAMERA_ORTHOGRAPHIC;
  HEADER(CAMERA_ORTHOGRAPHIC,
         scaled(GetScreenToWorldRayEx((Vector2){23, 11}, camera, 130, 90).direction.y));
  Camera2D flat = {{20, 8}, {3, 9}, 30, 1.5f};
  Vector2 point = GetWorldToScreen2D((Vector2){8, 10}, flat);
  HEADER(Camera2D, scaled(GetScreenToWorld2D(point, flat).y));
  HEADER(Camera2D.offset, scaled(GetScreenToWorld2D(flat.offset, flat).x));
  HEADER(Camera2D.target, scaled(GetWorldToScreen2D(flat.target, flat).y));
  flat.rotation += 15;
  HEADER(Camera2D.rotation, scaled(GetCameraMatrix2D(flat).m1));
  flat.zoom *= 2;
  HEADER(Camera2D.zoom, scaled(GetCameraMatrix2D(flat).m5));
  HEADER(Vector2, scaled(point.x + point.y));
  HEADER(Vector2.x, scaled(point.x));
  HEADER(Vector2.y, scaled(point.y));
  Vector3 direction = pick.direction;
  HEADER(Vector3, scaled(direction.x + direction.y + direction.z));
  HEADER(Vector3.x, scaled(direction.x));
  HEADER(Vector3.y, scaled(direction.y));
  HEADER(Vector3.z, scaled(direction.z));
  BoundingBox box = {{-2, -3, -1}, {2, 3, 2}};
  RayCollision hit = GetRayCollisionBox(pick, box);
  HEADER(BoundingBox, CheckCollisionBoxSphere(box, camera.target, 0.5f));
  HEADER(BoundingBox.min, CheckCollisionBoxSphere(box, box.min, 1));
  HEADER(BoundingBox.max, scaled(GetWorldToScreenEx(box.max, camera, 130, 90).x));
  HEADER(Ray, GetRayCollisionSphere(pick, camera.target, 1).hit);
  HEADER(Ray.position, scaled(pick.position.x));
  HEADER(Ray.direction, scaled(pick.direction.z));
  HEADER(RayCollision, CheckCollisionBoxSphere(box, hit.point, 0.5f));
  HEADER(RayCollision.hit, hit.hit);
  HEADER(RayCollision.distance, scaled(hit.distance));
  HEADER(RayCollision.point, scaled(hit.point.z));
  HEADER(RayCollision.normal, scaled(hit.normal.z));
  bool collided = CheckCollisionBoxes(box, box);
  HEADER(bool, collided);
  HEADER(true, collided == true);
  HEADER(false, CheckCollisionBoxSphere(box, pick.position, 0.25f) == false);
  Rectangle overlap =
      GetCollisionRec((Rectangle){5, 3, 9, 12}, (Rectangle){7, 8, 11, 6});
  HEADER(Rectangle, CheckCollisionPointRec((Vector2){10, 11}, overlap));
  HEADER(Rectangle.x, scaled(overlap.x));
  HEADER(Rectangle.y, scaled(overlap.y));
  HEADER(Rectangle.width, scaled(overlap.width));
  HEADER(Rectangle.height, scaled(overlap.height));
  Color color = GetColor(0x21549ace);
  Vector4 normalized = ColorNormalize(color);
  HEADER(Vector4, ColorToInt(ColorFromNormalized(normalized)));
  HEADER(Vector4.x, scaled(normalized.x));
  HEADER(Vector4.y, scaled(normalized.y));
  HEADER(Vector4.z, scaled(normalized.z));
  HEADER(Vector4.w, scaled(normalized.w));
  HEADER(Color, ColorToInt(color));
  HEADER(Color.r, color.r);
  HEADER(Color.g, color.g);
  HEADER(Color.b, color.b);
  HEADER(Color.a, color.a);
}

static void header_stereo(void) {
  VrDeviceInfo headset = {2160,        1200,   0.133f, 0.074f,
                          0.041f,      0.064f, 0.065f, {1, 0.22f, 0.24f, 0},
                          {1, 0, 1, 0}};
  VrStereoConfig stereo = LoadVrStereoConfig(headset);
  HEADER(VrStereoConfig, scaled(stereo.projection[0].m14));
  HEADER(VrStereoConfig.projection, scaled(stereo.projection[1].m8));
  HEADER(VrStereoConfig.viewOffset, scaled(stereo.viewOffset[1].m12));
  HEADER(VrStereoConfig.leftLensCenter, scaled(stereo.leftLensCenter[0]));
  HEADER(VrStereoConfig.rightLensCenter, scaled(stereo.rightLensCenter[0]));
  HEADER(VrStereoConfig.leftScreenCenter, scaled(stereo.leftScreenCenter[0]));
  HEADER(VrStereoConfig.rightScreenCenter, scaled(stereo.rightScreenCenter[0]));
  HEADER(VrStereoConfig.scale, scaled(stereo.scale[1]));
  HEADER(VrStereoConfig.scaleIn, scaled(stereo.scaleIn[1]));
  HEADER(VrDeviceInfo, scaled(LoadVrStereoConfig(headset).projection[0].m0));
  headset.hResolution += 80;
  HEADER(VrDeviceInfo.hResolution, scaled(LoadVrStereoConfig(headset).scaleIn[1]));
  headset.vResolution -= 90;
  HEADER(VrDeviceInfo.vResolution, scaled(LoadVrStereoConfig(headset).scale[1]));
  headset.hScreenSize *= 1.1f;
  HEADER(VrDeviceInfo.hScreenSize,
         scaled(LoadVrStereoConfig(headset).leftLensCenter[0]));
  headset.vScreenSize *= 1.2f;
  HEADER(VrDeviceInfo.vScreenSize,
         scaled(LoadVrStereoConfig(headset).projection[0].m5));
  headset.eyeToScreenDistance *= 1.3f;
  HEADER(VrDeviceInfo.eyeToScreenDistance,
         scaled(LoadVrStereoConfig(headset).projection[0].m5));
  headset.lensSeparationDistance *= 0.95f;
  HEADER(VrDeviceInfo.lensSeparationDistance,
         scaled(LoadVrStereoConfig(headset).rightLensCenter[0]));
  headset.interpupillaryDistance *= 1.5f;
  HEADER(VrDeviceInfo.interpupillaryDistance,
         scaled(LoadVrStereoConfig(headset).viewOffset[0].m12));
  headset.lensDistortionValues[2] *= 1.4f;
  HEADER(VrDeviceInfo.lensDistortionValues,
         scaled(LoadVrStereoConfig(headset).scale[0]));
}

static void header_font(Font font) {
  HEADER(Font, scaled(MeasureTextEx(font, "A A", font.baseSize, 1).x));
  HEADER(Font.baseSize, font.baseSize);
  HEADER(Font.glyphCount, font.glyphCount);
  HEADER(Font.glyphPadding, font.glyphPadding);
  HEADER(Font.texture, font.texture.width);
  HEADER(Font.recs, scaled(font.recs[0].width));
  HEADER(Font.glyphs, font.glyphs[1].value);
  GlyphInfo glyph = GetGlyphInfo(font, 'A');
  HEADER(GlyphInfo, GetGlyphIndex(font, glyph.value));
  HEADER(GlyphInfo.value, glyph.value);
  HEADER(GlyphInfo.offsetX, glyph.offsetX);
  HEADER(GlyphInfo.offsetY, glyph.offsetY);
  HEADER(GlyphInfo.advanceX, glyph.advanceX);
  HEADER(GlyphInfo.image, GetImageColor(glyph.image, 5, 9).a);
}

static void header_recording(AutomationEventList list) {
  AutomationEvent move = list.events[1];
  HEADER(AutomationEventList, list.events[0].type + list.events[1].type);
  HEADER(AutomationEventList.capacity, list.capacity >= list.count);
  HEADER(AutomationEventList.count, list.count);
  HEADER(AutomationEventList.events, list.events[0].params[0]);
  HEADER(AutomationEvent, move.params[0] + move.params[1]);
  HEADER(AutomationEvent.frame, move.frame);
  HEADER(AutomationEvent.type, move.type);
  HEADER(AutomationEvent.params, move.params[1]);
}

static void header_directory(FilePathList files) {
  int found = 0;
  for (int i = 0; i < files.count; i++) {
    if (IsFileExtension(files.paths[i], ".txt")) {
      found++;
    }
  }
  HEADER(FilePathList, found == files.count);
  HEADER(FilePathList.count, files.count);
  HEADER(FilePathList.paths, found);
}

static void header_pose(Model model, ModelAnimation animation) {
  ModelSkeleton skeleton = model.skeleton;
  HEADER(Model.skeleton, model.skeleton.boneCount);
  HEADER(Model.currentPose, scaled(model.currentPose[0].translation.y));
  HEADER(Model.boneMatrices, scaled(model.boneMatrices[0].m12));
  HEADER(ModelSkeleton, IsModelAnimationValid(model, animation));
  HEADER(ModelSkeleton.boneCount, skeleton.boneCount == animation.boneCount);
  HEADER(ModelSkeleton.bindPose, scaled(skeleton.bindPose[0].translation.x));
  Transform transform = model.currentPose[0];
  HEADER(Transform,
         scaled(transform.translation.x - skeleton.bindPose[0].translation.x));
  HEADER(Transform.translation, scaled(transform.translation.z));
  HEADER(Transform.rotation, scaled(transform.rotation.w));
  HEADER(Transform.scale, scaled(transform.scale.x));
}

static void header_keyframes(ModelAnimation animation) {
  HEADER(ModelAnimation, scaled(animation.keyframePoses[1][1].translation.x -
                                animation.keyframePoses[0][1].translation.x));
  HEADER(ModelAnimation.name, TextIsEqual(animation.name, "walk"));
  HEADER(ModelAnimation.boneCount, animation.boneCount);
  HEADER(ModelAnimation.keyframeCount, animation.keyframeCount);
  HEADER(ModelAnimation.keyframePoses,
         scaled(animation.keyframePoses[1][1].translation.y));
}

static void header_model(Model model) {
  HEADER(Model, IsModelValid(model));
  HEADER(Model.transform, scaled(model.transform.m15));
  HEADER(Model.meshCount, model.meshCount);
  HEADER(Model.materialCount, model.materialCount);
  HEADER(Model.meshes, model.meshes[0].triangleCount);
  HEADER(Model.materials,
         model.materials[model.meshMaterial[0]].maps[MATERIAL_MAP_ALBEDO].color.g);
  HEADER(Model.meshMaterial, model.meshMaterial[0]);
  Material material = model.materials[0];
  HEADER(Material, IsMaterialValid(material));
  HEADER(Material.params, scaled(material.params[0] + 2 * material.params[1] +
                                 3 * material.params[2] + 4 * material.params[3]));
  HEADER(Material.maps, ColorToInt(material.maps[MATERIAL_MAP_ALBEDO].color));
  HEADER(Material.shader, IsShaderValid(material.shader));
  MaterialMap map = material.maps[MATERIAL_MAP_ALBEDO];
  HEADER(MaterialMap, IsTextureValid(map.texture));
  HEADER(MaterialMap.texture, map.texture.width);
  HEADER(MaterialMap.color, ColorToInt(map.color));
  Shader shader = material.shader;
  HEADER(Shader, IsShaderValid(shader));
  HEADER(Shader.id, shader.id > 0);
  HEADER(Shader.locs, shader.locs[SHADER_LOC_VERTEX_POSITION]);
}

static void header_mesh(void) {
  Mesh plane = GenMeshPlane(6, 9, 3, 2);
  GenMeshTangents(&plane);
  HEADER(Mesh, scaled(GetMeshBoundingBox(plane).max.z));
  HEADER(Mesh.vertexCount, plane.vertexCount);
  HEADER(Mesh.triangleCount, plane.triangleCount);
  HEADER(Mesh.vertices, scaled(plane.vertices[2]));
  HEADER(Mesh.texcoords, scaled(plane.texcoords[2]));
  HEADER(Mesh.normals, scaled(plane.normals[1]));
  HEADER(Mesh.tangents, scaled(plane.tangents[0]));
  HEADER(Mesh.indices, plane.indices[2]);
  HEADER(Mesh.vaoId, plane.vaoId > 0);
  HEADER(Mesh.vboId, plane.vboId[0] != 0 && plane.vboId[4] != 0);
  UnloadMesh(plane);
}

static void header_textures(void) {
  Image image = GenImageChecked(8, 6, 2, 3, RED, BLUE);
  HEADER(Image, ColorToInt(GetImageColor(image, 2, 4)));
  HEADER(Image.data, ((unsigned char *)image.data)[1]);
  HEADER(Image.width, image.width);
  HEADER(Image.height, image.height);
  HEADER(Image.mipmaps, image.mipmaps);
  HEADER(Image.format, image.format);
  Texture texture = LoadTextureFromImage(image);
  HEADER(Texture, IsTextureValid(texture));
  HEADER(Texture.id, texture.id > 0);
  HEADER(Texture.width, texture.width);
  HEADER(Texture.height, texture.height);
  HEADER(Texture.mipmaps, texture.mipmaps);
  HEADER(Texture.format, texture.format);
  RenderTexture buffer = LoadRenderTexture(19, 13);
  HEADER(RenderTexture, IsRenderTextureValid(buffer));
  HEADER(RenderTexture.id, buffer.id > 0);
  HEADER(RenderTexture.texture, buffer.texture.width);
  HEADER(RenderTexture.depth, buffer.depth.id > 0);
  UnloadRenderTexture(buffer);
  UnloadTexture(texture);
  UnloadImage(image);
}

static int cube_face(CubemapLayout layout, int columns, int rows) {
  Image faces = GenImageChecked(columns * 4, rows * 4, 2, 2, LIME, BLUE);
  TextureCubemap cube = LoadTextureCubemap(faces, layout);
  int result = layout * 10000 + cube.width * 100 + cube.height;
  UnloadTexture(cube);
  UnloadImage(faces);
  return result;
}

static int shader_slot(Shader shader, ShaderLocationIndex index) {
  // Driver-assigned locations differ, but the active slots must agree.
  return 2 * index + (shader.locs[index] >= 0);
}

static void header_layouts(void) {
  HEADER(CubemapLayout, cube_face((CubemapLayout)CUBEMAP_LAYOUT_AUTO_DETECT, 4, 3));
  HEADER(CUBEMAP_LAYOUT_AUTO_DETECT, cube_face(CUBEMAP_LAYOUT_AUTO_DETECT, 6, 1));
  HEADER(CUBEMAP_LAYOUT_LINE_VERTICAL, cube_face(CUBEMAP_LAYOUT_LINE_VERTICAL, 1, 6));
  HEADER(CUBEMAP_LAYOUT_LINE_HORIZONTAL,
         cube_face(CUBEMAP_LAYOUT_LINE_HORIZONTAL, 6, 1));
  HEADER(CUBEMAP_LAYOUT_CROSS_THREE_BY_FOUR,
         cube_face(CUBEMAP_LAYOUT_CROSS_THREE_BY_FOUR, 3, 4));
  HEADER(CUBEMAP_LAYOUT_CROSS_FOUR_BY_THREE,
         cube_face(CUBEMAP_LAYOUT_CROSS_FOUR_BY_THREE, 4, 3));
  Material material = LoadMaterialDefault();
  HEADER(ShaderLocationIndex,
         shader_slot(material.shader, (ShaderLocationIndex)SHADER_LOC_VERTEX_POSITION));
  HEADER(SHADER_LOC_VERTEX_POSITION,
         shader_slot(material.shader, SHADER_LOC_VERTEX_POSITION));
  HEADER(SHADER_LOC_VERTEX_TEXCOORD01,
         shader_slot(material.shader, SHADER_LOC_VERTEX_TEXCOORD01));
  HEADER(SHADER_LOC_VERTEX_TEXCOORD02,
         shader_slot(material.shader, SHADER_LOC_VERTEX_TEXCOORD02));
  HEADER(SHADER_LOC_VERTEX_NORMAL,
         shader_slot(material.shader, SHADER_LOC_VERTEX_NORMAL));
  HEADER(SHADER_LOC_VERTEX_TANGENT,
         shader_slot(material.shader, SHADER_LOC_VERTEX_TANGENT));
  HEADER(SHADER_LOC_VERTEX_COLOR,
         shader_slot(material.shader, SHADER_LOC_VERTEX_COLOR));
  HEADER(SHADER_LOC_MATRIX_MVP, shader_slot(material.shader, SHADER_LOC_MATRIX_MVP));
  HEADER(SHADER_LOC_MATRIX_VIEW, shader_slot(material.shader, SHADER_LOC_MATRIX_VIEW));
  HEADER(SHADER_LOC_MATRIX_PROJECTION,
         shader_slot(material.shader, SHADER_LOC_MATRIX_PROJECTION));
  HEADER(SHADER_LOC_MATRIX_MODEL,
         shader_slot(material.shader, SHADER_LOC_MATRIX_MODEL));
  HEADER(SHADER_LOC_MATRIX_NORMAL,
         shader_slot(material.shader, SHADER_LOC_MATRIX_NORMAL));
  HEADER(SHADER_LOC_VECTOR_VIEW, shader_slot(material.shader, SHADER_LOC_VECTOR_VIEW));
  HEADER(SHADER_LOC_COLOR_DIFFUSE,
         shader_slot(material.shader, SHADER_LOC_COLOR_DIFFUSE));
  HEADER(SHADER_LOC_COLOR_SPECULAR,
         shader_slot(material.shader, SHADER_LOC_COLOR_SPECULAR));
  HEADER(SHADER_LOC_COLOR_AMBIENT,
         shader_slot(material.shader, SHADER_LOC_COLOR_AMBIENT));
  HEADER(SHADER_LOC_MAP_ALBEDO, shader_slot(material.shader, SHADER_LOC_MAP_ALBEDO));
  HEADER(SHADER_LOC_MAP_METALNESS,
         shader_slot(material.shader, SHADER_LOC_MAP_METALNESS));
  HEADER(SHADER_LOC_MAP_NORMAL, shader_slot(material.shader, SHADER_LOC_MAP_NORMAL));
  HEADER(SHADER_LOC_MAP_ROUGHNESS,
         shader_slot(material.shader, SHADER_LOC_MAP_ROUGHNESS));
  HEADER(SHADER_LOC_MAP_OCCLUSION,
         shader_slot(material.shader, SHADER_LOC_MAP_OCCLUSION));
  HEADER(SHADER_LOC_MAP_EMISSION,
         shader_slot(material.shader, SHADER_LOC_MAP_EMISSION));
  HEADER(SHADER_LOC_MAP_HEIGHT, shader_slot(material.shader, SHADER_LOC_MAP_HEIGHT));
  HEADER(SHADER_LOC_MAP_CUBEMAP, shader_slot(material.shader, SHADER_LOC_MAP_CUBEMAP));
  HEADER(SHADER_LOC_MAP_IRRADIANCE,
         shader_slot(material.shader, SHADER_LOC_MAP_IRRADIANCE));
  HEADER(SHADER_LOC_MAP_PREFILTER,
         shader_slot(material.shader, SHADER_LOC_MAP_PREFILTER));
  HEADER(SHADER_LOC_MAP_BRDF, shader_slot(material.shader, SHADER_LOC_MAP_BRDF));
  HEADER(SHADER_LOC_VERTEX_BONEIDS,
         shader_slot(material.shader, SHADER_LOC_VERTEX_BONEIDS));
  HEADER(SHADER_LOC_VERTEX_BONEWEIGHTS,
         shader_slot(material.shader, SHADER_LOC_VERTEX_BONEWEIGHTS));
  HEADER(SHADER_LOC_MATRIX_BONETRANSFORMS,
         shader_slot(material.shader, SHADER_LOC_MATRIX_BONETRANSFORMS));
  HEADER(SHADER_LOC_VERTEX_INSTANCETRANSFORM,
         shader_slot(material.shader, SHADER_LOC_VERTEX_INSTANCETRANSFORM));
  HEADER(SHADER_LOC_MAP_DIFFUSE, shader_slot(material.shader, SHADER_LOC_MAP_DIFFUSE));
  HEADER(SHADER_LOC_MAP_SPECULAR,
         shader_slot(material.shader, SHADER_LOC_MAP_SPECULAR));
  UnloadMaterial(material);
}

static int config_flag(ConfigFlags flag) {
  SetConfigFlags(flag);
  return flag * 2 + IsWindowState(flag);
}

static void header_flags(void) {
  HEADER(ConfigFlags, config_flag((ConfigFlags)FLAG_VSYNC_HINT));
  HEADER(FLAG_VSYNC_HINT, config_flag(FLAG_VSYNC_HINT));
  HEADER(FLAG_FULLSCREEN_MODE, config_flag(FLAG_FULLSCREEN_MODE));
  HEADER(FLAG_WINDOW_RESIZABLE, config_flag(FLAG_WINDOW_RESIZABLE));
  HEADER(FLAG_WINDOW_UNDECORATED, config_flag(FLAG_WINDOW_UNDECORATED));
  HEADER(FLAG_WINDOW_HIDDEN, config_flag(FLAG_WINDOW_HIDDEN));
  HEADER(FLAG_WINDOW_MINIMIZED, config_flag(FLAG_WINDOW_MINIMIZED));
  HEADER(FLAG_WINDOW_MAXIMIZED, config_flag(FLAG_WINDOW_MAXIMIZED));
  HEADER(FLAG_WINDOW_UNFOCUSED, config_flag(FLAG_WINDOW_UNFOCUSED));
  HEADER(FLAG_WINDOW_TOPMOST, config_flag(FLAG_WINDOW_TOPMOST));
  HEADER(FLAG_WINDOW_ALWAYS_RUN, config_flag(FLAG_WINDOW_ALWAYS_RUN));
  HEADER(FLAG_WINDOW_TRANSPARENT, config_flag(FLAG_WINDOW_TRANSPARENT));
  HEADER(FLAG_WINDOW_HIGHDPI, config_flag(FLAG_WINDOW_HIGHDPI));
  HEADER(FLAG_WINDOW_MOUSE_PASSTHROUGH, config_flag(FLAG_WINDOW_MOUSE_PASSTHROUGH));
  HEADER(FLAG_BORDERLESS_WINDOWED_MODE, config_flag(FLAG_BORDERLESS_WINDOWED_MODE));
  HEADER(FLAG_MSAA_4X_HINT, config_flag(FLAG_MSAA_4X_HINT));
  HEADER(FLAG_INTERLACED_HINT, config_flag(FLAG_INTERLACED_HINT));
}

// Read the actual rendered patch. Weight colors by position to distinguish an
// incorrectly stretched edge from an equally sized region on the opposite edge.
static int patch_sample(RenderTexture buffer, Texture texture, NPatchInfo patch) {
  BeginTextureMode(buffer);
  ClearBackground(BLANK);
  DrawTextureNPatch(texture, patch, (Rectangle){0, 0, 16, 14}, (Vector2){0}, 0, WHITE);
  EndTextureMode();
  Image image = LoadImageFromTexture(buffer.texture);
  int sum = 0;
  for (int y = 0; y < image.height; y++) {
    for (int x = 0; x < image.width; x++) {
      Color c = GetImageColor(image, x, y);
      sum += (x + 1) * c.r + (y + 1) * c.b + c.a;
    }
  }
  UnloadImage(image);
  return sum;
}

static int patch_layout(RenderTexture buffer, Texture texture, NPatchLayout layout) {
  NPatchInfo patch = {{0, 0, 8, 8}, 2, 2, 2, 2, layout};
  return patch_sample(buffer, texture, patch);
}

static void header_patches(void) {
  Image grid = GenImageChecked(8, 8, 2, 2, RED, BLUE);
  Texture texture = LoadTextureFromImage(grid);
  RenderTexture buffer = LoadRenderTexture(16, 14);
  NPatchInfo patch = {{0, 0, 8, 8}, 2, 2, 2, 2, NPATCH_NINE_PATCH};
  HEADER(NPatchInfo, patch_sample(buffer, texture, patch));
  patch.source.x = 2;
  patch.source.width = 6;
  HEADER(NPatchInfo.source, patch_sample(buffer, texture, patch));
  patch.left = 1;
  HEADER(NPatchInfo.left, patch_sample(buffer, texture, patch));
  patch.top = 1;
  HEADER(NPatchInfo.top, patch_sample(buffer, texture, patch));
  patch.right = 1;
  HEADER(NPatchInfo.right, patch_sample(buffer, texture, patch));
  patch.bottom = 1;
  HEADER(NPatchInfo.bottom, patch_sample(buffer, texture, patch));
  patch.layout = NPATCH_THREE_PATCH_VERTICAL;
  HEADER(NPatchInfo.layout, patch_sample(buffer, texture, patch));
  HEADER(NPatchLayout, patch_layout(buffer, texture, (NPatchLayout)patch.layout));
  HEADER(NPATCH_NINE_PATCH, patch_layout(buffer, texture, NPATCH_NINE_PATCH));
  HEADER(NPATCH_THREE_PATCH_HORIZONTAL,
         patch_layout(buffer, texture, NPATCH_THREE_PATCH_HORIZONTAL));
  HEADER(NPATCH_THREE_PATCH_VERTICAL,
         patch_layout(buffer, texture, NPATCH_THREE_PATCH_VERTICAL));
  UnloadRenderTexture(buffer);
  UnloadTexture(texture);
  UnloadImage(grid);
}

// The three code paths rasterize the same outline into antialiased, bitmap
// and signed-distance glyph images. Preserve their distinct byte digests.
static void header_glyphs(const int *digests) {
  FontType type = FONT_SDF;
  HEADER(FontType, digests[type] - digests[FONT_DEFAULT]);
  HEADER(FONT_DEFAULT, digests[FONT_DEFAULT]);
  HEADER(FONT_BITMAP, digests[FONT_BITMAP]);
  HEADER(FONT_SDF, digests[FONT_SDF]);
}

// Use the same recorded pointer motion and zoom for each camera. Orbit speed
// depends on frame time, but its distance from the target only depends on zoom.
static int camera_change(CameraMode mode) {
  Camera camera = {{0, 0, 5}, {0, 0, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
  UpdateCamera(&camera, mode);
  Vector3 p = camera.position, t = camera.target;
  float x = p.x - t.x, y = p.y - t.y, z = p.z - t.z;
  int distance = scaled(sqrt(x * x + y * y + z * z));
  if (mode == CAMERA_ORBITAL) {
    return distance;
  }
  return distance + scaled(3 * p.x + 7 * p.y + 11 * t.x + 13 * t.y);
}

static void header_camera_modes(void) {
  event(8, 0, 2, 0);
  HEADER(CameraMode, camera_change((CameraMode)CAMERA_THIRD_PERSON));
  HEADER(CAMERA_CUSTOM, camera_change(CAMERA_CUSTOM));
  HEADER(CAMERA_FREE, camera_change(CAMERA_FREE));
  HEADER(CAMERA_ORBITAL, camera_change(CAMERA_ORBITAL));
  HEADER(CAMERA_FIRST_PERSON, camera_change(CAMERA_FIRST_PERSON));
  HEADER(CAMERA_THIRD_PERSON, camera_change(CAMERA_THIRD_PERSON));
}

// Verify the separate lifetime of every optional mesh stream, including
// animation data a model may allocate after the original mesh upload.
static void header_mesh_streams(void) {
  Mesh m = GenMeshPlane(2, 2, 1, 1);
  m.texcoords2 = MemAlloc(2 * m.vertexCount * sizeof(float));
  m.colors = MemAlloc(4 * m.vertexCount);
  m.boneIndices = MemAlloc(4 * m.vertexCount);
  m.boneWeights = MemAlloc(4 * m.vertexCount * sizeof(float));
  m.animVertices = MemAlloc(3 * m.vertexCount * sizeof(float));
  m.animNormals = MemAlloc(3 * m.vertexCount * sizeof(float));
  watch(m.texcoords2);
  watch(m.colors);
  watch(m.boneIndices);
  watch(m.boneWeights);
  watch(m.animVertices);
  watch(m.animNormals);
  UnloadMesh(m);
  int mask = release_mask();
  HEADER(Mesh.texcoords2, mask & 1);
  HEADER(Mesh.colors, mask & 2);
  HEADER(Mesh.boneIndices, mask & 4);
  HEADER(Mesh.boneWeights, mask & 8);
  HEADER(Mesh.animVertices, mask & 16);
  HEADER(Mesh.animNormals, mask & 32);
}

// Use arrays so an incorrect element stride, sign or lane count changes the
// pixel. Convert explicitly in GLSL, keeping all arithmetic in floating point.
static int uniform_pixel(ShaderUniformDataType type, const char *declaration,
                         const char *expression) {
  const char *source =
      TextFormat("#version 330\nuniform %s weights[2]; out vec4 result;\n"
                 "void main() { float level = %s; "
                 "result = vec4((level + 64.0) / 255.0, 0.0, 0.0, 1.0); }",
                 declaration, expression);
  Shader shader = LoadShaderFromMemory(NULL, source);
  int loc = GetShaderLocation(shader, "weights");
  if (!IsShaderValid(shader) || loc < 0) {
    abort();
  }
  float f[] = {2.5f, 3.5f, 5.5f, 7.5f, 9.5f, 11.5f, 13.5f, 15.5f};
  int i[] = {-1, -3, -5, -7, -8, -10, -11, -12};
  unsigned int u[] = {1, 4, 5, 8, 9, 11, 13, 15};
  if (type == SHADER_UNIFORM_UINT) {
    u[1] = 0x80000000u;
  }
  if (type <= SHADER_UNIFORM_VEC4) {
    SetShaderValueV(shader, loc, f, type, 2);
  } else if (type <= SHADER_UNIFORM_IVEC4) {
    SetShaderValueV(shader, loc, i, type, 2);
  } else {
    SetShaderValueV(shader, loc, u, type, 2);
  }
  RenderTexture dst = LoadRenderTexture(2, 2);
  BeginTextureMode(dst);
  ClearBackground(BLANK);
  BeginShaderMode(shader);
  DrawRectangle(0, 0, 2, 2, WHITE);
  EndShaderMode();
  EndTextureMode();
  Image pixels = LoadImageFromTexture(dst.texture);
  Color color = GetImageColor(pixels, 0, 0);
  UnloadImage(pixels);
  UnloadRenderTexture(dst);
  UnloadShader(shader);
  return color.r + 256 * color.a;
}

static void header_uniforms(void) {
  const char *single = "float(weights[0]) + float(weights[1])";
  const char *pair = "dot(vec2(weights[0]) + vec2(weights[1]), vec2(1.0,2.0))";
  const char *triple = "dot(vec3(weights[0]) + vec3(weights[1]), vec3(1.0,2.0,1.0))";
  const char *quad = "dot(vec4(weights[0]) + vec4(weights[1]), vec4(1.0))";
  HEADER(ShaderUniformDataType,
         uniform_pixel((ShaderUniformDataType)SHADER_UNIFORM_IVEC3, "ivec3",
                       "float(weights[0].y) - float(weights[1].x)"));
  HEADER(SHADER_UNIFORM_FLOAT, uniform_pixel(SHADER_UNIFORM_FLOAT, "float", single));
  HEADER(SHADER_UNIFORM_VEC2, uniform_pixel(SHADER_UNIFORM_VEC2, "vec2", pair));
  HEADER(SHADER_UNIFORM_VEC3, uniform_pixel(SHADER_UNIFORM_VEC3, "vec3", triple));
  HEADER(SHADER_UNIFORM_VEC4, uniform_pixel(SHADER_UNIFORM_VEC4, "vec4", quad));
  HEADER(SHADER_UNIFORM_INT, uniform_pixel(SHADER_UNIFORM_INT, "int", single));
  HEADER(SHADER_UNIFORM_IVEC2, uniform_pixel(SHADER_UNIFORM_IVEC2, "ivec2", pair));
  HEADER(SHADER_UNIFORM_IVEC3, uniform_pixel(SHADER_UNIFORM_IVEC3, "ivec3", triple));
  HEADER(SHADER_UNIFORM_IVEC4, uniform_pixel(SHADER_UNIFORM_IVEC4, "ivec4", quad));
  HEADER(SHADER_UNIFORM_UINT,
         uniform_pixel(SHADER_UNIFORM_UINT, "uint",
                       "float(weights[0]) + float(weights[1]) / 33554432.0"));
  HEADER(SHADER_UNIFORM_UIVEC2, uniform_pixel(SHADER_UNIFORM_UIVEC2, "uvec2", pair));
  HEADER(SHADER_UNIFORM_UIVEC3, uniform_pixel(SHADER_UNIFORM_UIVEC3, "uvec3", triple));
  HEADER(SHADER_UNIFORM_UIVEC4, uniform_pixel(SHADER_UNIFORM_UIVEC4, "uvec4", quad));
}

static int blend_pixel(BlendMode mode, Color background, Color foreground) {
  RenderTexture buffer = LoadRenderTexture(3, 3);
  BeginTextureMode(buffer);
  ClearBackground(background);
  BeginBlendMode(mode);
  DrawRectangle(0, 0, 3, 3, foreground);
  EndBlendMode();
  EndTextureMode();
  Image image = LoadImageFromTexture(buffer.texture);
  Color color = GetImageColor(image, 1, 1);
  UnloadImage(image);
  UnloadRenderTexture(buffer);
  return ColorToInt(color);
}

static void header_blends(void) {
  Color a = {60, 120, 210, 170}, b = {180, 90, 30, 85};
  HEADER(BlendMode, blend_pixel((BlendMode)BLEND_ALPHA, b, a));
  HEADER(BLEND_ALPHA, blend_pixel(BLEND_ALPHA, a, b));
  HEADER(BLEND_ADDITIVE, blend_pixel(BLEND_ADDITIVE, a, b));
  HEADER(BLEND_MULTIPLIED, blend_pixel(BLEND_MULTIPLIED, a, b));
  HEADER(BLEND_ADD_COLORS, blend_pixel(BLEND_ADD_COLORS, a, b));
  HEADER(BLEND_SUBTRACT_COLORS, blend_pixel(BLEND_SUBTRACT_COLORS, a, b));
  HEADER(BLEND_ALPHA_PREMULTIPLY, blend_pixel(BLEND_ALPHA_PREMULTIPLY, a, b));
  rlSetBlendFactors(RL_DST_ALPHA, RL_ONE, RL_FUNC_REVERSE_SUBTRACT);
  HEADER(BLEND_CUSTOM, blend_pixel(BLEND_CUSTOM, a, b));
  rlSetBlendFactorsSeparate(RL_ONE_MINUS_DST_ALPHA, RL_ONE, RL_ONE, RL_ONE, RL_FUNC_ADD,
                            RL_MIN);
  HEADER(BLEND_CUSTOM_SEPARATE, blend_pixel(BLEND_CUSTOM_SEPARATE, a, b));
}

static int sampler_row(Texture texture, TextureWrap wrap, TextureFilter filter,
                       Rectangle source, int width) {
  SetTextureFilter(texture, filter);
  SetTextureWrap(texture, wrap);
  RenderTexture buffer = LoadRenderTexture(width, 1);
  BeginTextureMode(buffer);
  ClearBackground(BLANK);
  DrawTexturePro(texture, source, (Rectangle){0, 0, width, 1}, (Vector2){0}, 0, WHITE);
  EndTextureMode();
  Image image = LoadImageFromTexture(buffer.texture);
  int digest = 0;
  for (int x = 0; x < width; x++) {
    Color pixel = GetImageColor(image, x, 0);
    digest = (31 * digest + pixel.r + pixel.a * 256) % 10000019;
  }
  UnloadImage(image);
  UnloadRenderTexture(buffer);
  return digest;
}

static void header_samplers(void) {
  Color strip[] = {{0, 0, 0, 255}, {64, 0, 0, 255}, {128, 0, 0, 255}, {224, 0, 0, 255}};
  Texture t =
      LoadTextureFromImage((Image){strip, 4, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
  Rectangle span = {-3, 0, 12, 1}, full = {0, 0, 4, 1};
  HEADER(TextureWrap, sampler_row(t, (TextureWrap)TEXTURE_WRAP_REPEAT,
                                  TEXTURE_FILTER_POINT, (Rectangle){-1, 0, 6, 1}, 6));
  HEADER(TEXTURE_WRAP_REPEAT,
         sampler_row(t, TEXTURE_WRAP_REPEAT, TEXTURE_FILTER_POINT, span, 12));
  HEADER(TEXTURE_WRAP_CLAMP,
         sampler_row(t, TEXTURE_WRAP_CLAMP, TEXTURE_FILTER_POINT, span, 12));
  HEADER(TEXTURE_WRAP_MIRROR_REPEAT,
         sampler_row(t, TEXTURE_WRAP_MIRROR_REPEAT, TEXTURE_FILTER_POINT, span, 12));
  HEADER(TEXTURE_WRAP_MIRROR_CLAMP,
         sampler_row(t, TEXTURE_WRAP_MIRROR_CLAMP, TEXTURE_FILTER_POINT, span, 12));
  HEADER(TextureFilter, sampler_row(t, TEXTURE_WRAP_REPEAT,
                                    (TextureFilter)TEXTURE_FILTER_BILINEAR, full, 8));
  HEADER(TEXTURE_FILTER_POINT,
         sampler_row(t, TEXTURE_WRAP_CLAMP, TEXTURE_FILTER_POINT, full, 8));
  HEADER(TEXTURE_FILTER_BILINEAR,
         sampler_row(t, TEXTURE_WRAP_CLAMP, TEXTURE_FILTER_BILINEAR, full, 8));
  GenTextureMipmaps(&t);
  HEADER(TEXTURE_FILTER_TRILINEAR,
         sampler_row(t, TEXTURE_WRAP_CLAMP, TEXTURE_FILTER_TRILINEAR, full, 2));
  UnloadTexture(t);
}

// Bind two extra textures to separate units, then redirect the sampler to
// each unit, including the base texture, before submitting the draw.
static int sampler_units(ShaderUniformDataType type) {
  Color colors[] = {{11, 22, 33, 255}, {44, 55, 66, 255}, {77, 88, 99, 255}};
  Texture tex[3];
  for (int i = 0; i < 3; i++) {
    tex[i] = LoadTextureFromImage(
        (Image){colors + i, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
  }
  Shader shader = LoadShaderFromMemory(
      NULL, "#version 330\nin vec2 fragTexCoord; out vec4 result;\n"
            "uniform sampler2D layer;\nvoid main() { "
            "result=texture(layer,fragTexCoord); }\n");
  int loc = GetShaderLocation(shader, "layer");
  if (!IsShaderValid(shader) || loc < 0) {
    abort();
  }
  RenderTexture dst = LoadRenderTexture(1, 1);
  int result = 0;
  for (int unit = 0; unit < 3; unit++) {
    BeginTextureMode(dst);
    ClearBackground(BLACK);
    BeginShaderMode(shader);
    SetShaderValueTexture(shader, loc, tex[1]);
    SetShaderValueTexture(shader, loc, tex[2]);
    SetShaderValue(shader, loc, &unit, type);
    DrawTexture(tex[0], 0, 0, WHITE);
    EndShaderMode();
    EndTextureMode();
    Image image = LoadImageFromTexture(dst.texture);
    result = result * 256 + GetImageColor(image, 0, 0).r;
    UnloadImage(image);
  }
  UnloadRenderTexture(dst);
  UnloadShader(shader);
  for (int i = 0; i < 3; i++) {
    UnloadTexture(tex[i]);
  }
  return result;
}

// Resolve the animated joint by name, follow its parent to the root, and
// observe both the world-space transforms and the skinned triangle.
static void header_rig(Model model, ModelAnimation clip) {
  ModelSkeleton skeleton = model.skeleton;
  if (!IsModelValid(model) || model.meshCount != 1 || !skeleton.bones ||
      skeleton.boneCount != 2 || !IsModelAnimationValid(model, clip)) {
    abort();
  }
  UpdateModelAnimation(model, clip, 1);
  Mesh mesh = model.meshes[0];
  if (!mesh.animVertices || !mesh.boneIndices || mesh.vertexCount != 3) {
    abort();
  }
  int child = -1;
  for (int i = 0; i < 2; i++) {
    if (TextIsEqual(skeleton.bones[i].name, "child")) {
      child = i;
    }
  }
  if (child < 0) {
    abort();
  }
  BoneInfo joint = skeleton.bones[child];
  if (joint.parent < 0 || joint.parent >= 2) {
    abort();
  }
  HEADER(BoneInfo, scaled(model.currentPose[child].translation.y -
                          model.currentPose[joint.parent].translation.y));
  HEADER(BoneInfo.name, TextIsEqual(skeleton.bones[joint.parent].name, "root"));
  HEADER(BoneInfo.parent, scaled(model.boneMatrices[joint.parent].m12));
  HEADER(ModelSkeleton.bones, skeleton.bones[mesh.boneIndices[8]].parent);
  // The 6.2 IQM loader only fills the count on the model skeleton.
  HEADER(Mesh.boneCount, mesh.boneCount);
  if (scaled(mesh.animVertices[0]) != 2000 || scaled(mesh.animVertices[6]) != 4000 ||
      scaled(mesh.animVertices[7]) != 5000) {
    abort();
  }
}

static int attribute_pixel(Mesh mesh, Material material, Matrix identity, Camera camera,
                           int slot, ShaderAttributeDataType type, int count) {
  float v[] = {0.2f, 0.4f, 0.6f, 0.8f};
  RenderTexture buffer = LoadRenderTexture(24, 24);
  BeginTextureMode(buffer);
  ClearBackground(BLANK);
  BeginMode3D(camera);
  rlSetVertexAttributeDefault(slot, v, type, count);
  DrawMesh(mesh, material, identity);
  EndMode3D();
  EndTextureMode();
  Image image = LoadImageFromTexture(buffer.texture);
  Color pixel = GetImageColor(image, 12, 12);
  UnloadImage(image);
  UnloadRenderTexture(buffer);
  return ColorToInt(pixel);
}

static void header_attributes(Mesh mesh, Material material, Matrix identity,
                              Camera camera, int slot) {
  HEADER(ShaderAttributeDataType,
         attribute_pixel(mesh, material, identity, camera, slot,
                         (ShaderAttributeDataType)SHADER_ATTRIB_VEC3, 3));
  HEADER(SHADER_ATTRIB_FLOAT, attribute_pixel(mesh, material, identity, camera, slot,
                                              SHADER_ATTRIB_FLOAT, 1));
  HEADER(SHADER_ATTRIB_VEC2, attribute_pixel(mesh, material, identity, camera, slot,
                                             SHADER_ATTRIB_VEC2, 2));
  HEADER(SHADER_ATTRIB_VEC3, attribute_pixel(mesh, material, identity, camera, slot,
                                             SHADER_ATTRIB_VEC3, 3));
  HEADER(SHADER_ATTRIB_VEC4, attribute_pixel(mesh, material, identity, camera, slot,
                                             SHADER_ATTRIB_VEC4, 4));
  float white[] = {1, 1, 1, 1};
  rlSetVertexAttributeDefault(slot, white, SHADER_ATTRIB_VEC4, 4);
}

// Collapse the red and green stripes along different axes. Once the ratio
// exceeds the filter limit even the stripes on the short axis disappear.
static int anisotropic_pixels(TextureFilter filter) {
  Image source = GenImageColor(32, 32, BLACK);
  for (int y = 0; y < 32; y++) {
    for (int x = 0; x < 32; x++) {
      ImageDrawPixel(&source, x, y, (Color){240 * (x % 2), 240 * (y % 2), 0, 255});
    }
  }
  Texture tex = LoadTextureFromImage(source);
  UnloadImage(source);
  GenTextureMipmaps(&tex);
  SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
  SetTextureFilter(tex, filter);
  int digest = 0;
  for (int ratio = 4; ratio <= 16; ratio *= 2) {
    for (int axis = 0; axis < 2; axis++) {
      int width = axis ? 32 : 32 / ratio, height = axis ? 32 / ratio : 32;
      RenderTexture buffer = LoadRenderTexture(width, height);
      BeginTextureMode(buffer);
      ClearBackground(BLANK);
      DrawTexturePro(tex, (Rectangle){0, 0, 32, 32}, (Rectangle){0, 0, width, height},
                     (Vector2){0}, 0, WHITE);
      EndTextureMode();
      Image pixels = LoadImageFromTexture(buffer.texture);
      for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
          Color p = GetImageColor(pixels, x, y);
          digest = (digest * 31 + p.r * 256 + p.g) % 10000019;
          digest = (digest * 31 + p.b * 256 + p.a) % 10000019;
        }
      }
      UnloadImage(pixels);
      UnloadRenderTexture(buffer);
    }
  }
  UnloadTexture(tex);
  return digest;
}

// Raylib supplies these coefficients to the application distortion shader.
// Apply the radial correction separately to the red and blue texture reads.
static int chroma_pixels(VrDeviceInfo headset) {
  Shader shader = LoadShaderFromMemory(
      NULL,
      "#version 330\nin vec2 fragTexCoord; out vec4 pixel;\n"
      "uniform vec4 chroma; uniform sampler2D texture0;\n"
      "void main(){ vec2 delta=fragTexCoord-vec2(0.5); float r2=dot(delta,delta);\n"
      "vec2 red=vec2(0.5)+delta*(chroma.x+chroma.y*r2);\n"
      "vec2 blue=vec2(0.5)+delta*(chroma.z+chroma.w*r2);\n"
      "pixel=vec4(texture(texture0,red).r,texture(texture0,fragTexCoord).g,texture("
      "texture0,blue).b,1.0); }\n");
  int loc = GetShaderLocation(shader, "chroma");
  if (!IsShaderValid(shader) || loc < 0) {
    abort();
  }
  SetShaderValue(shader, loc, headset.chromaAbCorrection, SHADER_UNIFORM_VEC4);
  Image source = GenImageColor(16, 1, BLACK);
  for (int i = 0; i < 16; i++) {
    ImageDrawPixel(&source, i, 0, (Color){15 * i, 11 * i, 13 * i, 255});
  }
  Texture tex = LoadTextureFromImage(source);
  UnloadImage(source);
  SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);
  RenderTexture dst = LoadRenderTexture(16, 1);
  BeginTextureMode(dst);
  ClearBackground(BLANK);
  BeginShaderMode(shader);
  DrawTexture(tex, 0, 0, WHITE);
  EndShaderMode();
  EndTextureMode();
  Image pixels = LoadImageFromTexture(dst.texture);
  int digest = 0;
  for (int i = 0; i < 16; i++) {
    Color p = GetImageColor(pixels, i, 0);
    digest = (digest * 31 + p.r * 65536 + p.g * 256 + p.b) % 10000019;
  }
  UnloadImage(pixels);
  UnloadRenderTexture(dst);
  UnloadTexture(tex);
  UnloadShader(shader);
  return digest;
}

static void header_filtering(void) {
  HEADER(TEXTURE_FILTER_ANISOTROPIC_4X,
         anisotropic_pixels(TEXTURE_FILTER_ANISOTROPIC_4X));
  HEADER(TEXTURE_FILTER_ANISOTROPIC_8X,
         anisotropic_pixels(TEXTURE_FILTER_ANISOTROPIC_8X));
  HEADER(TEXTURE_FILTER_ANISOTROPIC_16X,
         anisotropic_pixels(TEXTURE_FILTER_ANISOTROPIC_16X));
  VrDeviceInfo headset = {2160,
                          1200,
                          0.133f,
                          0.074f,
                          0.041f,
                          0.064f,
                          0.065f,
                          {1, 0.22f, 0.24f, 0},
                          {0.95f, -1.2f, 1.05f, 1.5f}};
  HEADER(VrDeviceInfo.chromaAbCorrection, chroma_pixels(headset));
}
