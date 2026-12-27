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
