import { webglObjects } from "./webgl-objects.ts";
import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Copyright (c) 2026 The Khronos Group Inc.
//
// Permission is hereby granted, free of charge, to any person obtaining a
// copy of this software and/or associated documentation files (the
// "Materials"), to deal in the Materials without restriction, including
// without limitation the rights to use, copy, modify, merge, publish,
// distribute, sublicense, and/or sell copies of the Materials, and to
// permit persons to whom the Materials are furnished to do so, subject to
// the following conditions:
//
// The above copyright notice and this permission notice shall be included
// in all copies or substantial portions of the Materials.
//
// THE MATERIALS ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
// EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
// MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
// IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
// CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
// TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
// MATERIALS OR THE USE OR OTHER DEALINGS IN THE MATERIALS.

// Explicit names from the WebGL 1 and 2 IDLs. Chromium supplies the observations.
const common = `
DEPTH_BUFFER_BIT STENCIL_BUFFER_BIT COLOR_BUFFER_BIT POINTS LINES LINE_LOOP
LINE_STRIP TRIANGLES TRIANGLE_STRIP TRIANGLE_FAN ZERO ONE SRC_COLOR
ONE_MINUS_SRC_COLOR SRC_ALPHA ONE_MINUS_SRC_ALPHA DST_ALPHA ONE_MINUS_DST_ALPHA
DST_COLOR ONE_MINUS_DST_COLOR SRC_ALPHA_SATURATE FUNC_ADD BLEND_EQUATION
BLEND_EQUATION_RGB BLEND_EQUATION_ALPHA FUNC_SUBTRACT FUNC_REVERSE_SUBTRACT
BLEND_DST_RGB BLEND_SRC_RGB BLEND_DST_ALPHA BLEND_SRC_ALPHA CONSTANT_COLOR
ONE_MINUS_CONSTANT_COLOR CONSTANT_ALPHA ONE_MINUS_CONSTANT_ALPHA BLEND_COLOR
ARRAY_BUFFER ELEMENT_ARRAY_BUFFER ARRAY_BUFFER_BINDING
ELEMENT_ARRAY_BUFFER_BINDING STREAM_DRAW STATIC_DRAW DYNAMIC_DRAW BUFFER_SIZE
BUFFER_USAGE CURRENT_VERTEX_ATTRIB FRONT BACK FRONT_AND_BACK CULL_FACE BLEND
DITHER STENCIL_TEST DEPTH_TEST SCISSOR_TEST POLYGON_OFFSET_FILL
SAMPLE_ALPHA_TO_COVERAGE SAMPLE_COVERAGE NO_ERROR INVALID_ENUM INVALID_VALUE
INVALID_OPERATION OUT_OF_MEMORY CW CCW LINE_WIDTH ALIASED_POINT_SIZE_RANGE
ALIASED_LINE_WIDTH_RANGE CULL_FACE_MODE FRONT_FACE DEPTH_RANGE DEPTH_WRITEMASK
DEPTH_CLEAR_VALUE DEPTH_FUNC STENCIL_CLEAR_VALUE STENCIL_FUNC STENCIL_FAIL
STENCIL_PASS_DEPTH_FAIL STENCIL_PASS_DEPTH_PASS STENCIL_REF STENCIL_VALUE_MASK
STENCIL_WRITEMASK STENCIL_BACK_FUNC STENCIL_BACK_FAIL
STENCIL_BACK_PASS_DEPTH_FAIL STENCIL_BACK_PASS_DEPTH_PASS STENCIL_BACK_REF
STENCIL_BACK_VALUE_MASK STENCIL_BACK_WRITEMASK VIEWPORT SCISSOR_BOX
COLOR_CLEAR_VALUE COLOR_WRITEMASK UNPACK_ALIGNMENT PACK_ALIGNMENT
MAX_TEXTURE_SIZE MAX_VIEWPORT_DIMS SUBPIXEL_BITS RED_BITS GREEN_BITS BLUE_BITS
ALPHA_BITS DEPTH_BITS STENCIL_BITS POLYGON_OFFSET_UNITS POLYGON_OFFSET_FACTOR
TEXTURE_BINDING_2D SAMPLE_BUFFERS SAMPLES SAMPLE_COVERAGE_VALUE
SAMPLE_COVERAGE_INVERT COMPRESSED_TEXTURE_FORMATS DONT_CARE FASTEST NICEST
GENERATE_MIPMAP_HINT BYTE UNSIGNED_BYTE SHORT UNSIGNED_SHORT INT UNSIGNED_INT
FLOAT DEPTH_COMPONENT ALPHA RGB RGBA LUMINANCE LUMINANCE_ALPHA
UNSIGNED_SHORT_4_4_4_4 UNSIGNED_SHORT_5_5_5_1 UNSIGNED_SHORT_5_6_5
FRAGMENT_SHADER VERTEX_SHADER MAX_VERTEX_ATTRIBS MAX_VERTEX_UNIFORM_VECTORS
MAX_VARYING_VECTORS MAX_COMBINED_TEXTURE_IMAGE_UNITS
MAX_VERTEX_TEXTURE_IMAGE_UNITS MAX_TEXTURE_IMAGE_UNITS
MAX_FRAGMENT_UNIFORM_VECTORS SHADER_TYPE DELETE_STATUS LINK_STATUS
VALIDATE_STATUS ATTACHED_SHADERS ACTIVE_UNIFORMS ACTIVE_ATTRIBUTES
SHADING_LANGUAGE_VERSION CURRENT_PROGRAM NEVER LESS EQUAL LEQUAL GREATER
NOTEQUAL GEQUAL ALWAYS KEEP REPLACE INCR DECR INVERT INCR_WRAP DECR_WRAP VENDOR
RENDERER VERSION NEAREST LINEAR NEAREST_MIPMAP_NEAREST LINEAR_MIPMAP_NEAREST
NEAREST_MIPMAP_LINEAR LINEAR_MIPMAP_LINEAR TEXTURE_MAG_FILTER TEXTURE_MIN_FILTER
TEXTURE_WRAP_S TEXTURE_WRAP_T TEXTURE_2D TEXTURE TEXTURE_CUBE_MAP
TEXTURE_BINDING_CUBE_MAP TEXTURE_CUBE_MAP_POSITIVE_X TEXTURE_CUBE_MAP_NEGATIVE_X
TEXTURE_CUBE_MAP_POSITIVE_Y TEXTURE_CUBE_MAP_NEGATIVE_Y
TEXTURE_CUBE_MAP_POSITIVE_Z TEXTURE_CUBE_MAP_NEGATIVE_Z
MAX_CUBE_MAP_TEXTURE_SIZE TEXTURE0 TEXTURE1 TEXTURE2 TEXTURE3 TEXTURE4 TEXTURE5
TEXTURE6 TEXTURE7 TEXTURE8 TEXTURE9 TEXTURE10 TEXTURE11 TEXTURE12 TEXTURE13
TEXTURE14 TEXTURE15 TEXTURE16 TEXTURE17 TEXTURE18 TEXTURE19 TEXTURE20 TEXTURE21
TEXTURE22 TEXTURE23 TEXTURE24 TEXTURE25 TEXTURE26 TEXTURE27 TEXTURE28 TEXTURE29
TEXTURE30 TEXTURE31 ACTIVE_TEXTURE REPEAT CLAMP_TO_EDGE MIRRORED_REPEAT
FLOAT_VEC2 FLOAT_VEC3 FLOAT_VEC4 INT_VEC2 INT_VEC3 INT_VEC4 BOOL BOOL_VEC2
BOOL_VEC3 BOOL_VEC4 FLOAT_MAT2 FLOAT_MAT3 FLOAT_MAT4 SAMPLER_2D SAMPLER_CUBE
VERTEX_ATTRIB_ARRAY_ENABLED VERTEX_ATTRIB_ARRAY_SIZE VERTEX_ATTRIB_ARRAY_STRIDE
VERTEX_ATTRIB_ARRAY_TYPE VERTEX_ATTRIB_ARRAY_NORMALIZED
VERTEX_ATTRIB_ARRAY_POINTER VERTEX_ATTRIB_ARRAY_BUFFER_BINDING
IMPLEMENTATION_COLOR_READ_TYPE IMPLEMENTATION_COLOR_READ_FORMAT COMPILE_STATUS
LOW_FLOAT MEDIUM_FLOAT HIGH_FLOAT LOW_INT MEDIUM_INT HIGH_INT FRAMEBUFFER
RENDERBUFFER RGBA4 RGB5_A1 RGBA8 RGB565 DEPTH_COMPONENT16 STENCIL_INDEX8
DEPTH_STENCIL RENDERBUFFER_WIDTH RENDERBUFFER_HEIGHT
RENDERBUFFER_INTERNAL_FORMAT RENDERBUFFER_RED_SIZE RENDERBUFFER_GREEN_SIZE
RENDERBUFFER_BLUE_SIZE RENDERBUFFER_ALPHA_SIZE RENDERBUFFER_DEPTH_SIZE
RENDERBUFFER_STENCIL_SIZE FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE
FRAMEBUFFER_ATTACHMENT_OBJECT_NAME FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL
FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE COLOR_ATTACHMENT0 DEPTH_ATTACHMENT
STENCIL_ATTACHMENT DEPTH_STENCIL_ATTACHMENT NONE FRAMEBUFFER_COMPLETE
FRAMEBUFFER_INCOMPLETE_ATTACHMENT FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT
FRAMEBUFFER_INCOMPLETE_DIMENSIONS FRAMEBUFFER_UNSUPPORTED FRAMEBUFFER_BINDING
RENDERBUFFER_BINDING MAX_RENDERBUFFER_SIZE INVALID_FRAMEBUFFER_OPERATION
UNPACK_FLIP_Y_WEBGL UNPACK_PREMULTIPLY_ALPHA_WEBGL CONTEXT_LOST_WEBGL
UNPACK_COLORSPACE_CONVERSION_WEBGL BROWSER_DEFAULT_WEBGL
`
  .trim()
  .split(/\s+/);

