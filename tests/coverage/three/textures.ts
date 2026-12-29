import { THREE } from "./reference.ts";

export function textures() {
  const result: any = {};
  const ctor: any = THREE.Texture;
  const defaults = new ctor();
  result["Texture.DEFAULT_IMAGE"] = [
    ctor.DEFAULT_IMAGE,
    defaults.image === ctor.DEFAULT_IMAGE
  ];
  result["Texture.DEFAULT_MAPPING"] = [ctor.DEFAULT_MAPPING, defaults.mapping];
  result["Texture.DEFAULT_ANISOTROPY"] = [ctor.DEFAULT_ANISOTROPY, defaults.anisotropy];
  const meta: any = { textures: {}, images: {} };
  defaults.name = "grid";
  defaults.repeat.set(3, 2);
  defaults.userData = { tile: 4 };
  const jsonMap = defaults.toJSON(meta);
  const reused = defaults.toJSON(meta) === jsonMap;
  defaults.repeat.x = 7;
  result["Texture.prototype.toJSON"] = [
    reused,
    meta.images[jsonMap.image].url,
    jsonMap.uuid === defaults.uuid,
    jsonMap.image === defaults.source.uuid,
    jsonMap.metadata,
    jsonMap.name,
    jsonMap.repeat,
    jsonMap.wrap,
    jsonMap.userData,
    jsonMap.minFilter,
    defaults.toJSON().repeat
  ];
  const depthMap: any = new THREE.DepthTexture(4, 8);
  const plain = depthMap.toJSON();
  depthMap.compareFunction = THREE.LessCompare;
  const compared = depthMap.toJSON();
  result["DepthTexture.prototype.toJSON"] = [
    plain.compareFunction === undefined,
    compared.compareFunction,
    compared.type,
    compared.format,
    compared.flipY,
    compared.generateMipmaps
  ];
  const pixels = [0, 0.25, 0.5, 1];
  const src = new THREE.Source({ data: pixels, width: 2, height: 2 });
  const serialized = src.toJSON().url;
  const images: any = THREE.ImageUtils;
  result["ImageUtils.getDataURL"] = [
    images.getDataURL({ src: "data:image/svg+xml,%3Csvg%2F%3E" }, "image/jpeg"),
    images.getDataURL({ src: "assets/checker.png" })
  ];
  const linear = THREE.ImageUtils.sRGBToLinear({ data: pixels, width: 1, height: 1 });
  result.ImageUtils = [
    linear.width,
    linear.height,
    Math.round(linear.data[1] * 100000),
    Math.round(linear.data[2] * 100000),
    pixels[2]
  ];
  pixels[0] = 0.75;
  result.Source = [
    serialized.data,
    serialized.type,
    serialized.width,
    src.data.data[0]
  ];
  const tex = new THREE.Texture({ width: 8, height: 4 });
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.MirroredRepeatWrapping;
  tex.repeat.set(2, 3);
  tex.center.set(0.5, 0.5);
  tex.offset.set(0.25, -0.125);
  tex.updateMatrix();
  result.Texture = [
    tex.transformUv(new THREE.Vector2(-0.25, 1)).toArray(),
    tex.transformUv(new THREE.Vector2(1, 0)).toArray(),
    tex.matrix.elements[6],
    tex.matrix.elements[7]
  ];
  const cover = THREE.TextureUtils.cover(tex, 1).offset.toArray();
  const contain = THREE.TextureUtils.contain(tex, 1).repeat.toArray();
  result.TextureUtils = [
    cover,
    contain,
    THREE.TextureUtils.fill(tex).repeat.toArray(),
    THREE.TextureUtils.getByteLength(4, 8, THREE.RGBAFormat, THREE.HalfFloatType),
    THREE.TextureUtils.getByteLength(
      7,
      5,
      THREE.RGB_S3TC_DXT1_Format,
      THREE.UnsignedByteType
    )
  ];
  const data = new THREE.DataTexture(pixels, 1, 1);
  data.offset.set(0.5, 0.75);
  const copy = data.clone();
  data.offset.set(0, 0);
  pixels[2] = 0.625;
  result.DataTexture = [
    data.source === copy.source,
    copy.image.data[2],
    copy.offset.toArray(),
    copy.flipY,
    copy.minFilter
  ];
  const layers = new THREE.DataArrayTexture(pixels, 1, 1, 4);
  layers.addLayerUpdate(3);
  layers.addLayerUpdate(0);
  layers.addLayerUpdate(3);
  const count = layers.layerUpdates.size;
  const marked = layers.layerUpdates.has(3);
  layers.clearLayerUpdates();
  result.DataArrayTexture = [
    count,
    marked,
    layers.layerUpdates.size,
    layers.image.depth
  ];
  const volume = new THREE.Data3DTexture(pixels, 1, 1, 4);
  const volumeCopy = volume.clone();
  pixels[1] = 0.125;
  result.Data3DTexture = [
    volumeCopy.image.depth,
    volumeCopy.image.data[1],
    volume.wrapR,
    volume.unpackAlignment
  ];
  const surface = { width: 8, height: 8 };
  const canvas = new THREE.CanvasTexture(surface);
  const cloned = canvas.clone();
  surface.width = 12;
  result.CanvasTexture = [
    canvas.version,
    cloned.version,
    cloned.image.width,
    cloned.source === canvas.source
  ];
  const faces = [surface, surface, surface, surface, surface, surface];
  const cube = new THREE.CubeTexture(faces);
  const cubeCopy = cube.clone();
  result.CubeTexture = [
    cubeCopy.image === faces,
    cubeCopy.image.length,
    cubeCopy.mapping,
    cube.transformUv(new THREE.Vector2(1, 2)).toArray()
  ];
  const mips = [{ width: 4, height: 4, data: [1, 2, 3, 4, 5, 6, 7, 8] }];
  const compressed = new THREE.CompressedTexture(
    mips,
    4,
    4,
    THREE.RGB_S3TC_DXT1_Format
  );
  const cc = compressed.clone();
  result.CompressedTexture = [
    cc.mipmaps === mips,
    cc.mipmaps[0] === mips[0],
    cc.image.width,
    cc.format,
    cc.generateMipmaps
  ];
  const ca = new THREE.CompressedArrayTexture(
    mips,
    4,
    4,
    3,
    THREE.RGB_S3TC_DXT1_Format
  );
  ca.addLayerUpdate(1);
  ca.addLayerUpdate(1);
  result.CompressedArrayTexture = [
    ca.layerUpdates.has(1),
    ca.layerUpdates.size,
    ca.image.depth,
    ca.format
  ];
  const cm = new THREE.CompressedCubeTexture(faces, THREE.RGB_S3TC_DXT1_Format);
  cm.addUpdateRange(3, 5);
  result.CompressedCubeTexture = [
    cm.image.length,
    cm.mapping,
    cm.updateRanges[0].start,
    cm.updateRanges[0].count,
    cm.transformUv(new THREE.Vector2(-1, 3)).toArray()
  ];
  const depth = new THREE.DepthTexture(16, 4);
  depth.compareFunction = THREE.LessEqualCompare;
  const dc: any = depth.clone();
  result.DepthTexture = [dc.compareFunction, dc.image.height, dc.type, dc.format];
  const handle = { id: 45 };
  const external = new THREE.ExternalTexture(handle);
  const extCopy: any = external.clone();
  handle.id = 29;
  result.ExternalTexture = [
    extCopy.sourceTexture === handle,
    extCopy.sourceTexture.id,
    extCopy.version
  ];
  const frame = new THREE.FramebufferTexture(6, 9);
  frame.addUpdateRange(0, 4);
  const range = frame.updateRanges[0].count;
  frame.clearUpdateRanges();
  result.FramebufferTexture = [
    range,
    frame.updateRanges.length,
    frame.version,
    frame.minFilter,
    frame.image.height
  ];
  const stream = { readyState: 1, HAVE_CURRENT_DATA: 2 };
  const video = new THREE.VideoTexture(stream);
  video.update();
  const before = video.version;
  stream.readyState = 2;
  video.update();
  result.VideoTexture = [before, video.version, video.source.version];
  const frameTexture = new THREE.VideoFrameTexture();
  frameTexture.setFrame(surface);
  frameTexture.setFrame(handle);
  result.VideoFrameTexture = [
    frameTexture.source.data === handle,
    frameTexture.image.id,
    frameTexture.version
  ];
  const rt = new THREE.RenderTarget(4, 5, { count: 2, samples: 4 });
  let disposed = 0;
  rt.addEventListener("dispose", () => {
    disposed++;
  });
  rt.setSize(8, 10);
  rt.setSize(8, 10);
  result.RenderTarget = [
    rt.viewport.toArray(),
    rt.scissor.toArray(),
    rt.samples,
    rt.textures[1].image.width,
    disposed
  ];
  const rt3 = new THREE.RenderTarget3D(2, 3, 4);
  rt3.setSize(4, 5, 6);
  result.RenderTarget3D = [rt3.viewport.toArray(), rt3.depth, rt3.texture.image.depth];
  const gl = new THREE.WebGLRenderTarget(4, 4, { stencilBuffer: true });
  gl.setSize(16, 8);
  result.WebGLRenderTarget = [
    gl.stencilBuffer,
    gl.scissor.toArray(),
    gl.texture.image.height
  ];
  const gl3 = new THREE.WebGL3DRenderTarget(2, 2, 2);
  gl3.setSize(8, 7, 4);
  result.WebGL3DRenderTarget = [
    gl3.texture.image.depth,
    gl3.texture.image.width,
    gl3.viewport.toArray()
  ];
  const arr = new THREE.WebGLArrayRenderTarget(4, 4, 3);
  arr.setSize(8, 16, 2);
  result.WebGLArrayRenderTarget = [
    arr.texture.image.depth,
    arr.texture.image.height,
    arr.viewport.toArray()
  ];
  const cubeRt = new THREE.WebGLCubeRenderTarget(16);
  cubeRt.setSize(32, 32);
  result.WebGLCubeRenderTarget = [
    cubeRt.texture.image.length,
    cubeRt.texture.image[0].width,
    cubeRt.viewport.toArray()
  ];
  const input: any = src;
  result["ImageUtils.sRGBToLinear"] = [
    Math.round(linear.data[1] * 1000000),
    linear.data[3],
    linear.data !== pixels
  ];
  result["Source.instance.data"] = [
    input.data.data === pixels,
    input.data.width,
    input.data.height
  ];
  result["Source.instance.dataReady"] = input.dataReady;
  result["Source.instance.isSource"] = input.isSource;
  result["Source.instance.id"] = [Number.isInteger(input.id), input.id < tex.source.id];
  result["Source.instance.uuid"] = [
    input.uuid.length,
    input.uuid[14],
    input.uuid !== tex.source.uuid
  ];
  const sourceVersion = input.version;
  input.needsUpdate = false;
  const afterFalse = input.version;
  input.needsUpdate = true;
  result["Source.prototype.needsUpdate"] = [afterFalse, input.version];
  result["Source.instance.version"] = [sourceVersion, input.version];
  const json = input.toJSON();
  result["Source.prototype.toJSON"] = [
    json.uuid === input.uuid,
    json.url.type,
    json.url.width,
    json.url.data !== pixels,
    json.url.data[2]
  ];

  const sampler = new THREE.Texture({ width: 16, height: 8 });
  const shared = sampler.clone();
  const next = { width: 12, height: 4 };
  sampler.image = next;
  result["Texture.prototype.image"] = [
    sampler.source.data === next,
    shared.image === next,
    shared.image.width
  ];
  result["Texture.instance.source"] = [
    sampler.source === shared.source,
    tex.source !== sampler.source
  ];
  result["Texture.instance.id"] = [
    Number.isInteger(sampler.id),
    sampler.id < shared.id
  ];
  result["Texture.instance.uuid"] = [
    sampler.uuid.length,
    sampler.uuid[14],
    sampler.uuid !== shared.uuid
  ];
  result["Texture.instance.isTexture"] = [tex.isTexture, shared.isTexture];
  const initialVersion = sampler.version;
  const startSource = sampler.source.version;
  sampler.needsUpdate = false;
  const skipped = sampler.version;
  sampler.needsUpdate = true;
  result["Texture.prototype.needsUpdate"] = [
    skipped,
    sampler.version,
    sampler.source.version - startSource
  ];
  result["Texture.instance.version"] = [
    initialVersion,
    sampler.version,
    shared.version
  ];
  const initialPmrem = sampler.pmremVersion;
  sampler.needsPMREMUpdate = true;
  sampler.needsPMREMUpdate = false;
  result["Texture.prototype.needsPMREMUpdate"] = [
    sampler.pmremVersion,
    sampler.version
  ];
  result["Texture.instance.pmremVersion"] = [
    initialPmrem,
    sampler.pmremVersion,
    shared.pmremVersion
  ];
  sampler.userData.flags = { level: 4 };
  const offset = sampler.offset;
  const transform = sampler.matrix;
  const samplerSettings = {
    offset: new THREE.Vector2(1, 2),
    matrix: new THREE.Matrix3().set(1, 0, 3, 0, 1, 2, 0, 0, 1),
    anisotropy: 4,
    name: "map",
    channel: 2,
    rotation: 0.25,
    premultiplyAlpha: true,
    matrixAutoUpdate: false
  };
  sampler.setValues(samplerSettings);
  result["Texture.prototype.setValues"] = [
    offset === sampler.offset,
    offset.toArray(),
    transform === sampler.matrix,
    transform.elements[6],
    sampler.name
  ];
  const duplicate = sampler.clone();
  sampler.userData.flags.level = 9;
  result["Texture.instance.userData"] = [
    duplicate.userData.flags.level,
    duplicate.userData.flags !== sampler.userData.flags
  ];
  result["Texture.prototype.clone"] = [
    duplicate !== sampler,
    duplicate.source === sampler.source,
    duplicate.offset !== sampler.offset,
    duplicate.offset.toArray()
  ];
  const copied = new THREE.Texture({ width: 1, height: 1 });
  result["Texture.prototype.copy"] = [
    copied.copy(sampler) === copied,
    copied.source === sampler.source,
    copied.matrix !== sampler.matrix,
    copied.matrix.elements[6]
  ];
  result["Texture.instance.name"] = [tex.name, copied.name];
  result["Texture.instance.anisotropy"] = [tex.anisotropy, duplicate.anisotropy];
  result["Texture.instance.center"] = tex.center.toArray();
  result["Texture.instance.offset"] = copied.offset.toArray();
  result["Texture.instance.rotation"] = copied.rotation;
  result["Texture.instance.repeat"] = sampler.repeat.toArray();
  result["Texture.instance.channel"] = [tex.channel, copied.channel];
  result["Texture.instance.matrixAutoUpdate"] = [
    tex.matrixAutoUpdate,
    copied.matrixAutoUpdate
  ];
  result["Texture.instance.premultiplyAlpha"] = [
    tex.premultiplyAlpha,
    copied.premultiplyAlpha
  ];
  result["Texture.instance.colorSpace"] = tex.colorSpace;
  result["Texture.instance.flipY"] = [tex.flipY, data.flipY];
  result["Texture.instance.format"] = tex.format;
  result["Texture.instance.generateMipmaps"] = tex.generateMipmaps;
  result["Texture.instance.internalFormat"] = tex.internalFormat === null;
  result["Texture.instance.magFilter"] = tex.magFilter;
  result["Texture.instance.minFilter"] = tex.minFilter;
  result["Texture.instance.mapping"] = [tex.mapping, cube.mapping];
  result["Texture.instance.onUpdate"] = tex.onUpdate === null;
  result["Texture.instance.type"] = tex.type;
  result["Texture.instance.unpackAlignment"] = tex.unpackAlignment;
  result["Texture.instance.wrapS"] = [tex.wrapS, sampler.wrapS];
  result["Texture.instance.wrapT"] = [tex.wrapT, sampler.wrapT];
  result["Texture.instance.mipmaps"] = [tex.mipmaps.length, compressed.mipmaps.length];
  sampler.rotation = 0;
  sampler.repeat.set(2, 4);
  sampler.offset.set(0.125, 0.25);
  sampler.updateMatrix();
  result["Texture.prototype.updateMatrix"] = [
    sampler.matrix.elements[0],
    sampler.matrix.elements[4],
    sampler.matrix.elements[6],
    sampler.matrix.elements[7]
  ];
  result["Texture.instance.matrix"] = [
    transform === sampler.matrix,
    transform.elements[6]
  ];
  const uv = new THREE.Vector2(0.25, 0.125);
  result["Texture.prototype.transformUv"] = [
    sampler.transformUv(uv) === uv,
    uv.toArray()
  ];
  const pending = sampler.updateRanges;
  sampler.addUpdateRange(2, 4);
  sampler.addUpdateRange(15, 6);
  result["Texture.prototype.addUpdateRange"] = [
    pending.length,
    pending[0].start,
    pending[1].count
  ];
  result["Texture.instance.updateRanges"] = [pending[0].count, pending[1].start];
  sampler.clearUpdateRanges();
  result["Texture.prototype.clearUpdateRanges"] = [
    pending === sampler.updateRanges,
    pending.length
  ];
  let releases = 0;
  sampler.addEventListener("dispose", () => {
    releases++;
  });
  sampler.dispose();
  sampler.dispose();
  result["Texture.prototype.dispose"] = releases;
  result["TextureUtils.cover"] = [
    THREE.TextureUtils.cover(tex, 4) === tex,
    tex.repeat.toArray(),
    tex.offset.toArray()
  ];
  result["TextureUtils.contain"] = [
    THREE.TextureUtils.contain(tex, 4) === tex,
    tex.repeat.toArray(),
    tex.offset.toArray()
  ];
  result["TextureUtils.fill"] = [
    THREE.TextureUtils.fill(tex) === tex,
    tex.repeat.toArray(),
    tex.offset.toArray()
  ];
  result["TextureUtils.getByteLength"] = [
    THREE.TextureUtils.getByteLength(9, 7, THREE.RGBAFormat, THREE.UnsignedByteType),
    THREE.TextureUtils.getByteLength(
      1,
      1,
      THREE.RGB_S3TC_DXT1_Format,
      THREE.UnsignedByteType
    )
  ];

  result["DataTexture.instance.image"] = [
    data.image.data === (pixels as unknown),
    data.image.width,
    data.image.height
  ];
  result["DataTexture.instance.flipY"] = data.flipY;
  result["DataTexture.instance.generateMipmaps"] = data.generateMipmaps;
  result["DataTexture.instance.unpackAlignment"] = data.unpackAlignment;
  result["DataArrayTexture.instance.image"] = [
    layers.image.data === (pixels as unknown),
    layers.image.depth
  ];
  result["DataArrayTexture.instance.flipY"] = layers.flipY;
  result["DataArrayTexture.instance.generateMipmaps"] = layers.generateMipmaps;
  result["DataArrayTexture.instance.wrapR"] = layers.wrapR;
  result["DataArrayTexture.instance.magFilter"] = layers.magFilter;
  result["DataArrayTexture.instance.minFilter"] = layers.minFilter;
  result["DataArrayTexture.instance.unpackAlignment"] = layers.unpackAlignment;
  result["DataArrayTexture.instance.layerUpdates"] = [
    count,
    marked,
    layers.layerUpdates.size
  ];
  layers.addLayerUpdate(2);
  layers.addLayerUpdate(2);
  result["DataArrayTexture.prototype.addLayerUpdate"] = [
    layers.layerUpdates.has(2),
    layers.layerUpdates.size
  ];
  layers.clearLayerUpdates();
  result["DataArrayTexture.prototype.clearLayerUpdates"] = [
    layers.layerUpdates.has(2),
    layers.layerUpdates.size
  ];
  result["Data3DTexture.instance.image"] = [
    volume.image.data === (pixels as unknown),
    volume.image.depth
  ];
  result["Data3DTexture.instance.flipY"] = volume.flipY;
  result["Data3DTexture.instance.generateMipmaps"] = volume.generateMipmaps;
  result["Data3DTexture.instance.wrapR"] = volume.wrapR;
  result["Data3DTexture.instance.magFilter"] = volume.magFilter;
  result["Data3DTexture.instance.minFilter"] = volume.minFilter;
  result["Data3DTexture.instance.unpackAlignment"] = volume.unpackAlignment;
  result["CompressedTexture.instance.flipY"] = compressed.flipY;
  result["CompressedTexture.instance.generateMipmaps"] = compressed.generateMipmaps;
  result["CompressedTexture.instance.image"] = [
    compressed.image.width,
    compressed.image.height
  ];
  result["CompressedTexture.instance.mipmaps"] = [
    compressed.mipmaps.length,
    compressed.mipmaps[0] === mips[0]
  ];
  result["CompressedArrayTexture.instance.wrapR"] = ca.wrapR;
  result["CompressedArrayTexture.instance.layerUpdates"] = [
    ca.layerUpdates.has(1),
    ca.layerUpdates.size
  ];
  ca.addLayerUpdate(2);
  result["CompressedArrayTexture.prototype.addLayerUpdate"] = [
    ca.layerUpdates.size,
    ca.layerUpdates.has(2)
  ];
  ca.clearLayerUpdates();
  result["CompressedArrayTexture.prototype.clearLayerUpdates"] = [
    ca.layerUpdates.size,
    ca.layerUpdates.has(1)
  ];
  result["CompressedCubeTexture.instance.image"] = [
    cm.image.length,
    cm.image[0] === surface
  ];
  result["CubeTexture.instance.flipY"] = cube.flipY;
  const newFaces = faces.slice();
  cube.images = newFaces;
  result["CubeTexture.prototype.images"] = [
    cube.images === newFaces,
    cube.image === newFaces,
    cube.source.data === newFaces
  ];
  result["DepthTexture.instance.compareFunction"] = dc.compareFunction;
  result["DepthTexture.instance.flipY"] = dc.flipY;
  result["DepthTexture.instance.generateMipmaps"] = dc.generateMipmaps;
  const depthCopy: any = new THREE.DepthTexture(1, 1);
  result["DepthTexture.prototype.copy"] = [
    depthCopy.copy(depth) === depthCopy,
    depthCopy.image !== depth.image,
    depthCopy.source !== depth.source,
    depthCopy.image.width,
    depthCopy.compareFunction
  ];
  result["ExternalTexture.instance.sourceTexture"] = external.sourceTexture === handle;
  result["ExternalTexture.prototype.copy"] = [
    extCopy.copy(external) === extCopy,
    extCopy.sourceTexture === handle
  ];
  result["FramebufferTexture.instance.generateMipmaps"] = frame.generateMipmaps;
  result["FramebufferTexture.instance.magFilter"] = frame.magFilter;
  result["FramebufferTexture.instance.minFilter"] = frame.minFilter;
  result["VideoTexture.prototype.update"] = [before, video.version];
  result["VideoTexture.instance.generateMipmaps"] = video.generateMipmaps;
  result["VideoFrameTexture.prototype.setFrame"] = [
    frameTexture.image === handle,
    frameTexture.version
  ];
  const attached: any = rt;
  result["Texture.instance.isRenderTargetTexture"] = [
    tex.isRenderTargetTexture,
    rt.texture.isRenderTargetTexture
  ];
  result["Texture.instance.renderTarget"] = [
    tex.renderTarget === null,
    rt.texture.renderTarget === rt
  ];
  result["Texture.instance.isArrayTexture"] = [
    tex.isArrayTexture,
    arr.texture.isArrayTexture
  ];
  result["RenderTarget.instance.width"] = rt.width;
  result["RenderTarget.instance.height"] = rt.height;
  result["RenderTarget.instance.depth"] = rt.depth;
  result["RenderTarget.instance.isRenderTarget"] = rt.isRenderTarget;
  result["RenderTarget.instance.samples"] = rt.samples;
  result["RenderTarget.instance.depthBuffer"] = rt.depthBuffer;
  result["RenderTarget.instance.stencilBuffer"] = [rt.stencilBuffer, gl.stencilBuffer];
  result["RenderTarget.instance.resolveDepthBuffer"] = rt.resolveDepthBuffer;
  result["RenderTarget.instance.resolveStencilBuffer"] = rt.resolveStencilBuffer;
  result["RenderTarget.instance.multiview"] = attached.multiview;
  result["RenderTarget.instance.scissorTest"] = rt.scissorTest;
  result["RenderTarget.instance.viewport"] = rt.viewport.toArray();
  result["RenderTarget.instance.scissor"] = rt.scissor.toArray();
  result["RenderTarget.instance.textures"] = [
    rt.textures.length,
    rt.textures[0] !== rt.textures[1],
    rt.textures[0].source === rt.textures[1].source,
    rt.textures[1].version,
    rt.textures[1].source.version
  ];
  result["RenderTarget.prototype.setSize"] = [
    disposed,
    rt.texture.image.width,
    rt.textures[1].image.height
  ];
  attached.depthTexture = depth;
  const bound = attached.depthTexture.renderTarget === rt;
  attached.depthTexture = dc;
  result["RenderTarget.prototype.depthTexture"] = [
    bound,
    attached.depthTexture === dc,
    dc.renderTarget === rt,
    depth.renderTarget === null
  ];
  const clonedTarget = rt.clone();
  clonedTarget.setSize(7, 9);
  result["RenderTarget.prototype.clone"] = [
    clonedTarget.textures.length,
    clonedTarget.texture !== rt.texture,
    clonedTarget.texture.image !== rt.texture.image,
    clonedTarget.texture.image.width,
    rt.texture.image.width,
    clonedTarget.depthTexture !== rt.depthTexture
  ];
  const copiedTarget = new THREE.RenderTarget(1, 1);
  result["RenderTarget.prototype.copy"] = [
    copiedTarget.copy(rt) === copiedTarget,
    copiedTarget.viewport.toArray(),
    copiedTarget.samples,
    copiedTarget.textures[1].renderTarget === copiedTarget,
    copiedTarget.textures[1].source !== rt.textures[1].source
  ];
  const replacement = rt.textures[1];
  copiedTarget.texture = replacement;
  result["RenderTarget.prototype.texture"] = [
    copiedTarget.texture === replacement,
    copiedTarget.textures[0] === replacement
  ];
  rt.dispose();
  result["RenderTarget.prototype.dispose"] = disposed;
  const canvasVersion = canvas.version;
  canvas.needsUpdate = true;
  result["CanvasTexture.instance.needsUpdate"] = [
    canvasVersion,
    canvas.version,
    canvas.source.version
  ];
  const framebufferVersion = frame.version;
  frame.needsUpdate = true;
  result["FramebufferTexture.instance.needsUpdate"] = [
    framebufferVersion,
    frame.version,
    frame.source.version
  ];
  const streamCopy = video.clone();
  result["VideoTexture.prototype.clone"] = [
    streamCopy !== video,
    streamCopy.source === video.source,
    streamCopy.version,
    streamCopy.image === (stream as unknown)
  ];
  const frameCopy = frameTexture.clone();
  result["VideoFrameTexture.prototype.clone"] = [
    frameCopy !== frameTexture,
    frameCopy.source === frameTexture.source,
    frameCopy.version,
    frameCopy.image === (handle as unknown)
  ];
  const frameVersion = frameTexture.version;
  frameTexture.update();
  result["VideoFrameTexture.prototype.update"] = [
    frameVersion,
    frameTexture.version,
    frameTexture.source.version
  ];
  let requests = 0;
  let cancelled = 0;
  let releasesOfVideo = 0;
  let nextFrame: any;
  const playback = {
    readyState: 4,
    HAVE_CURRENT_DATA: 2,
    requestVideoFrameCallback: (cb: any) => {
      nextFrame = cb;
      requests += 1;
      return requests;
    },
    cancelVideoFrameCallback: (id: number) => {
      cancelled = id;
    }
  };
  const playbackTexture = new THREE.VideoTexture(playback);
  playbackTexture.addEventListener("dispose", () => {
    releasesOfVideo += 1;
  });
  playbackTexture.update();
  const early = playbackTexture.version;
  nextFrame();
  playbackTexture.dispose();
  result["VideoTexture.prototype.dispose"] = [
    early,
    playbackTexture.version,
    playbackTexture.source.version,
    requests,
    cancelled,
    releasesOfVideo
  ];
  result["CompressedCubeTexture.instance.isCubeTexture"] = (cm as any).isCubeTexture;
  result["CanvasTexture.instance.isCanvasTexture"] = (canvas as any).isCanvasTexture;
  result["CompressedArrayTexture.instance.isCompressedArrayTexture"] = (
    ca as any
  ).isCompressedArrayTexture;
  result["CompressedCubeTexture.instance.isCompressedCubeTexture"] = (
    cm as any
  ).isCompressedCubeTexture;
  result["CompressedTexture.instance.isCompressedTexture"] = (
    compressed as any
  ).isCompressedTexture;
  result["CubeTexture.instance.isCubeTexture"] = (cube as any).isCubeTexture;
  result["Data3DTexture.instance.isData3DTexture"] = (volume as any).isData3DTexture;
  result["DataArrayTexture.instance.isDataArrayTexture"] = (
    layers as any
  ).isDataArrayTexture;
  result["DataTexture.instance.isDataTexture"] = (data as any).isDataTexture;
  result["DepthTexture.instance.isDepthTexture"] = (depth as any).isDepthTexture;
  result["ExternalTexture.instance.isExternalTexture"] = (
    external as any
  ).isExternalTexture;
  result["FramebufferTexture.instance.isFramebufferTexture"] = (
    frame as any
  ).isFramebufferTexture;
  result["VideoFrameTexture.instance.isVideoFrameTexture"] = (
    frameTexture as any
  ).isVideoFrameTexture;
  result["VideoTexture.instance.isVideoTexture"] = (video as any).isVideoTexture;
  result["RenderTarget3D.instance.isRenderTarget3D"] = (rt3 as any).isRenderTarget3D;
  result["RenderTarget3D.instance.depth"] = [rt3.depth, rt3.texture.image.depth];
  result["RenderTarget3D.instance.texture"] = [
    (rt3.texture as any).isData3DTexture,
    rt3.texture.isRenderTargetTexture,
    rt3.texture.renderTarget === null,
    rt3.texture.image.width,
    rt3.texture.image.height
  ];
  result["WebGL3DRenderTarget.instance.isWebGL3DRenderTarget"] = (
    gl3 as any
  ).isWebGL3DRenderTarget;
  result["WebGL3DRenderTarget.instance.depth"] = [gl3.depth, gl3.texture.image.depth];
  result["WebGL3DRenderTarget.instance.texture"] = [
    (gl3.texture as any).isData3DTexture,
    gl3.texture.isRenderTargetTexture,
    gl3.texture.renderTarget === null,
    gl3.texture.image.width,
    gl3.texture.image.height
  ];
  result["WebGLArrayRenderTarget.instance.isWebGLArrayRenderTarget"] = (
    arr as any
  ).isWebGLArrayRenderTarget;
  result["WebGLArrayRenderTarget.instance.depth"] = [
    arr.depth,
    arr.texture.image.depth
  ];
  result["WebGLArrayRenderTarget.instance.texture"] = [
    (arr.texture as any).isDataArrayTexture,
    arr.texture.isRenderTargetTexture,
    arr.texture.renderTarget === null,
    arr.texture.image.width,
    arr.texture.image.height
  ];
  result["WebGLCubeRenderTarget.instance.isWebGLCubeRenderTarget"] = (
    cubeRt as any
  ).isWebGLCubeRenderTarget;
  result["WebGLRenderTarget.instance.isWebGLRenderTarget"] = (
    gl as any
  ).isWebGLRenderTarget;
  result["WebGLCubeRenderTarget.instance.texture"] = [
    cubeRt.texture.image.length,
    cubeRt.texture.image[0] === cubeRt.texture.image[5],
    cubeRt.texture.isRenderTargetTexture,
    cubeRt.texture.renderTarget === null
  ];
  return result;
}
