import { THREE } from "./reference.ts";

export function textures() {
  const result: any = {};
  const pixels = [0, 0.25, 0.5, 1];
  const src = new THREE.Source({ data: pixels, width: 2, height: 2 });
  const serialized = src.toJSON().url;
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
  return result;
}