const added = `
READ_BUFFER UNPACK_ROW_LENGTH UNPACK_SKIP_ROWS UNPACK_SKIP_PIXELS
PACK_ROW_LENGTH PACK_SKIP_ROWS PACK_SKIP_PIXELS COLOR DEPTH STENCIL RED RGB8
RGB10_A2 TEXTURE_BINDING_3D UNPACK_SKIP_IMAGES UNPACK_IMAGE_HEIGHT TEXTURE_3D
TEXTURE_WRAP_R MAX_3D_TEXTURE_SIZE UNSIGNED_INT_2_10_10_10_REV
MAX_ELEMENTS_VERTICES MAX_ELEMENTS_INDICES TEXTURE_MIN_LOD TEXTURE_MAX_LOD
TEXTURE_BASE_LEVEL TEXTURE_MAX_LEVEL MIN MAX DEPTH_COMPONENT24
MAX_TEXTURE_LOD_BIAS TEXTURE_COMPARE_MODE TEXTURE_COMPARE_FUNC CURRENT_QUERY
QUERY_RESULT QUERY_RESULT_AVAILABLE STREAM_READ STREAM_COPY STATIC_READ
STATIC_COPY DYNAMIC_READ DYNAMIC_COPY MAX_DRAW_BUFFERS DRAW_BUFFER0 DRAW_BUFFER1
DRAW_BUFFER2 DRAW_BUFFER3 DRAW_BUFFER4 DRAW_BUFFER5 DRAW_BUFFER6 DRAW_BUFFER7
DRAW_BUFFER8 DRAW_BUFFER9 DRAW_BUFFER10 DRAW_BUFFER11 DRAW_BUFFER12
DRAW_BUFFER13 DRAW_BUFFER14 DRAW_BUFFER15 MAX_FRAGMENT_UNIFORM_COMPONENTS
MAX_VERTEX_UNIFORM_COMPONENTS SAMPLER_3D SAMPLER_2D_SHADOW
FRAGMENT_SHADER_DERIVATIVE_HINT PIXEL_PACK_BUFFER PIXEL_UNPACK_BUFFER
PIXEL_PACK_BUFFER_BINDING PIXEL_UNPACK_BUFFER_BINDING FLOAT_MAT2x3 FLOAT_MAT2x4
FLOAT_MAT3x2 FLOAT_MAT3x4 FLOAT_MAT4x2 FLOAT_MAT4x3 SRGB SRGB8 SRGB8_ALPHA8
COMPARE_REF_TO_TEXTURE RGBA32F RGB32F RGBA16F RGB16F VERTEX_ATTRIB_ARRAY_INTEGER
MAX_ARRAY_TEXTURE_LAYERS MIN_PROGRAM_TEXEL_OFFSET MAX_PROGRAM_TEXEL_OFFSET
MAX_VARYING_COMPONENTS TEXTURE_2D_ARRAY TEXTURE_BINDING_2D_ARRAY R11F_G11F_B10F
UNSIGNED_INT_10F_11F_11F_REV RGB9_E5 UNSIGNED_INT_5_9_9_9_REV
TRANSFORM_FEEDBACK_BUFFER_MODE MAX_TRANSFORM_FEEDBACK_SEPARATE_COMPONENTS
TRANSFORM_FEEDBACK_VARYINGS TRANSFORM_FEEDBACK_BUFFER_START
TRANSFORM_FEEDBACK_BUFFER_SIZE TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN
RASTERIZER_DISCARD MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS
MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS INTERLEAVED_ATTRIBS SEPARATE_ATTRIBS
TRANSFORM_FEEDBACK_BUFFER TRANSFORM_FEEDBACK_BUFFER_BINDING RGBA32UI RGB32UI
RGBA16UI RGB16UI RGBA8UI RGB8UI RGBA32I RGB32I RGBA16I RGB16I RGBA8I RGB8I
RED_INTEGER RGB_INTEGER RGBA_INTEGER SAMPLER_2D_ARRAY SAMPLER_2D_ARRAY_SHADOW
SAMPLER_CUBE_SHADOW UNSIGNED_INT_VEC2 UNSIGNED_INT_VEC3 UNSIGNED_INT_VEC4
INT_SAMPLER_2D INT_SAMPLER_3D INT_SAMPLER_CUBE INT_SAMPLER_2D_ARRAY
UNSIGNED_INT_SAMPLER_2D UNSIGNED_INT_SAMPLER_3D UNSIGNED_INT_SAMPLER_CUBE
UNSIGNED_INT_SAMPLER_2D_ARRAY DEPTH_COMPONENT32F DEPTH32F_STENCIL8
FLOAT_32_UNSIGNED_INT_24_8_REV FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING
FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE FRAMEBUFFER_ATTACHMENT_RED_SIZE
FRAMEBUFFER_ATTACHMENT_GREEN_SIZE FRAMEBUFFER_ATTACHMENT_BLUE_SIZE
FRAMEBUFFER_ATTACHMENT_ALPHA_SIZE FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE
FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE FRAMEBUFFER_DEFAULT UNSIGNED_INT_24_8
DEPTH24_STENCIL8 UNSIGNED_NORMALIZED DRAW_FRAMEBUFFER_BINDING READ_FRAMEBUFFER
DRAW_FRAMEBUFFER READ_FRAMEBUFFER_BINDING RENDERBUFFER_SAMPLES
FRAMEBUFFER_ATTACHMENT_TEXTURE_LAYER MAX_COLOR_ATTACHMENTS COLOR_ATTACHMENT1
COLOR_ATTACHMENT2 COLOR_ATTACHMENT3 COLOR_ATTACHMENT4 COLOR_ATTACHMENT5
COLOR_ATTACHMENT6 COLOR_ATTACHMENT7 COLOR_ATTACHMENT8 COLOR_ATTACHMENT9
COLOR_ATTACHMENT10 COLOR_ATTACHMENT11 COLOR_ATTACHMENT12 COLOR_ATTACHMENT13
COLOR_ATTACHMENT14 COLOR_ATTACHMENT15 FRAMEBUFFER_INCOMPLETE_MULTISAMPLE
MAX_SAMPLES HALF_FLOAT RG RG_INTEGER R8 RG8 R16F R32F RG16F RG32F R8I R8UI R16I
R16UI R32I R32UI RG8I RG8UI RG16I RG16UI RG32I RG32UI VERTEX_ARRAY_BINDING
R8_SNORM RG8_SNORM RGB8_SNORM RGBA8_SNORM SIGNED_NORMALIZED COPY_READ_BUFFER
COPY_WRITE_BUFFER COPY_READ_BUFFER_BINDING COPY_WRITE_BUFFER_BINDING
UNIFORM_BUFFER UNIFORM_BUFFER_BINDING UNIFORM_BUFFER_START UNIFORM_BUFFER_SIZE
MAX_VERTEX_UNIFORM_BLOCKS MAX_FRAGMENT_UNIFORM_BLOCKS
MAX_COMBINED_UNIFORM_BLOCKS MAX_UNIFORM_BUFFER_BINDINGS MAX_UNIFORM_BLOCK_SIZE
MAX_COMBINED_VERTEX_UNIFORM_COMPONENTS MAX_COMBINED_FRAGMENT_UNIFORM_COMPONENTS
UNIFORM_BUFFER_OFFSET_ALIGNMENT ACTIVE_UNIFORM_BLOCKS UNIFORM_TYPE UNIFORM_SIZE
UNIFORM_BLOCK_INDEX UNIFORM_OFFSET UNIFORM_ARRAY_STRIDE UNIFORM_MATRIX_STRIDE
UNIFORM_IS_ROW_MAJOR UNIFORM_BLOCK_BINDING UNIFORM_BLOCK_DATA_SIZE
UNIFORM_BLOCK_ACTIVE_UNIFORMS UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES
UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER
UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER INVALID_INDEX
MAX_VERTEX_OUTPUT_COMPONENTS MAX_FRAGMENT_INPUT_COMPONENTS
MAX_SERVER_WAIT_TIMEOUT OBJECT_TYPE SYNC_CONDITION SYNC_STATUS SYNC_FLAGS
SYNC_FENCE SYNC_GPU_COMMANDS_COMPLETE UNSIGNALED SIGNALED ALREADY_SIGNALED
TIMEOUT_EXPIRED CONDITION_SATISFIED WAIT_FAILED SYNC_FLUSH_COMMANDS_BIT
VERTEX_ATTRIB_ARRAY_DIVISOR ANY_SAMPLES_PASSED ANY_SAMPLES_PASSED_CONSERVATIVE
SAMPLER_BINDING RGB10_A2UI INT_2_10_10_10_REV TRANSFORM_FEEDBACK
TRANSFORM_FEEDBACK_PAUSED TRANSFORM_FEEDBACK_ACTIVE TRANSFORM_FEEDBACK_BINDING
TEXTURE_IMMUTABLE_FORMAT MAX_ELEMENT_INDEX TEXTURE_IMMUTABLE_LEVELS
TIMEOUT_IGNORED MAX_CLIENT_WAIT_TIMEOUT_WEBGL
`
  .trim()
  .split(/\s+/);

