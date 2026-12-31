import type { Probes } from "../typescript/probes.ts";
import { browserProbes } from "./browser.ts";

const setup = (version: string) =>
  `const canvas=document.createElement('canvas');canvas.width=4;canvas.height=4;const gl=canvas.getContext('${version}')!;`;
const extension = (name: string, version = "webgl") =>
  setup(version) + `const ext=gl.getExtension('${name}')!;`;

export function webglExtensions(p: Probes) {
  const { run, group } = browserProbes(p);
  // Obtain the actual extension object in every document. Missing extensions
  // must fail the oracle instead of turning a missing constant into a pass.
  function constant(name: string, key: string, observe = "", version = "webgl") {
    run(
      name + "." + key,
      extension(name, version) +
        `const value=ext.${key};const proto=Object.getPrototypeOf(ext);const desc=Object.getOwnPropertyDescriptor(proto,'${key}')!;print(value,proto.${key}===value,desc.enumerable,desc.writable,desc.configurable,Reflect.set(ext,'${key}',-1),ext.${key});` +
        observe +
        `print(gl.getError());`
    );
  }
  const draw = "WEBGL_draw_buffers";
  for (let i = 0; i < 16; i++) {
    constant(
      draw,
      `DRAW_BUFFER${i}_WEBGL`,
      `print(value-ext.DRAW_BUFFER0_WEBGL);if(${i}<gl.getParameter(ext.MAX_DRAW_BUFFERS_WEBGL))print(gl.getParameter(value));`
    );
    constant(
      draw,
      `COLOR_ATTACHMENT${i}_WEBGL`,
      `print(value-gl.COLOR_ATTACHMENT0);const f=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,f);print(gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER,value,gl.FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE));`
    );
  }
  for (const key of ["MAX_COLOR_ATTACHMENTS_WEBGL", "MAX_DRAW_BUFFERS_WEBGL"]) {
    constant(draw, key, `print(gl.getParameter(value)>=4);`);
  }
  run(
    draw + ".drawBuffersWEBGL",
    extension(draw) +
      `ext.drawBuffersWEBGL([gl.NONE]);print(gl.getParameter(ext.DRAW_BUFFER0_WEBGL),gl.getError());ext.drawBuffersWEBGL([gl.BACK]);print(gl.getParameter(ext.DRAW_BUFFER0_WEBGL));ext.drawBuffersWEBGL([gl.COLOR_ATTACHMENT0]);print(gl.getError());`
  );
  // Upload one complete block. The shortened second upload checks the format's
  // size validation independently of the numeric value exposed in JavaScript.
  function block(
    name: string,
    key: string,
    width: number,
    height: number,
    bytes: number
  ) {
    constant(
      name,
      key,
      `const formats=gl.getParameter(gl.COMPRESSED_TEXTURE_FORMATS) as Uint32Array;print(formats.includes(value));gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());gl.compressedTexImage2D(gl.TEXTURE_2D,0,value,${width},${height},0,new Uint8Array(${bytes}));print(gl.getError());gl.compressedTexImage2D(gl.TEXTURE_2D,0,value,${width},${height},0,new Uint8Array(${bytes - 1}));`
    );
  }
  const astc = "WEBGL_compressed_texture_astc";
  for (const size of "4x4 5x4 5x5 6x5 6x6 8x5 8x6 8x8 10x5 10x6 10x8 10x10 12x10 12x12".split(
    " "
  )) {
    const [w, h] = size.split("x").map(Number);
    for (const prefix of ["RGBA", "SRGB8_ALPHA8"]) {
      block(astc, `COMPRESSED_${prefix}_ASTC_${size}_KHR`, w, h, 16);
    }
  }
  run(
    astc + ".getSupportedProfiles",
    extension(astc) +
      `const a=ext.getSupportedProfiles();print(a.includes('ldr'),a.includes('hdr'));a.length=0;print(ext.getSupportedProfiles().length>0);`
  );
  for (const [name, small, large] of [
    ["WEBGL_compressed_texture_etc1", "RGB_ETC1_WEBGL", ""],
    [
      "WEBGL_compressed_texture_etc",
      "R11_EAC SIGNED_R11_EAC RGB8_ETC2 RGB8_PUNCHTHROUGH_ALPHA1_ETC2 SRGB8_ETC2 SRGB8_PUNCHTHROUGH_ALPHA1_ETC2",
      "RG11_EAC SIGNED_RG11_EAC RGBA8_ETC2_EAC SRGB8_ALPHA8_ETC2_EAC"
    ],
    [
      "WEBGL_compressed_texture_s3tc",
      "RGB_S3TC_DXT1_EXT RGBA_S3TC_DXT1_EXT",
      "RGBA_S3TC_DXT3_EXT RGBA_S3TC_DXT5_EXT"
    ],
    [
      "WEBGL_compressed_texture_s3tc_srgb",
      "SRGB_S3TC_DXT1_EXT SRGB_ALPHA_S3TC_DXT1_EXT",
      "SRGB_ALPHA_S3TC_DXT3_EXT SRGB_ALPHA_S3TC_DXT5_EXT"
    ],
    [
      "EXT_texture_compression_bptc",
      "",
      "RGB_BPTC_SIGNED_FLOAT_EXT RGB_BPTC_UNSIGNED_FLOAT_EXT RGBA_BPTC_UNORM_EXT SRGB_ALPHA_BPTC_UNORM_EXT"
    ],
    [
      "EXT_texture_compression_rgtc",
      "RED_RGTC1_EXT SIGNED_RED_RGTC1_EXT",
      "RED_GREEN_RGTC2_EXT SIGNED_RED_GREEN_RGTC2_EXT"
    ]
  ]) {
    for (const key of small.split(" ").filter(Boolean)) {
      block(name, "COMPRESSED_" + key, 4, 4, 8);
    }
    for (const key of large.split(" ").filter(Boolean)) {
      block(name, "COMPRESSED_" + key, 4, 4, 16);
    }
  }
  for (const [name, keys] of Object.entries({
    EXT_color_buffer_half_float:
      "FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT RGB16F_EXT RGBA16F_EXT UNSIGNED_NORMALIZED_EXT",
    EXT_sRGB:
      "FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING_EXT SRGB_ALPHA_EXT SRGB_EXT SRGB8_ALPHA8_EXT",
    OES_texture_half_float: "HALF_FLOAT_OES",
    WEBGL_color_buffer_float:
      "FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT RGBA32F_EXT UNSIGNED_NORMALIZED_EXT",
    WEBGL_depth_texture: "UNSIGNED_INT_24_8_WEBGL"
  })) {
    for (const key of keys.split(" ")) {
      constant(name, key);
    }
  }
  for (const key of ["MAX_EXT", "MIN_EXT"]) {
    constant(
      "EXT_blend_minmax",
      key,
      `gl.blendEquation(value);print(gl.getParameter(gl.BLEND_EQUATION)===value);`
    );
  }
  for (const key of ["UNMASKED_RENDERER_WEBGL", "UNMASKED_VENDOR_WEBGL"]) {
    constant(
      "WEBGL_debug_renderer_info",
      key,
      `const text=gl.getParameter(value);print(typeof text,text.length>0);`
    );
  }
  constant(
    "EXT_texture_filter_anisotropic",
    "MAX_TEXTURE_MAX_ANISOTROPY_EXT",
    `print(gl.getParameter(value)>=1);`
  );
  constant(
    "EXT_texture_filter_anisotropic",
    "TEXTURE_MAX_ANISOTROPY_EXT",
    `gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());gl.texParameterf(gl.TEXTURE_2D,value,1);print(gl.getTexParameter(gl.TEXTURE_2D,value));`
  );
  constant(
    "OES_standard_derivatives",
    "FRAGMENT_SHADER_DERIVATIVE_HINT_OES",
    `gl.hint(value,gl.NICEST);print(gl.getParameter(value));`
  );
  const vao = "OES_vertex_array_object";
  constant(
    vao,
    "VERTEX_ARRAY_BINDING_OES",
    `const a=ext.createVertexArrayOES();print(gl.getParameter(value));ext.bindVertexArrayOES(a);print(gl.getParameter(value)===a);`
  );
  group(vao, extension(vao) + `const a=ext.createVertexArrayOES();`, {
    createVertexArrayOES: `print(a!==null,a!==ext.createVertexArrayOES(),gl.getError());`,
    bindVertexArrayOES: `ext.bindVertexArrayOES(a);gl.enableVertexAttribArray(1);ext.bindVertexArrayOES(null);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_ENABLED));ext.bindVertexArrayOES(a);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_ENABLED));`,
    deleteVertexArrayOES: `ext.bindVertexArrayOES(a);ext.deleteVertexArrayOES(a);print(ext.isVertexArrayOES(a),gl.getParameter(ext.VERTEX_ARRAY_BINDING_OES));ext.deleteVertexArrayOES(a);print(gl.getError());`,
    isVertexArrayOES: `print(ext.isVertexArrayOES(a));ext.bindVertexArrayOES(a);print(ext.isVertexArrayOES(a),ext.isVertexArrayOES(null));`
  });
  const angle = "ANGLE_instanced_arrays";
  constant(
    angle,
    "VERTEX_ATTRIB_ARRAY_DIVISOR_ANGLE",
    `print(gl.getVertexAttrib(0,value));ext.vertexAttribDivisorANGLE(0,3);print(gl.getVertexAttrib(0,value));`
  );
  group(angle, extension(angle), {
    vertexAttribDivisorANGLE: `ext.vertexAttribDivisorANGLE(1,2);print(gl.getVertexAttrib(1,ext.VERTEX_ATTRIB_ARRAY_DIVISOR_ANGLE));ext.vertexAttribDivisorANGLE(gl.getParameter(gl.MAX_VERTEX_ATTRIBS),1);print(gl.getError());`,
    drawArraysInstancedANGLE: `ext.drawArraysInstancedANGLE(gl.TRIANGLES,0,-1,1);print(gl.getError());ext.drawArraysInstancedANGLE(gl.TRIANGLES,0,3,1);print(gl.getError());`,
    drawElementsInstancedANGLE: `ext.drawElementsInstancedANGLE(gl.TRIANGLES,3,gl.FLOAT,0,1);print(gl.getError());ext.drawElementsInstancedANGLE(gl.TRIANGLES,3,gl.UNSIGNED_SHORT,0,1);print(gl.getError());`
  });
  for (const key of [
    "FRAMEBUFFER_ATTACHMENT_TEXTURE_BASE_VIEW_INDEX_OVR",
    "FRAMEBUFFER_ATTACHMENT_TEXTURE_NUM_VIEWS_OVR",
    "FRAMEBUFFER_INCOMPLETE_VIEW_TARGETS_OVR",
    "MAX_VIEWS_OVR"
  ]) {
    constant(
      "OVR_multiview2",
      key,
      key === "MAX_VIEWS_OVR" ? "print(gl.getParameter(value)>=2);" : "",
      "webgl2"
    );
  }
  // Render two views starting at layer one. Read each layer through a separate
  // framebuffer so the comparison covers real pixels and the untouched layer.
  const vertex = `#version 300 es
#extension GL_OVR_multiview2 : require
layout(num_views = 2) in;
uniform highp uint bias;
flat out highp uint view;
void main(){
  view = gl_ViewID_OVR + bias;
  gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0);
}`;
  const fragment = `#version 300 es
precision highp float;
flat in highp uint view;
out vec4 color;
void main(){color = view == 0u ? vec4(1,0,0,1) : vec4(0,1,0,1);}`;
  run(
    "OVR_multiview2.framebufferTextureMultiviewOVR",
    extension("OVR_multiview2", "webgl2") +
      `const t=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D_ARRAY,t);gl.texStorage3D(gl.TEXTURE_2D_ARRAY,1,gl.RGBA8,4,4,3);gl.bindFramebuffer(gl.FRAMEBUFFER,gl.createFramebuffer());` +
      `const attach=(base:number,count:number)=>ext.framebufferTextureMultiviewOVR(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,t,0,base,count);attach(1,2);print(gl.getError(),gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,ext.FRAMEBUFFER_ATTACHMENT_TEXTURE_NUM_VIEWS_OVR),gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,ext.FRAMEBUFFER_ATTACHMENT_TEXTURE_BASE_VIEW_INDEX_OVR));` +
      `attach(-1,2);print(gl.getError());attach(1,0);print(gl.getError());print(gl.checkFramebufferStatus(gl.FRAMEBUFFER));` +
      `const px=new Uint8Array(4);const read=()=>gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,px);read();print(gl.getError());` +
      `gl.bindFramebuffer(gl.READ_FRAMEBUFFER,gl.createFramebuffer());const sample=(i:number)=>{gl.framebufferTextureLayer(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,t,0,i);read();print(px.join(','),gl.getError());};` +
      `gl.clearColor(0,0,1,1);gl.clear(gl.COLOR_BUFFER_BIT);sample(0);sample(1);sample(2);` +
      `const program=gl.createProgram()!;const compile=(kind:number,source:string)=>{const shader=gl.createShader(kind)!;gl.shaderSource(shader,source);gl.compileShader(shader);if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(shader)!);print(gl.getShaderSource(shader)===source);gl.attachShader(program,shader);};` +
      `compile(gl.VERTEX_SHADER,${JSON.stringify(vertex)});compile(gl.FRAGMENT_SHADER,${JSON.stringify(fragment)});gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program)!);gl.useProgram(program);gl.drawArrays(gl.TRIANGLES,0,3);print(gl.getError(),gl.getProgramParameter(program,gl.ACTIVE_UNIFORMS));` +
      `print(gl.getActiveUniform(program,0)!.name,gl.getUniformIndices(program,['bias'])![0],gl.getActiveUniforms(program,[0],gl.UNIFORM_TYPE)[0]);sample(0);sample(1);sample(2);`
  );
  const indexed = "OES_draw_buffers_indexed";
  for (const [method, args] of Object.entries({
    blendEquationiOES: "gl.FUNC_SUBTRACT",
    blendEquationSeparateiOES: "gl.FUNC_ADD,gl.FUNC_SUBTRACT",
    blendFunciOES: "gl.ONE,gl.ZERO",
    blendFuncSeparateiOES: "gl.ONE,gl.ZERO,gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA",
    colorMaskiOES: "true,false,true,false"
  })) {
    run(
      indexed + "." + method,
      extension(indexed, "webgl2") +
        `ext.${method}(0,${args});print(gl.getError(),gl.getParameter(gl.BLEND_EQUATION_ALPHA),gl.getParameter(gl.BLEND_SRC_ALPHA),gl.getParameter(gl.COLOR_WRITEMASK).join());ext.${method}(gl.getParameter(gl.MAX_DRAW_BUFFERS),${args});print(gl.getError());`
    );
  }
  for (const method of ["enableiOES", "disableiOES"]) {
    run(
      indexed + "." + method,
      extension(indexed, "webgl2") +
        `gl.${method === "enableiOES" ? "disable" : "enable"}(gl.BLEND);` +
        `const state=()=>print(gl.isEnabled(gl.BLEND),gl.getParameter(gl.BLEND),gl.getError());` +
        `ext.${method}(gl.BLEND,1);state();ext.${method}(gl.BLEND,0);state();` +
        `ext.${method}(gl.BLEND,gl.getParameter(gl.MAX_DRAW_BUFFERS));state();` +
        `ext.${method}(gl.DEPTH_TEST,0);print(gl.getError());`
    );
  }
  run(
    "WEBGL_debug_shaders.getTranslatedShaderSource",
    extension("WEBGL_debug_shaders") +
      `const shader=gl.createShader(gl.VERTEX_SHADER)!;gl.shaderSource(shader,'void main(){gl_Position=vec4(0.,0.,0.,1.);}');gl.compileShader(shader);const text=ext.getTranslatedShaderSource(shader);print(gl.getShaderParameter(shader,gl.COMPILE_STATUS),text.length>0,text===ext.getTranslatedShaderSource(shader),gl.getError());`
  );
  const multi = "WEBGL_multi_draw";
  for (const [method, args] of Object.entries({
    multiDrawArraysWEBGL: "v,0,v,0",
    multiDrawElementsWEBGL: "v,0,gl.UNSIGNED_SHORT,v,0",
    multiDrawArraysInstancedWEBGL: "v,0,v,0,v,0",
    multiDrawElementsInstancedWEBGL: "v,0,gl.UNSIGNED_SHORT,v,0,v,0"
  })) {
    run(
      multi + "." + method,
      extension(multi) +
        `const v=new Int32Array([0]);ext.${method}(gl.TRIANGLES,${args},0);print(gl.getError());ext.${method}(gl.TRIANGLES,${args},2);print(gl.getError());`
    );
  }
  const lose = extension("WEBGL_lose_context");
  run(
    "WEBGL_lose_context.loseContext",
    lose +
      `print(gl.isContextLost());ext.loseContext();print(gl.isContextLost(),gl.getError(),gl.getError());`
  );
  run(
    "WEBGL_lose_context.restoreContext",
    lose + `ext.restoreContext();print(gl.getError(),gl.isContextLost());`
  );
}
