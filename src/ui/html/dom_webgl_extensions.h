/* WebGL extensions. A page sees one only when the GLES driver has the named
 * extension; an empty driver name is a part of every GLES 3 context. Its limits
 * and formats apply after getExtension enabled it. */
enum {
  WX_INSTANCED,
  WX_MINMAX,
  WX_COLOR_FLOAT,
  WX_COLOR_HALF,
  WX_FLOAT_BLEND,
  WX_SRGB,
  WX_BPTC,
  WX_RGTC,
  WX_ANISOTROPY,
  WX_NORM16,
  WX_INDEXED,
  WX_INDEX_UINT,
  WX_RENDER_MIPMAP,
  WX_DERIVATIVES,
  WX_FLOAT,
  WX_FLOAT_LINEAR,
  WX_HALF,
  WX_HALF_LINEAR,
  WX_VERTEX_ARRAY,
  WX_MULTIVIEW,
  WX_RENDER_FLOAT,
  WX_ASTC,
  WX_ETC,
  WX_ETC1,
  WX_S3TC,
  WX_S3TC_SRGB,
  WX_RENDERER,
  WX_SHADERS,
  WX_DEPTH,
  WX_DRAW,
  WX_LOSE,
  WX_MULTI,
  WX_COUNT
};

/* first and second say which WebGL versions have the extension. Constants are
 * written as NAME=hexadecimal value. */
enum { WX_FIRST = 1, WX_SECOND = 2 };