export function webgl(p: Probes) {
  const { run } = browserProbes(p);
  function constant(owner: string, target: string, key: string) {
    run(
      `${owner}.${key}`,
      `const gl=${target};const d=Object.getOwnPropertyDescriptor(gl,"${key}")!;
       print(gl.${key},d.value,d.enumerable,d.writable,d.configurable);`
    );
  }
  for (const type of ["WebGLRenderingContext", "WebGL2RenderingContext"]) {
    run(
      type,
      `const key="${type}";
       print(Reflect.ownKeys(window).includes(key),Object.keys(window).includes(key),key in window);
       const d=Object.getOwnPropertyDescriptor(window,key)!;
       print(typeof ${type},${type}.name,${type}.length,d.value===${type},d.enumerable,d.writable,d.configurable);
       for(const k of ["length","name","prototype"]){
         const q=Object.getOwnPropertyDescriptor(${type},k)!;
         print(k,q.enumerable,q.writable,q.configurable);
       }
       try{new ${type}();print("constructed");}catch(e){print(e instanceof TypeError);}
       const frame=document.createElement("iframe");document.body.appendChild(frame);
       const child=frame.contentWindow as Window & typeof globalThis;
       print(Reflect.set(child,key,undefined));
       const written=Object.getOwnPropertyDescriptor(child,key)!;
       print(written.value===undefined,written.writable,written.enumerable,written.configurable,typeof child.${type});`
    );
    run(
      `${type}.prototype`,
      `const proto=${type}.prototype;
       print(proto.constructor===${type},Object.prototype.toString.call(proto),"READ_BUFFER" in proto);
       const tag=Object.getOwnPropertyDescriptor(proto,Symbol.toStringTag)!;
       print(tag.value,tag.writable,tag.enumerable,tag.configurable);
       print(Reflect.set(${type},"TRIANGLES",123),Reflect.deleteProperty(proto,"TRIANGLES"),${type}.TRIANGLES,proto.TRIANGLES);
       const key="${type}", frame=document.createElement("iframe");document.body.appendChild(frame);
       const child=frame.contentWindow as Window & typeof globalThis;
       print(Reflect.defineProperty(child,key,{writable:false}));
       const c=child.${type};
       print(c===child.${type},c===${type},c.prototype===proto,c.prototype.constructor===c,c.prototype.TRIANGLES);
       print(Reflect.deleteProperty(child,key),key in child,Reflect.ownKeys(child).includes(key),typeof child.${type});
       print(Reflect.set(child,key,23),Object.getOwnPropertyDescriptor(child,key)!.enumerable,Reflect.get(child,key));`
    );
    // Both constructors expose the common constants. The declarations assign
    // each prototype constant to the mixin that introduced it.
    const second = type === "WebGL2RenderingContext";
    for (const key of second ? [...common, ...added] : common) {
      constant(type, type, key);
    }
    for (const key of second ? added : common) {
      constant(`${type}Base`, `${type}.prototype`, key);
    }
  }
}

