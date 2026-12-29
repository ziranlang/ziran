import * as THREE from "three";

export async function providers() {
  const result: any = {};
  // Source.getSize in r180 uses the browser VideoFrame constructor even for
  // plain data images. Exercise it in the same offline browser as the renderer.
  const sizedImage: any = new THREE.Texture();
  const dimensions = new THREE.Vector3(1, 2, 3);
  const empty = sizedImage.source.getSize(dimensions).toArray();
  sizedImage.image = { width: 17, height: 11, depth: 5 };
  const measured = sizedImage.source.getSize(dimensions);
  result["Source.prototype.getSize"] = [
    empty,
    measured === dimensions,
    dimensions.toArray()
  ];
  const w = sizedImage.width,
    h = sizedImage.height,
    d = sizedImage.depth;
  sizedImage.image = { width: 32, height: 8 };
  result["Texture.prototype.width"] = [w, sizedImage.width];
  result["Texture.prototype.height"] = [h, sizedImage.height];
  result["Texture.prototype.depth"] = [d, sizedImage.depth];
  const canvas = THREE.createCanvasElement();
  const width = canvas.width;
  const height = canvas.height;
  const renderer = new THREE.WebGLRenderer({ canvas });
  renderer.setPixelRatio(1.5);
  renderer.setSize(120, 72, false);
  result.createCanvasElement = [
    width,
    height,
    canvas.width,
    canvas.height,
    renderer.domElement === canvas
  ];
  const utils = new THREE.WebGLUtils(renderer.getContext(), renderer.extensions);
  result.WebGLUtils = [
    utils.convert(THREE.FloatType),
    utils.convert(THREE.HalfFloatType),
    utils.convert(THREE.RGBAFormat),
    utils.convert(THREE.DepthStencilFormat)
  ];
  // Repeat the indexed triangle from the C, Lua and JavaScript clients.
  const vertices = new THREE.Float32BufferAttribute([0, 0, 0, 1, 1, 0, -1, 1, 0], 3);
  vertices.setXYZ(1, 4, 2, 0);
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", vertices);
  geometry.setIndex([0, 1, 2]);
  geometry.scale(2, 2, 1);
  const scene = new THREE.Scene();
  scene.add(
    new THREE.Mesh(geometry, new THREE.MeshBasicMaterial({ color: "#ff0000" }))
  );
  const camera = new THREE.PerspectiveCamera(50, 120 / 72, 1, 20);
  camera.position.set(0, 0, 4);
  renderer.render(scene, camera);
  const size = new THREE.Vector2();
  result.WebGLRenderer = [
    renderer.getSize(size).toArray(),
    renderer.getDrawingBufferSize(size).toArray(),
    renderer.getPixelRatio(),
    renderer.info.render.calls,
    renderer.info.render.triangles
  ];
  const frame = renderer.info.render.frame;
  scene.children[0].visible = false;
  renderer.render(scene, camera);
  const hidden = [renderer.info.render.calls, renderer.info.render.triangles];
  scene.children[0].visible = true;
  renderer.render(scene, camera);
  result["WebGLRenderer.instance.render"] = [
    hidden,
    renderer.info.render.calls,
    renderer.info.render.triangles,
    renderer.info.render.frame - frame
  ];
  const sortedScene = new THREE.Scene();
  const visits: number[] = [];
  for (const order of [4, 1, 3, 2]) {
    const part: any = new THREE.Mesh(
      geometry,
      new THREE.MeshBasicMaterial({ transparent: order % 2 === 0 })
    );
    part.renderOrder = order;
    part.onBeforeRender = () => {
      visits.push(order);
    };
    sortedScene.add(part);
  }
  const sorter: any = renderer;
  sorter.setOpaqueSort((a: any, b: any) => b.object.renderOrder - a.object.renderOrder);
  sorter.setTransparentSort((a: any, b: any) => b.renderOrder - a.renderOrder);
  renderer.render(sortedScene, camera);
  sorter.setOpaqueSort(null);
  sorter.setTransparentSort(null);
  renderer.render(sortedScene, camera);
  result["WebGLRenderer.instance.setOpaqueSort"] = [
    visits.slice(0, 2),
    visits.slice(4, 6),
    sortedScene.children[0].renderOrder
  ];
  result["WebGLRenderer.instance.setTransparentSort"] = [
    visits.slice(2, 4),
    visits.slice(6),
    renderer.info.render.calls
  ];
  // Use the browser frame clock for r180 and deliver the same three host
  // frame events through the portable canvas binding on the headless runner.
  const surface: any = canvas;
  const ticks: any[] = [];
  renderer.setAnimationLoop((time: number) => {
    ticks.push("first", Number.isFinite(time));
  });
  for (let tick = 0; tick < 3; tick++) {
    if (surface.props) {
      surface.props.onFrame(16 * (tick + 1));
    } else {
      await new Promise<void>((done) =>
        surface.ownerDocument.defaultView.requestAnimationFrame(() => done())
      );
    }
    if (tick === 0) {
      renderer.setAnimationLoop((time: number) => {
        ticks.push("second", Number.isFinite(time));
      });
    }
    if (tick === 1) {
      renderer.setAnimationLoop(null);
    }
  }
  result["WebGLRenderer.instance.setAnimationLoop"] = ticks;
  const tile = new THREE.WebGLRenderTarget(8, 8);
  const patch = new THREE.PlaneGeometry(1, 1);
  const overlay = new THREE.MeshBasicMaterial({ color: 0x00ff00 });
  const panel: any = new THREE.Mesh(
    patch,
    new THREE.MeshBasicMaterial({ color: 0xff0000 })
  );
  const flat = new THREE.Scene();
  flat.background = new THREE.Color(0x0000ff);
  flat.add(panel);
  const front = new THREE.OrthographicCamera(-1, 1, 1, -1, 0.1, 4);
  front.position.z = 2;
  panel.onAfterRender = () => {
    sorter.renderBufferDirect(front, flat, patch, overlay, panel, {
      start: 0,
      count: 3
    });
  };
  renderer.setRenderTarget(tile);
  renderer.render(flat, front);
  const directPixels = new Uint8Array(8 * 8 * 4);
  renderer.readRenderTargetPixels(tile, 0, 0, 8, 8, directPixels);
  result["WebGLRenderer.instance.renderBufferDirect"] = [
    renderer.info.render.calls,
    renderer.info.render.triangles,
    directPixels.join(",")
  ];
  renderer.setRenderTarget(null);
  tile.dispose();
  const pixels: number[] = [];
  for (let i = 0; i < 64 * 32; i++) {
    pixels.push(0.25);
    pixels.push(i < 64 * 16 ? 0.125 : 0.5);
    pixels.push(0.75);
    pixels.push(1);
  }
  const texture: any = new THREE.DataTexture(
    new THREE.Float32BufferAttribute(pixels, 4).array,
    64,
    32,
    THREE.RGBAFormat,
    THREE.FloatType
  );
  texture.mapping = THREE.EquirectangularReflectionMapping;
  texture.needsUpdate = true;
  const pmrem = new THREE.PMREMGenerator(renderer);
  const target = pmrem.fromEquirectangular(texture);
  const sample = new THREE.Uint16BufferAttribute([0, 0, 0, 0], 4).array;
  const observed: number[] = [];
  // Compare the two hemispheres and verify that the roughest +X texel
  // blends across their boundary. The two filter kernels differ.
  for (let face = 0; face < 2; face++) {
    renderer.readRenderTargetPixels(target, 24, 8 + face * 16, 1, 1, sample);
    for (let i = 0; i < 4; i++) {
      observed.push(Math.round(THREE.DataUtils.fromHalfFloat(sample[i]) * 100));
    }
  }
  renderer.readRenderTargetPixels(target, 296, 8, 1, 1, sample);
  const blurred = THREE.DataUtils.fromHalfFloat(sample[1]);
  result.PMREMGenerator = [
    target.width,
    target.height,
    target.texture.mapping,
    target.texture.type,
    target.texture.name,
    target.texture.generateMipmaps,
    observed,
    blurred > 0.125 && blurred < 0.5
  ];
  const block = new THREE.Uint16BufferAttribute(
    [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4],
    4
  ).array;
  const regions: number[][] = [];
  for (let i = 0; i < 2; i++) {
    renderer.readRenderTargetPixels(target, 24, 8 + 16 * i, 2, 2, block);
    const region: number[] = [];
    for (let j = 0; j < block.length; j++) {
      region.push(block[j]);
    }
    regions.push(region);
  }
  result["WebGLRenderer.instance.readRenderTargetPixels"] = regions;
  result["PMREMGenerator.prototype.fromEquirectangular"] = [
    target.width,
    target.height,
    observed,
    blurred > 0.125 && blurred < 0.5
  ];
  // Eight longitude bands disambiguate the four equatorial faces and their orientation.
  for (let i = 0; i < 64 * 32; i++) {
    texture.image.data[4 * i] = Math.floor((i % 64) / 8) / 8;
  }
  texture.needsUpdate = true;
  const capture = new THREE.WebGLCubeRenderTarget(16);
  const projected = capture.fromEquirectangularTexture(renderer, texture);
  const texel = new Float32Array(4);
  const cubeSamples: number[] = [];
  for (let side = 0; side < 6; side++) {
    for (const y of [3, 12]) {
      renderer.readRenderTargetPixels(capture, 8, y, 1, 1, texel, side);
      cubeSamples.push(texel[0], texel[1], texel[2], texel[3]);
    }
  }
  result["WebGLCubeRenderTarget.prototype.fromEquirectangularTexture"] = [
    projected === capture,
    capture.texture.type,
    capture.texture.minFilter,
    capture.texture.pmremVersion,
    cubeSamples
  ];
  const radiance = pmrem.fromCubemap(capture.texture);
  const radianceSamples: number[] = [];
  for (const y of [8, 24]) {
    renderer.readRenderTargetPixels(radiance, 24, y, 1, 1, sample);
    for (let j = 0; j < 4; j++) {
      radianceSamples.push(sample[j]);
    }
  }
  result["PMREMGenerator.prototype.fromCubemap"] = [
    radiance.width,
    radiance.height,
    radiance.texture.mapping,
    radianceSamples
  ];
  panel.onAfterRender = () => {};
  panel.position.z = -2;
  const lighting: any = pmrem;
  const baked = lighting.fromScene(flat, 0, 0.1, 10, { size: 16 });
  const diffuse: number[] = [];
  for (const y of [8, 24]) {
    renderer.readRenderTargetPixels(baked, 40, y, 1, 1, sample);
    for (let j = 0; j < 4; j++) {
      diffuse.push(sample[j]);
    }
  }
  result["PMREMGenerator.prototype.fromScene"] = [
    baked.width,
    baked.height,
    baked.depthBuffer,
    diffuse,
    renderer.getRenderTarget() === null
  ];
  baked.dispose();
  radiance.dispose();
  capture.dispose();
  target.dispose();
  result["PMREMGenerator.prototype.dispose"] = pmrem.dispose() === undefined;
  // r180 sets this flag in the constructor, but @types/three omits it.
  result["WebGLRenderer.instance.isWebGLRenderer"] = (
    renderer as THREE.WebGLRenderer & { readonly isWebGLRenderer: boolean }
  ).isWebGLRenderer;
  result["WebGLRenderer.prototype.coordinateSystem"] = [
    renderer.coordinateSystem,
    renderer.coordinateSystem === THREE.WebGLCoordinateSystem
  ];
  renderer.setSize(101, 77, true);
  result["WebGLRenderer.instance.setSize"] = [
    canvas.width,
    canvas.height,
    canvas.style.width,
    canvas.style.height
  ];
  const firstRatio = renderer.getPixelRatio();
  renderer.setPixelRatio(1.25);
  result["WebGLRenderer.instance.setPixelRatio"] = [
    canvas.width,
    canvas.height,
    canvas.style.width,
    canvas.style.height
  ];
  const secondRatio = renderer.getPixelRatio();
  renderer.setDrawingBufferSize(43, 27, 1.75);
  result["WebGLRenderer.instance.getPixelRatio"] = [
    firstRatio,
    secondRatio,
    renderer.getPixelRatio()
  ];
  result["WebGLRenderer.instance.setDrawingBufferSize"] = [
    canvas.width,
    canvas.height,
    canvas.style.width,
    canvas.style.height
  ];
  result["WebGLRenderer.instance.getSize"] = [
    renderer.getSize(size) === size,
    size.toArray()
  ];
  canvas.width = 99;
  result["WebGLRenderer.instance.domElement"] = [
    renderer.domElement === canvas,
    renderer.domElement.width,
    renderer.domElement.height
  ];
  result["WebGLRenderer.instance.getDrawingBufferSize"] = [
    renderer.getDrawingBufferSize(size) === size,
    size.toArray()
  ];
  const key = "WebGLRenderer.instance.";
  const state: any = renderer;
  for (const field of [
    "autoClear",
    "autoClearColor",
    "autoClearDepth",
    "autoClearStencil",
    "sortObjects",
    "localClippingEnabled"
  ]) {
    const original = state[field];
    state[field] = !original;
    result[key + field] = [original, state[field]];
    state[field] = original;
  }
  const debug = renderer.debug;
  result[key + "debug"] = [debug.checkShaderErrors, debug.onShaderError === null];
  result[key + "clippingPlanes"] = [
    renderer.clippingPlanes.length,
    renderer.clippingPlanes.push(new THREE.Plane()),
    renderer.clippingPlanes[0].normal.toArray()
  ];
  renderer.clippingPlanes = [];
  const originalSpace = renderer.outputColorSpace;
  renderer.outputColorSpace = THREE.LinearSRGBColorSpace;
  result["WebGLRenderer.prototype.outputColorSpace"] = [
    originalSpace,
    renderer.outputColorSpace
  ];
  renderer.outputColorSpace = originalSpace;
  for (const field of [
    "toneMapping",
    "toneMappingExposure",
    "transmissionResolutionScale"
  ]) {
    const original = state[field];
    state[field] = field === "toneMapping" ? THREE.ReinhardToneMapping : 0.625;
    result[key + field] = [original, state[field]];
    state[field] = original;
  }
  const gl = renderer.getContext();
  result[key + "getContext"] = [
    gl === renderer.getContext(),
    gl.RGBA,
    gl.UNSIGNED_BYTE,
    gl.FLOAT
  ];
  const attrs = renderer.getContextAttributes()!;
  result[key + "getContextAttributes"] = [
    attrs.alpha,
    attrs.depth,
    attrs.stencil,
    attrs.premultipliedAlpha,
    attrs.preserveDrawingBuffer
  ];
  const rect = new THREE.Vector4();
  const initial = renderer.getViewport(rect).toArray();
  renderer.setViewport(2, 3, 9, 11);
  const logical = renderer.getViewport(rect).toArray(),
    physical = renderer.getCurrentViewport(rect).toArray();
  renderer.setViewport(new THREE.Vector4(1, 4, 11, 8));
  result[key + "setViewport"] = [logical, renderer.getViewport(rect).toArray()];
  result[key + "getViewport"] = [
    initial,
    renderer.getViewport(rect) === rect,
    rect.toArray()
  ];
  result[key + "getCurrentViewport"] = [
    physical,
    renderer.getCurrentViewport(rect) === rect,
    rect.toArray()
  ];
  const scissor = renderer.getScissor(rect).toArray();
  renderer.setScissor(3, 1, 7, 5);
  const small = renderer.getScissor(rect).toArray();
  renderer.setScissor(new THREE.Vector4(0, 2, 4, 3));
  result[key + "getScissor"] = [
    scissor,
    renderer.getScissor(rect) === rect,
    rect.toArray()
  ];
  result[key + "setScissor"] = [small, rect.toArray()];
  const prior = renderer.getScissorTest();
  renderer.setScissorTest(true);
  result[key + "getScissorTest"] = [prior, renderer.getScissorTest()];
  renderer.setScissorTest(false);
  result[key + "setScissorTest"] = [
    renderer.getScissorTest(),
    renderer.getScissor(rect).toArray()
  ];
  const color = new THREE.Color();
  const initialAlpha = renderer.getClearAlpha();
  renderer.setClearColor(0xff00ff, 0.25);
  result[key + "getClearColor"] = [
    renderer.getClearColor(color) === color,
    color.getHex()
  ];
  result[key + "getClearAlpha"] = [initialAlpha, renderer.getClearAlpha()];
  renderer.setClearAlpha(0.75);
  result[key + "setClearAlpha"] = [
    renderer.getClearAlpha(),
    renderer.getClearColor(color).getHex()
  ];
  renderer.setClearColor(new THREE.Color(0xff0000));
  result[key + "setClearColor"] = [
    renderer.getClearAlpha(),
    renderer.getClearColor(color).getHex()
  ];
  const output = new THREE.WebGLRenderTarget(4, 2, { stencilBuffer: true });
  const defaultTarget = renderer.getRenderTarget() === null;
  renderer.setRenderTarget(output);
  result[key + "getRenderTarget"] = [
    defaultTarget,
    renderer.getRenderTarget() === output
  ];
  const active = renderer.getCurrentViewport(rect).toArray();
  const rgba = new THREE.Uint8BufferAttribute([0, 0, 0, 0], 4).array;
  function pixel(x: number) {
    renderer.readRenderTargetPixels(output, x, 0, 1, 1, rgba);
    return [rgba[0], rgba[1], rgba[2], rgba[3]];
  }
  renderer.clear();
  const before = pixel(0);
  renderer.setClearColor(0x00ff00);
  renderer.clear(false, true, true);
  result[key + "clear"] = [before, pixel(0)];
  renderer.setScissor(0, 0, 1, 1);
  renderer.setScissorTest(true);
  renderer.clearColor();
  result[key + "clearColor"] = [pixel(0), pixel(3)];
  renderer.setClearColor(0x0000ff);
  renderer.clearDepth();
  result[key + "clearDepth"] = [pixel(0), pixel(3)];
  renderer.clearStencil();
  result[key + "clearStencil"] = [pixel(0), pixel(3)];
  renderer.setScissorTest(false);
  renderer.setRenderTarget(null);
  result[key + "setRenderTarget"] = [
    active,
    renderer.getCurrentViewport(rect).toArray(),
    renderer.getRenderTarget() === null
  ];
  const cube = new THREE.WebGLCubeRenderTarget(8);
  renderer.setRenderTarget(output);
  cube.clear(renderer, true, true, true);
  const faces: number[][] = [];
  for (let i = 0; i < 6; i++) {
    renderer.readRenderTargetPixels(cube, 0, 0, 1, 1, rgba, i);
    faces.push([rgba[0], rgba[1], rgba[2], rgba[3]]);
  }
  const restored = renderer.getRenderTarget() === output;
  renderer.setRenderTarget(cube, 2);
  renderer.setClearColor(0xff0000);
  renderer.clearColor();
  renderer.setRenderTarget(output);
  for (const face of [2, 3]) {
    renderer.readRenderTargetPixels(cube, 0, 0, 1, 1, rgba, face);
    faces.push([rgba[0], rgba[1], rgba[2], rgba[3]]);
  }
  renderer.setRenderTarget(output);
  result["WebGLCubeRenderTarget.prototype.clear"] = [restored, faces];
  renderer.setRenderTarget(cube, 3, 1);
  result[key + "getActiveCubeFace"] = [
    renderer.getActiveCubeFace(),
    renderer.getRenderTarget() === cube
  ];
  result[key + "getActiveMipmapLevel"] = renderer.getActiveMipmapLevel();
  renderer.resetState();
  result[key + "resetState"] = [
    renderer.getRenderTarget() === null,
    renderer.getActiveCubeFace(),
    renderer.getActiveMipmapLevel()
  ];
  const manager = renderer.xr;
  const leftRay = manager.getController(0);
  result[key + "xr"] = [
    manager.enabled,
    manager.isPresenting,
    manager.cameraAutoUpdate,
    leftRay === manager.getController(0),
    leftRay !== manager.getController(1),
    leftRay.visible,
    manager.getControllerGrip(0).matrixAutoUpdate,
    manager.getHand(0).visible
  ];
  const dest = new THREE.WebGLRenderTarget(4, 2);
  renderer.initRenderTarget(dest);
  const row: any = new Uint8Array(16);
  row.fill(99);
  renderer.readRenderTargetPixels(dest, 0, 0, 4, 1, row);
  result[key + "initRenderTarget"] = [
    row.slice().join(","),
    renderer.getRenderTarget() === null
  ];
  const texels = new Uint8Array([
    1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 12, 255
  ]);
  const upload = new THREE.DataTexture(texels, 2, 2);
  let uploads = 0;
  upload.onUpdate = () => {
    uploads++;
  };
  upload.needsUpdate = true;
  renderer.initTexture(upload);
  renderer.initTexture(upload);
  texels[0] = 42;
  renderer.copyTextureToTexture(upload, dest.texture, null, new THREE.Vector2(1, 0));
  renderer.readRenderTargetPixels(dest, 0, 0, 4, 1, row);
  result[key + "initTexture"] = [uploads, row[4], texels[0]];
  const firstRow = row.slice().join(",");
  renderer.readRenderTargetPixels(dest, 0, 1, 4, 1, row);
  result[key + "copyTextureToTexture"] = [firstRow, row.slice().join(",")];
  const grab = new THREE.FramebufferTexture(2, 1);
  renderer.setRenderTarget(dest);
  renderer.copyFramebufferToTexture(grab, new THREE.Vector2(1, 1));
  renderer.setRenderTarget(null);
  renderer.copyTextureToTexture(grab, dest.texture, null, new THREE.Vector2(0, 0));
  renderer.readRenderTargetPixels(dest, 0, 0, 4, 1, row);
  result[key + "copyFramebufferToTexture"] = row.slice().join(",");
  row.fill(98);
  const read = await renderer.readRenderTargetPixelsAsync(dest, 1, 0, 2, 2, row);
  let rejected = false;
  try {
    await renderer.readRenderTargetPixelsAsync(dest, 3, 0, 2, 2, row);
  } catch {
    rejected = true;
  }
  result[key + "readRenderTargetPixelsAsync"] = [
    read === row,
    row.slice().join(","),
    rejected
  ];
  dest.dispose();
  grab.dispose();
  upload.dispose();
  output.dispose();
  cube.dispose();
  result[key + "dispose"] = [
    renderer.dispose() === undefined,
    renderer.domElement === canvas
  ];
  const chunk = THREE.ShaderChunk;
  result.ShaderChunk = [
    chunk.begin_vertex.length,
    chunk.common.indexOf("float pow2"),
    chunk.colorspace_fragment
  ];
  const shader = THREE.ShaderLib.basic;
  result.ShaderLib = [
    shader.vertexShader === chunk.meshbasic_vert,
    shader.fragmentShader.length,
    shader.uniforms.opacity.value,
    shader.uniforms.diffuse.value.getHexString()
  ];
  return result;
}