static const struct {
  const char *name;
  int versions;
  const char *driver, *constants;
} webgl_extensions[] = {
    [WX_INSTANCED] = {"ANGLE_instanced_arrays", 1, "",
                      "VERTEX_ATTRIB_ARRAY_DIVISOR_ANGLE=88FE"},
    [WX_MINMAX] = {"EXT_blend_minmax", 1, "", "MIN_EXT=8007 MAX_EXT=8008"},
    [WX_COLOR_FLOAT] = {"EXT_color_buffer_float", 2, "GL_EXT_color_buffer_float", ""},
    [WX_COLOR_HALF] = {"EXT_color_buffer_half_float", 3,
                       "GL_EXT_color_buffer_half_float",
                       "RGBA16F_EXT=881A RGB16F_EXT=881B "
                       "FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT=8211 "
                       "UNSIGNED_NORMALIZED_EXT=8C17"},
    [WX_FLOAT_BLEND] = {"EXT_float_blend", 3, "GL_EXT_float_blend", ""},
    [WX_SRGB] = {"EXT_sRGB", 1, "",
                 "SRGB_EXT=8C40 SRGB_ALPHA_EXT=8C42 SRGB8_ALPHA8_EXT=8C43 "
                 "FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING_EXT=8210"},
    [WX_BPTC] = {"EXT_texture_compression_bptc", 3, "GL_EXT_texture_compression_bptc",
                 "COMPRESSED_RGBA_BPTC_UNORM_EXT=8E8C "
                 "COMPRESSED_SRGB_ALPHA_BPTC_UNORM_EXT=8E8D "
                 "COMPRESSED_RGB_BPTC_SIGNED_FLOAT_EXT=8E8E "
                 "COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT_EXT=8E8F"},
    [WX_RGTC] = {"EXT_texture_compression_rgtc", 3, "GL_EXT_texture_compression_rgtc",
                 "COMPRESSED_RED_RGTC1_EXT=8DBB COMPRESSED_SIGNED_RED_RGTC1_EXT=8DBC "
                 "COMPRESSED_RED_GREEN_RGTC2_EXT=8DBD "
                 "COMPRESSED_SIGNED_RED_GREEN_RGTC2_EXT=8DBE"},
    [WX_ANISOTROPY] =
        {"EXT_texture_filter_anisotropic", 3, "GL_EXT_texture_filter_anisotropic",
         "TEXTURE_MAX_ANISOTROPY_EXT=84FE MAX_TEXTURE_MAX_ANISOTROPY_EXT=84FF"},
    [WX_NORM16] = {"EXT_texture_norm16", 2, "GL_EXT_texture_norm16",
                   "R16_EXT=822A R16_SNORM_EXT=8F98 RG16_EXT=822C RG16_SNORM_EXT=8F99 "
                   "RGB16_EXT=8054 RGB16_SNORM_EXT=8F9A RGBA16_EXT=805B "
                   "RGBA16_SNORM_EXT=8F9B"},
    [WX_INDEXED] = {"OES_draw_buffers_indexed", 2, "GL_OES_draw_buffers_indexed", ""},
    [WX_INDEX_UINT] = {"OES_element_index_uint", 1, "", ""},
    [WX_RENDER_MIPMAP] = {"OES_fbo_render_mipmap", 1, "", ""},
    [WX_DERIVATIVES] = {"OES_standard_derivatives", 1, "",
                        "FRAGMENT_SHADER_DERIVATIVE_HINT_OES=8B8B"},
    [WX_FLOAT] = {"OES_texture_float", 1, "GL_OES_texture_float", ""},
    [WX_FLOAT_LINEAR] = {"OES_texture_float_linear", 3, "GL_OES_texture_float_linear",
                         ""},
    [WX_HALF] = {"OES_texture_half_float", 1, "GL_OES_texture_half_float",
                 "HALF_FLOAT_OES=8D61"},
    [WX_HALF_LINEAR] = {"OES_texture_half_float_linear", 1,
                        "GL_OES_texture_half_float_linear", ""},
    [WX_VERTEX_ARRAY] = {"OES_vertex_array_object", 1, "",
                         "VERTEX_ARRAY_BINDING_OES=85B5"},
    [WX_MULTIVIEW] =
        {"OVR_multiview2", 2, "GL_OVR_multiview2",
         "FRAMEBUFFER_ATTACHMENT_TEXTURE_NUM_VIEWS_OVR=9630 MAX_VIEWS_OVR=9631 "
         "FRAMEBUFFER_ATTACHMENT_TEXTURE_BASE_VIEW_INDEX_OVR=9632 "
         "FRAMEBUFFER_INCOMPLETE_VIEW_TARGETS_OVR=9633"},
    [WX_RENDER_FLOAT] =
        {"WEBGL_color_buffer_float", 1, "GL_EXT_color_buffer_float",
         "RGBA32F_EXT=8814 FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT=8211 "
         "UNSIGNED_NORMALIZED_EXT=8C17"},
    [WX_ASTC] = {"WEBGL_compressed_texture_astc", 3,
                 "GL_KHR_texture_compression_astc_ldr",
                 "COMPRESSED_RGBA_ASTC_4x4_KHR=93B0 COMPRESSED_RGBA_ASTC_5x4_KHR=93B1 "
                 "COMPRESSED_RGBA_ASTC_5x5_KHR=93B2 COMPRESSED_RGBA_ASTC_6x5_KHR=93B3 "
                 "COMPRESSED_RGBA_ASTC_6x6_KHR=93B4 COMPRESSED_RGBA_ASTC_8x5_KHR=93B5 "
                 "COMPRESSED_RGBA_ASTC_8x6_KHR=93B6 COMPRESSED_RGBA_ASTC_8x8_KHR=93B7 "
                 "COMPRESSED_RGBA_ASTC_10x5_KHR=93B8 "
                 "COMPRESSED_RGBA_ASTC_10x6_KHR=93B9 "
                 "COMPRESSED_RGBA_ASTC_10x8_KHR=93BA "
                 "COMPRESSED_RGBA_ASTC_10x10_KHR=93BB "
                 "COMPRESSED_RGBA_ASTC_12x10_KHR=93BC "
                 "COMPRESSED_RGBA_ASTC_12x12_KHR=93BD "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_4x4_KHR=93D0 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_5x4_KHR=93D1 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_5x5_KHR=93D2 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_6x5_KHR=93D3 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_6x6_KHR=93D4 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_8x5_KHR=93D5 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_8x6_KHR=93D6 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_8x8_KHR=93D7 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_10x5_KHR=93D8 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_10x6_KHR=93D9 "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_10x8_KHR=93DA "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_10x10_KHR=93DB "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_12x10_KHR=93DC "
                 "COMPRESSED_SRGB8_ALPHA8_ASTC_12x12_KHR=93DD"},
    [WX_ETC] = {"WEBGL_compressed_texture_etc", 3, "",
                "COMPRESSED_R11_EAC=9270 COMPRESSED_SIGNED_R11_EAC=9271 "
                "COMPRESSED_RG11_EAC=9272 COMPRESSED_SIGNED_RG11_EAC=9273 "
                "COMPRESSED_RGB8_ETC2=9274 COMPRESSED_SRGB8_ETC2=9275 "
                "COMPRESSED_RGB8_PUNCHTHROUGH_ALPHA1_ETC2=9276 "
                "COMPRESSED_SRGB8_PUNCHTHROUGH_ALPHA1_ETC2=9277 "
                "COMPRESSED_RGBA8_ETC2_EAC=9278 COMPRESSED_SRGB8_ALPHA8_ETC2_EAC=9279"},
    [WX_ETC1] = {"WEBGL_compressed_texture_etc1", 3,
                 "GL_OES_compressed_ETC1_RGB8_texture",
                 "COMPRESSED_RGB_ETC1_WEBGL=8D64"},
    [WX_S3TC] = {"WEBGL_compressed_texture_s3tc", 3, "GL_EXT_texture_compression_s3tc",
                 "COMPRESSED_RGB_S3TC_DXT1_EXT=83F0 COMPRESSED_RGBA_S3TC_DXT1_EXT=83F1 "
                 "COMPRESSED_RGBA_S3TC_DXT3_EXT=83F2 "
                 "COMPRESSED_RGBA_S3TC_DXT5_EXT=83F3"},
    [WX_S3TC_SRGB] = {"WEBGL_compressed_texture_s3tc_srgb", 3,
                      "GL_EXT_texture_compression_s3tc_srgb",
                      "COMPRESSED_SRGB_S3TC_DXT1_EXT=8C4C "
                      "COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT=8C4D "
                      "COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT=8C4E "
                      "COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT=8C4F"},
    [WX_RENDERER] = {"WEBGL_debug_renderer_info", 3, "",
                     "UNMASKED_VENDOR_WEBGL=9245 UNMASKED_RENDERER_WEBGL=9246"},
    [WX_SHADERS] = {"WEBGL_debug_shaders", 3, "", ""},
    [WX_DEPTH] = {"WEBGL_depth_texture", 1, "", "UNSIGNED_INT_24_8_WEBGL=84FA"},
    [WX_DRAW] = {"WEBGL_draw_buffers", 1, "",
                 "COLOR_ATTACHMENT0_WEBGL=8CE0 COLOR_ATTACHMENT1_WEBGL=8CE1 "
                 "COLOR_ATTACHMENT2_WEBGL=8CE2 COLOR_ATTACHMENT3_WEBGL=8CE3 "
                 "COLOR_ATTACHMENT4_WEBGL=8CE4 COLOR_ATTACHMENT5_WEBGL=8CE5 "
                 "COLOR_ATTACHMENT6_WEBGL=8CE6 COLOR_ATTACHMENT7_WEBGL=8CE7 "
                 "COLOR_ATTACHMENT8_WEBGL=8CE8 COLOR_ATTACHMENT9_WEBGL=8CE9 "
                 "COLOR_ATTACHMENT10_WEBGL=8CEA COLOR_ATTACHMENT11_WEBGL=8CEB "
                 "COLOR_ATTACHMENT12_WEBGL=8CEC COLOR_ATTACHMENT13_WEBGL=8CED "
                 "COLOR_ATTACHMENT14_WEBGL=8CEE COLOR_ATTACHMENT15_WEBGL=8CEF "
                 "DRAW_BUFFER0_WEBGL=8825 DRAW_BUFFER1_WEBGL=8826 "
                 "DRAW_BUFFER2_WEBGL=8827 DRAW_BUFFER3_WEBGL=8828 "
                 "DRAW_BUFFER4_WEBGL=8829 DRAW_BUFFER5_WEBGL=882A "
                 "DRAW_BUFFER6_WEBGL=882B DRAW_BUFFER7_WEBGL=882C "
                 "DRAW_BUFFER8_WEBGL=882D DRAW_BUFFER9_WEBGL=882E "
                 "DRAW_BUFFER10_WEBGL=882F DRAW_BUFFER11_WEBGL=8830 "
                 "DRAW_BUFFER12_WEBGL=8831 DRAW_BUFFER13_WEBGL=8832 "
                 "DRAW_BUFFER14_WEBGL=8833 DRAW_BUFFER15_WEBGL=8834 "
                 "MAX_COLOR_ATTACHMENTS_WEBGL=8CDF MAX_DRAW_BUFFERS_WEBGL=8824"},
    [WX_LOSE] = {"WEBGL_lose_context", 3, "", ""},
    [WX_MULTI] = {"WEBGL_multi_draw", 3, "", ""}};