// Keep the active rendering probes separate from the interface constants. Each
// program needs its own drawing buffer, with the expected bytes supplied by Chromium.
export function webglDrawing(p: Probes) {
  webglObjects(p);
  const { run } = browserProbes(p);
  {
    const setup = `const canvas=document.createElement('canvas');canvas.width=4;canvas.height=3;const gl=canvas.getContext('webgl',{antialias:false,preserveDrawingBuffer:true})!;`;
    const pixel = `const read=(x:number,y:number)=>{const out=new Uint8Array(4);gl.readPixels(x,y,1,1,gl.RGBA,gl.UNSIGNED_BYTE,out);return out.join(',');};`;
    const clear = `gl.clearColor(1,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);`;
    const cases = {
      canvas: `print(gl.canvas===canvas,gl===canvas.getContext('webgl'),gl===canvas.getContext('experimental-webgl'),canvas.getContext('2d')===null,canvas.getContext('webgl2')===null,gl instanceof window.WebGLRenderingContext);const saved=window.WebGLRenderingContext;Reflect.set(window,'WebGLRenderingContext',undefined);const other=document.createElement('canvas').getContext('webgl',{antialias:false})!;print(other instanceof saved,other!==gl,other.canvas!==canvas);`,
      drawingBufferWidth: `print(gl.drawingBufferWidth);canvas.width=9;print(gl.drawingBufferWidth,gl.canvas===canvas);`,
      drawingBufferHeight: `print(gl.drawingBufferHeight);canvas.height=6;print(gl.drawingBufferHeight,gl.canvas===canvas);`,
      drawingBufferColorSpace: `print(gl.drawingBufferColorSpace);gl.drawingBufferColorSpace='display-p3';print(gl.drawingBufferColorSpace);gl.drawingBufferColorSpace='srgb';print(gl.drawingBufferColorSpace);`,
      getContextAttributes: `const a=gl.getContextAttributes()!;print(a.alpha,a.antialias,a.depth,a.stencil,a.preserveDrawingBuffer);a.alpha=false;print(a!==gl.getContextAttributes(),gl.getContextAttributes()!.alpha);`,
      isContextLost: `print(gl.isContextLost());canvas.width=2;print(gl.isContextLost());try{gl.isContextLost.call({});}catch(e){print((e as Error).name);}`,
      getParameter: `const initial=gl.getParameter(gl.VIEWPORT);initial[0]=9;print(initial instanceof Int32Array,gl.getParameter(gl.VIEWPORT).join(),gl.getParameter(gl.COLOR_CLEAR_VALUE).join(),gl.getParameter(gl.DEPTH_CLEAR_VALUE),gl.getParameter(gl.STENCIL_CLEAR_VALUE));`,
      clearColor: `gl.clearColor(-1,0.5,3,1);const v=gl.getParameter(gl.COLOR_CLEAR_VALUE);print(v instanceof Float32Array,v.join(),gl.getError());`,
      clearDepth: `gl.clearDepth(0.25);print(gl.getParameter(gl.DEPTH_CLEAR_VALUE));gl.clearDepth(2);print(gl.getParameter(gl.DEPTH_CLEAR_VALUE));`,
      clearStencil: `gl.clearStencil(13);print(gl.getParameter(gl.STENCIL_CLEAR_VALUE));gl.clearStencil(-4);print(gl.getParameter(gl.STENCIL_CLEAR_VALUE));`,
      clear:
        pixel +
        `print(read(0,0));` +
        clear +
        `print(read(0,0),read(3,2));gl.clear(gl.DEPTH_BUFFER_BIT);print(read(0,0));`,
      scissor:
        pixel +
        clear +
        `gl.enable(gl.SCISSOR_TEST);gl.scissor(1,1,2,1);gl.clearColor(0,1,0,1);gl.clear(gl.COLOR_BUFFER_BIT);print(read(0,0),read(1,1),read(2,1),read(3,1),gl.getParameter(gl.SCISSOR_BOX).join());`,
      colorMask:
        pixel +
        clear +
        `gl.colorMask(false,true,false,true);gl.clearColor(0,1,1,0);gl.clear(gl.COLOR_BUFFER_BIT);print(read(2,2),gl.getParameter(gl.COLOR_WRITEMASK).join());`,
      viewport: `gl.viewport(1,2,3,4);print(gl.getParameter(gl.VIEWPORT).join());gl.viewport(0,0,-1,1);print(gl.getError()===gl.INVALID_VALUE,gl.getParameter(gl.VIEWPORT).join());`,
      getError: `print(gl.getError()===gl.NO_ERROR);gl.enable(0);print(gl.getError()===gl.INVALID_ENUM,gl.getError()===gl.NO_ERROR);gl.clear(1);print(gl.getError()===gl.INVALID_VALUE,gl.getError());`,
      enable: `gl.enable(gl.DEPTH_TEST);print(gl.getParameter(gl.DEPTH_TEST),gl.isEnabled(gl.DEPTH_TEST),gl.getError());`,
      disable: `gl.enable(gl.BLEND);gl.disable(gl.BLEND);gl.disable(gl.DITHER);print(gl.isEnabled(gl.BLEND),gl.isEnabled(gl.DITHER),gl.getError());`,
      isEnabled: `print(gl.isEnabled(gl.DITHER),gl.isEnabled(gl.BLEND),gl.isEnabled(gl.SCISSOR_TEST));print(gl.isEnabled(0),gl.getError()===gl.INVALID_ENUM);`
    };
    for (const [k, body] of Object.entries(cases)) {
      run("WebGLRenderingContextBase." + k, setup + body);
    }
    run(
      "WebGLRenderingContextOverloads.readPixels",
      setup +
        clear +
        `const data=new Uint8Array(12);data.fill(8);gl.readPixels(-1,0,3,1,gl.RGBA,gl.UNSIGNED_BYTE,data);print(data.join(),gl.getError());const tiny=new Uint8Array(3);gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,tiny);print(gl.getError()===gl.INVALID_OPERATION,tiny.join());`
    );
  }
  {
    const setup = `const canvas=document.createElement('canvas');canvas.width=4;canvas.height=3;const gl=canvas.getContext('webgl',{antialias:false,preserveDrawingBuffer:true})!;`;
    const verify = `const out=new Uint8Array(4);gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,out);print(out.join(),gl.getError());`;
    const cases = {
      flush:
        `gl.clearColor(0,0,1,1);gl.clear(gl.COLOR_BUFFER_BIT);print(gl.flush());` +
        verify,
      finish:
        `gl.clearColor(1,0,1,1);gl.clear(gl.COLOR_BUFFER_BIT);print(gl.finish());` +
        verify,
      depthMask: `gl.depthMask(false);print(gl.getParameter(gl.DEPTH_WRITEMASK));gl.depthMask(true);print(gl.getParameter(gl.DEPTH_WRITEMASK));`,
      depthFunc: `gl.depthFunc(gl.GEQUAL);print(gl.getParameter(gl.DEPTH_FUNC)===gl.GEQUAL);gl.depthFunc(0);print(gl.getError()===gl.INVALID_ENUM,gl.getParameter(gl.DEPTH_FUNC)===gl.GEQUAL);`,
      depthRange: `gl.depthRange(0.25,0.75);print(gl.getParameter(gl.DEPTH_RANGE).join());gl.depthRange(1,0);print(gl.getError()===gl.INVALID_OPERATION,gl.getParameter(gl.DEPTH_RANGE).join());`,
      frontFace: `print(gl.getParameter(gl.FRONT_FACE)===gl.CCW);gl.frontFace(gl.CW);print(gl.getParameter(gl.FRONT_FACE)===gl.CW);`,
      cullFace: `gl.cullFace(gl.FRONT_AND_BACK);print(gl.getParameter(gl.CULL_FACE_MODE)===gl.FRONT_AND_BACK,gl.isEnabled(gl.CULL_FACE));`,
      lineWidth: `gl.lineWidth(1);print(gl.getParameter(gl.LINE_WIDTH));gl.lineWidth(0);print(gl.getError()===gl.INVALID_VALUE,gl.getParameter(gl.LINE_WIDTH));`,
      polygonOffset: `gl.polygonOffset(-1.5,3);print(gl.getParameter(gl.POLYGON_OFFSET_FACTOR),gl.getParameter(gl.POLYGON_OFFSET_UNITS));`,
      sampleCoverage: `gl.sampleCoverage(0.25,true);print(gl.getParameter(gl.SAMPLE_COVERAGE_VALUE),gl.getParameter(gl.SAMPLE_COVERAGE_INVERT));gl.sampleCoverage(-1,false);print(gl.getParameter(gl.SAMPLE_COVERAGE_VALUE),gl.getParameter(gl.SAMPLE_COVERAGE_INVERT));`,
      blendColor: `gl.blendColor(1,0.5,0.25,0);const v=gl.getParameter(gl.BLEND_COLOR);print(v instanceof Float32Array,v.join());`,
      blendEquation: `gl.blendEquation(gl.FUNC_SUBTRACT);print(gl.getParameter(gl.BLEND_EQUATION_RGB)===gl.FUNC_SUBTRACT,gl.getParameter(gl.BLEND_EQUATION_ALPHA)===gl.FUNC_SUBTRACT);`,
      blendEquationSeparate: `gl.blendEquationSeparate(gl.FUNC_SUBTRACT,gl.FUNC_REVERSE_SUBTRACT);print(gl.getParameter(gl.BLEND_EQUATION_RGB)===gl.FUNC_SUBTRACT,gl.getParameter(gl.BLEND_EQUATION_ALPHA)===gl.FUNC_REVERSE_SUBTRACT);`,
      blendFunc: `gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);print(gl.getParameter(gl.BLEND_SRC_RGB),gl.getParameter(gl.BLEND_DST_RGB),gl.getParameter(gl.BLEND_SRC_ALPHA),gl.getParameter(gl.BLEND_DST_ALPHA));`,
      blendFuncSeparate: `gl.blendFuncSeparate(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA,gl.ZERO,gl.ONE);print(gl.getParameter(gl.BLEND_SRC_RGB),gl.getParameter(gl.BLEND_DST_RGB),gl.getParameter(gl.BLEND_SRC_ALPHA),gl.getParameter(gl.BLEND_DST_ALPHA));`
    };
    for (const [name, body] of Object.entries(cases)) {
      run("WebGLRenderingContextBase." + name, setup + body);
    }
    const attr = {
      alpha: `print(gl.getParameter(gl.ALPHA_BITS));` + verify,
      depth: `print(gl.getParameter(gl.DEPTH_BITS));`,
      stencil: `print(gl.getParameter(gl.STENCIL_BITS)>0);`,
      antialias: `print(gl.getParameter(gl.SAMPLES)>0);`,
      premultipliedAlpha: `gl.clearColor(1,0,0,0.5);gl.clear(gl.COLOR_BUFFER_BIT);const ctx=document.createElement('canvas').getContext('2d')!;ctx.drawImage(canvas,0,0);print(ctx.getImageData(0,0,1,1).data.join());`,
      preserveDrawingBuffer:
        `gl.clearColor(1,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);const ctx=document.createElement('canvas').getContext('2d')!;ctx.drawImage(canvas,0,0);print(ctx.getImageData(0,0,1,1).data.join());` +
        verify
    };
    for (const [name, body] of Object.entries(attr)) {
      const val = ["stencil", "antialias", "preserveDrawingBuffer"].includes(name);
      const options = name === "antialias" ? "" : `antialias:false,`;
      run(
        "WebGLContextAttributes." + name,
        `const canvas=document.createElement('canvas');canvas.width=2;canvas.height=2;const gl=canvas.getContext('webgl',{${options}${name}:${val}})!;print(gl.getContextAttributes()!.${name});` +
          body
      );
    }
    run(
      "WebGL2RenderingContextOverloads.readPixels",
      `const canvas=document.createElement('canvas');canvas.width=2;canvas.height=2;const gl=canvas.getContext('webgl2',{antialias:false})!;gl.clearColor(0,0,1,1);gl.clear(gl.COLOR_BUFFER_BIT);const buf=new Uint8Array(10);buf.fill(7);gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,buf,3);print(buf.join(),gl.getError(),gl instanceof window.WebGL2RenderingContext);gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,buf,9);print(gl.getError()===gl.INVALID_OPERATION,buf.join());`
    );
  }
  {
    const setup = `const canvas=document.createElement('canvas'); const gl=canvas.getContext('webgl',{stencil:true,antialias:false})!;`;
    const cases = {
      activeTexture: `print(gl.getParameter(gl.ACTIVE_TEXTURE)===gl.TEXTURE0); gl.activeTexture(gl.TEXTURE3); print(gl.getParameter(gl.ACTIVE_TEXTURE)===gl.TEXTURE3);const limit=gl.TEXTURE0+gl.getParameter(gl.MAX_COMBINED_TEXTURE_IMAGE_UNITS);
        gl.activeTexture(limit); print(gl.getError()===gl.INVALID_ENUM,gl.getParameter(gl.ACTIVE_TEXTURE)===gl.TEXTURE3);
        gl.activeTexture(limit-1); print(gl.getError()===gl.NO_ERROR,gl.getParameter(gl.ACTIVE_TEXTURE)===limit-1);
        gl.activeTexture(gl.TEXTURE0-1); print(gl.getError()===gl.INVALID_ENUM,gl.getParameter(gl.ACTIVE_TEXTURE)===limit-1);`,
      hint: `gl.hint(gl.GENERATE_MIPMAP_HINT,gl.NICEST);
        print(gl.getParameter(gl.GENERATE_MIPMAP_HINT)===gl.NICEST);
        gl.hint(gl.GENERATE_MIPMAP_HINT,gl.NEVER);
        print(gl.getError()===gl.INVALID_ENUM,gl.getParameter(gl.GENERATE_MIPMAP_HINT)===gl.NICEST);
        const gl2=document.createElement('canvas').getContext('webgl2',{antialias:false})!;
        gl.hint(gl2.FRAGMENT_SHADER_DERIVATIVE_HINT,gl.FASTEST);
        print(gl.getError()===gl.INVALID_ENUM);
        gl2.hint(gl2.FRAGMENT_SHADER_DERIVATIVE_HINT,gl2.FASTEST);
        print(gl2.getError()===gl2.NO_ERROR,gl2.getParameter(gl2.FRAGMENT_SHADER_DERIVATIVE_HINT)===gl2.FASTEST);`,
      stencilFunc: `gl.stencilFunc(gl.LEQUAL,3,0xff000055);print(gl.getParameter(gl.STENCIL_FUNC)===gl.LEQUAL,gl.getParameter(gl.STENCIL_BACK_FUNC)===gl.LEQUAL,gl.getParameter(gl.STENCIL_REF),gl.getParameter(gl.STENCIL_BACK_REF),gl.getParameter(gl.STENCIL_VALUE_MASK),gl.getParameter(gl.STENCIL_BACK_VALUE_MASK));gl.stencilFunc(0,5,1);print(gl.getError()===gl.INVALID_ENUM,gl.getParameter(gl.STENCIL_REF),gl.getParameter(gl.STENCIL_VALUE_MASK));`,
      stencilFuncSeparate: `gl.stencilFuncSeparate(gl.FRONT,gl.LESS,4,7);gl.stencilFuncSeparate(gl.BACK,gl.GEQUAL,9,31);print(gl.getParameter(gl.STENCIL_FUNC)===gl.LESS,gl.getParameter(gl.STENCIL_BACK_FUNC)===gl.GEQUAL,gl.getParameter(gl.STENCIL_REF),gl.getParameter(gl.STENCIL_BACK_REF),gl.getParameter(gl.STENCIL_VALUE_MASK),gl.getParameter(gl.STENCIL_BACK_VALUE_MASK));`,
      stencilMask: `print(gl.getParameter(gl.STENCIL_WRITEMASK),gl.getParameter(gl.STENCIL_VALUE_MASK));
       for(const mask of [0x35,0,0x80000000,0xffffffff]){
        gl.stencilMask(mask);
        print(gl.getParameter(gl.STENCIL_WRITEMASK),gl.getParameter(gl.STENCIL_BACK_WRITEMASK));
       }`,
      stencilMaskSeparate: `gl.stencilMaskSeparate(gl.BACK,0x80000001);gl.stencilMaskSeparate(gl.FRONT,93);
       gl.stencilMaskSeparate(gl.TRIANGLES,42);print(gl.getError()===gl.INVALID_ENUM);
       print(gl.getParameter(gl.STENCIL_WRITEMASK),gl.getParameter(gl.STENCIL_BACK_WRITEMASK));canvas.width=8;print(gl.getParameter(gl.STENCIL_WRITEMASK),gl.getParameter(gl.STENCIL_BACK_WRITEMASK));`,
      stencilOp: `gl.stencilOp(gl.REPLACE,gl.INCR,gl.DECR);print(gl.getParameter(gl.STENCIL_FAIL)===gl.REPLACE,gl.getParameter(gl.STENCIL_BACK_FAIL)===gl.REPLACE,gl.getParameter(gl.STENCIL_PASS_DEPTH_FAIL)===gl.INCR,gl.getParameter(gl.STENCIL_BACK_PASS_DEPTH_PASS)===gl.DECR);`,
      stencilOpSeparate: `gl.stencilOpSeparate(gl.FRONT,gl.ZERO,gl.INCR_WRAP,gl.DECR_WRAP);gl.stencilOpSeparate(gl.BACK,gl.KEEP,gl.REPLACE,gl.INVERT);print(gl.getParameter(gl.STENCIL_FAIL),gl.getParameter(gl.STENCIL_PASS_DEPTH_FAIL),gl.getParameter(gl.STENCIL_PASS_DEPTH_PASS),gl.getParameter(gl.STENCIL_BACK_FAIL),gl.getParameter(gl.STENCIL_BACK_PASS_DEPTH_FAIL),gl.getParameter(gl.STENCIL_BACK_PASS_DEPTH_PASS));`
    };
    for (const [key, source] of Object.entries(cases)) {
      run("WebGLRenderingContextBase." + key, setup + source);
    }
  }
  {
    const setup = `const canvas=document.createElement('canvas');const gl=canvas.getContext('webgl',{antialias:false})!;`;
    const sample = `const p=gl.getShaderPrecisionFormat(gl.VERTEX_SHADER,gl.HIGH_FLOAT)!;`;
    run(
      "WebGLRenderingContextBase.getShaderPrecisionFormat",
      setup +
        sample +
        `
 print(p instanceof WebGLShaderPrecisionFormat,p!==gl.getShaderPrecisionFormat(gl.VERTEX_SHADER,gl.HIGH_FLOAT));
 const two=document.createElement('canvas').getContext('webgl2',{antialias:false})!;
 for(const ctx of [gl,two]){
  for(const stage of [gl.VERTEX_SHADER,gl.FRAGMENT_SHADER]){
   for(const level of [gl.LOW_FLOAT,gl.MEDIUM_FLOAT,gl.HIGH_FLOAT,gl.LOW_INT,gl.MEDIUM_INT,gl.HIGH_INT]){
    const fmt=ctx.getShaderPrecisionFormat(stage,level)!;
    print(fmt instanceof WebGLShaderPrecisionFormat,fmt.rangeMin>0,fmt.rangeMax>0,fmt.precision>0);
   }
  }
  print(ctx.getError()===gl.NO_ERROR);
  print(ctx.getShaderPrecisionFormat(gl.TRIANGLES,gl.HIGH_FLOAT)===null,ctx.getError()===gl.INVALID_ENUM);
  print(ctx.getShaderPrecisionFormat(gl.VERTEX_SHADER,gl.FLOAT)===null,ctx.getError()===gl.INVALID_ENUM);
 }`
    );
    run(
      "WebGLShaderPrecisionFormat",
      setup +
        sample +
        `
 const ctor=window.WebGLShaderPrecisionFormat;
 print(ctor.name,ctor.length,p instanceof ctor,Object.prototype.toString.call(p));
 try{new WebGLShaderPrecisionFormat();print('constructed');}catch(e){print(e instanceof TypeError);}
 Reflect.set(window,'WebGLShaderPrecisionFormat',undefined);
 print(gl.getShaderPrecisionFormat(gl.FRAGMENT_SHADER,gl.LOW_FLOAT) instanceof ctor);`
    );
    run(
      "WebGLShaderPrecisionFormat.prototype",
      setup +
        sample +
        `
 const proto=WebGLShaderPrecisionFormat.prototype;
 print(Object.getPrototypeOf(p)===proto,proto.constructor===WebGLShaderPrecisionFormat,Object.prototype.toString.call(proto));
 const frame=document.createElement('iframe');document.body.appendChild(frame);
 const child=frame.contentWindow as Window & typeof globalThis;
 const surface=child.document.createElement('canvas');
 const namespaced=child.document.createElementNS('http://www.w3.org/1999/xhtml','canvas') as HTMLCanvasElement;
 for(const target of [surface,surface.cloneNode() as HTMLCanvasElement,namespaced]){
  const context=target.getContext('webgl',{antialias:false})!;
  const other=context.getShaderPrecisionFormat(gl.VERTEX_SHADER,gl.HIGH_FLOAT)!;
  print(context instanceof child.WebGLRenderingContext,context instanceof WebGLRenderingContext);
  print(child.WebGLShaderPrecisionFormat!==WebGLShaderPrecisionFormat,other instanceof child.WebGLShaderPrecisionFormat,other instanceof WebGLShaderPrecisionFormat);
 }`
    );
    for (const name of ["rangeMin", "rangeMax", "precision"]) {
      run(
        "WebGLShaderPrecisionFormat." + name,
        setup +
          sample +
          `
   const desc=Object.getOwnPropertyDescriptor(WebGLShaderPrecisionFormat.prototype,'${name}')!;
   print(p.${name},desc.get!.call(p),desc.enumerable,desc.configurable,typeof desc.set,Reflect.set(p,'${name}',-1),p.${name});
   try{desc.get!.call({});print('unbranded');}catch(e){print(e instanceof TypeError);}
   const q=gl.getShaderPrecisionFormat(gl.FRAGMENT_SHADER,gl.HIGH_INT)!;
   print(q.${name},p.${name});`
      );
    }
  }
}
