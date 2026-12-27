import * as THREE from "three";

export function providers() {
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
  target.dispose();
  pmrem.dispose();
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
  renderer.dispose();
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
