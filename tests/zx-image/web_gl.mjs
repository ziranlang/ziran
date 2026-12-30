// WebGL extensions: pixel formats, several draws in one call, and a lost context.
const c = document.createElement("canvas");
c.width = c.height = 4;
const gl = c.getContext("webgl", { antialias: false });
print(
  gl.getSupportedExtensions().includes("OES_texture_float"),
  gl.getExtension("webgl_LOSE_context") === gl.getExtension("WEBGL_lose_context"),
  gl.getExtension("EXT_texture_norm16")
);
const up = (f, t, d) => {
  gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
  gl.texImage2D(gl.TEXTURE_2D, 0, f, 1, 1, 0, f, t, d);
  return gl.getError();
};
print(up(gl.RGBA, gl.FLOAT, new Float32Array(4)));
gl.getExtension("OES_texture_float");
print(
  up(gl.RGBA, gl.FLOAT, new Float32Array(4)),
  up(gl.RGB, gl.UNSIGNED_BYTE, new Uint8Array(3)),
  up(gl.RGB, gl.UNSIGNED_SHORT_5_6_5, new Uint16Array(1)),
  up(gl.LUMINANCE, gl.UNSIGNED_BYTE, new Uint8Array(1)),
  up(gl.RGBA, gl.UNSIGNED_BYTE, new Float32Array(4))
);
const h = gl.getExtension("OES_texture_half_float");
print(
  up(gl.RGBA, h.HALF_FLOAT_OES, new Uint16Array(4)),
  up(gl.RGBA, h.HALF_FLOAT_OES, null)
);
const s = gl.getExtension("EXT_sRGB");
print(up(s.SRGB_ALPHA_EXT, gl.UNSIGNED_BYTE, new Uint8Array(4)));
const e = gl.getExtension("WEBGL_depth_texture");
print(
  up(gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, null),
  up(gl.DEPTH_STENCIL, e.UNSIGNED_INT_24_8_WEBGL, null)
);
const m = gl.getExtension("WEBGL_multi_draw");
const p = gl.createProgram();
for (const [t, x] of [
  [gl.VERTEX_SHADER, "attribute vec2 a;void main(){gl_Position=vec4(a,0.,1.);}"],
  [gl.FRAGMENT_SHADER, "void main(){gl_FragColor=vec4(0.,1.,0.,1.);}"]
]) {
  const q = gl.createShader(t);
  gl.shaderSource(q, x);
  gl.compileShader(q);
  gl.attachShader(p, q);
}
gl.linkProgram(p);
gl.useProgram(p);
print(gl.getError());
gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
gl.bufferData(
  gl.ARRAY_BUFFER,
  new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1, 1, -1, -1, 1]),
  gl.STATIC_DRAW
);
const l = gl.getAttribLocation(p, "a");
gl.enableVertexAttribArray(l);
gl.vertexAttribPointer(l, 2, gl.FLOAT, false, 0, 0);
print(gl.getError(), l);
gl.drawArrays(gl.TRIANGLES, 0, 3);
print(gl.getError(), gl.checkFramebufferStatus(gl.FRAMEBUFFER));
m.multiDrawArraysWEBGL(gl.TRIANGLES, [0, 3], 0, [3, 3], 0, 2);
const o = new Uint8Array(64);
gl.readPixels(0, 0, 4, 4, gl.RGBA, gl.UNSIGNED_BYTE, o);
print(gl.getError(), [...o].filter((_, i) => i % 4 === 1).join());
try {
  m.multiDrawArraysWEBGL.call({}, 4, [0], 0, [3], 0, 1);
} catch (x) {
  print(x.name);
}
const w = gl.getExtension("WEBGL_lose_context");
w.loseContext();
print(gl.getExtension("OES_texture_float"), gl.getSupportedExtensions());
w.restoreContext();
print(
  gl.isContextLost(),
  up(gl.RGBA, gl.FLOAT, new Float32Array(4)),
  gl.getExtension("WEBGL_lose_context") === w
);