static int webgl_enabled(const WebGLDevice *d, int extension) {
  return d->enabled >> extension & 1;
}

static int webgl_supports(const WebGLDevice *d, int extension) {
  const char *driver = webgl_extensions[extension].driver, *at = d->extensions;
  size_t length = strlen(driver);
  if (!(webgl_extensions[extension].versions & (d->second ? WX_SECOND : WX_FIRST))) {
    return 0;
  }
  while (length && (at = strstr(at, driver))) {
    if ((at == d->extensions || at[-1] == ' ') && (at[length] == ' ' || !at[length])) {
      return 1;
    }
    at += length;
  }
  return !length;
}

/* Reads the constant at a position of the list and moves to the next one. */
static int webgl_constant(const char **at, char name[64], GLenum *value) {
  const char *sign = strchr(*at, '=');
  if (!sign) {
    return 0;
  }
  snprintf(name, 64, "%.*s", (int)(sign - *at), *at);
  char *end;
  *value = strtoul(sign + 1, &end, 16);
  *at = *end ? end + 1 : end;
  return 1;
}

/* The compressed formats of every enabled extension. */
static int webgl_compressed_formats(const WebGLDevice *d, GLint *formats, int room) {
  int count = 0;
  for (int i = 0; i < WX_COUNT; i++) {
    if (webgl_enabled(d, i) && strstr(webgl_extensions[i].name, "compress")) {
      const char *at = webgl_extensions[i].constants;
      char name[64];
      GLenum value;
      while (count < room && webgl_constant(&at, name, &value)) {
        formats[count++] = (GLint)value;
      }
    }
  }
  return count;
}

/* The block of a compressed format: width, height and bytes. */
static void webgl_block(GLenum format, int block[3]) {
  static const unsigned char astc[][2] = {{4, 4},  {5, 4},   {5, 5},   {6, 5},  {6, 6},
                                          {8, 5},  {8, 6},   {8, 8},   {10, 5}, {10, 6},
                                          {10, 8}, {10, 10}, {12, 10}, {12, 12}};
  block[0] = block[1] = 4;
  block[2] = 16;
  if ((format >= 0x93B0 && format <= 0x93BD) ||
      (format >= 0x93D0 && format <= 0x93DD)) {
    block[0] = astc[format & 15][0];
    block[1] = astc[format & 15][1];
  } else if (format == 0x8D64 || format == 0x83F0 || format == 0x83F1 ||
             format == 0x8C4C || format == 0x8C4D || format == 0x8DBB ||
             format == 0x8DBC || format == 0x9270 || format == 0x9271 ||
             (format >= 0x9274 && format <= 0x9277)) {
    block[2] = 8;
  }
}
