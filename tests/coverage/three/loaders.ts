import { THREE } from "./reference.ts";

export function loaders() {
  const result: any = {};
  result.LoaderUtils = [
    THREE.LoaderUtils.extractUrlBase("media/models/scene.json"),
    THREE.LoaderUtils.extractUrlBase("plane.json"),
    THREE.LoaderUtils.resolveURL("/maps/soil", "https://ziran-lang.org/scenes/"),
    THREE.LoaderUtils.resolveURL("sky", "assets/")
  ];
  let started = 0;
  let ended = 0;
  let loaded = 0;
  let error = "";
  const manager = new THREE.LoadingManager(
    () => {
      ended++;
    },
    (url: string, done: number, total: number) => {
      loaded += done * 10 + total;
    },
    (url: string) => {
      error = url;
    }
  );
  manager.onStart = (url: string, count: number, total: number) => {
    started += total;
  };
  manager.itemStart("a");
  manager.itemStart("b");
  manager.itemEnd("a");
  manager.itemError("b");
  manager.itemEnd("b");
  result.LoadingManager = [started, ended, loaded, error];
  const defaults = THREE.DefaultLoadingManager;
  defaults.setURLModifier((url: string) => "shared/" + url);
  const loader = new THREE.Loader();
  result.DefaultLoadingManager = [
    loader.manager === defaults,
    loader.manager.resolveURL("test")
  ];
  defaults.setURLModifier((url: string) => url);
  loader
    .setResourcePath("models/")
    .setCrossOrigin("use-credentials")
    .setWithCredentials(true);
  result.Loader = [loader.resourcePath, loader.crossOrigin, loader.withCredentials];
  const cache = THREE.Cache;
  cache.enabled = true;
  cache.add("palette", [4, 5, 6]);
  const item = cache.get("palette");
  cache.remove("palette");
  result.Cache = [item[1], cache.get("palette") === undefined];
  const requests: string[] = [];
  const assets = new THREE.LoadingManager();
  assets.setURLModifier((url: string) => {
    requests.push(url);
    return "shared/" + url;
  });
  cache.add("file:shared/models/tree.json", { height: 4 });
  const file = new THREE.FileLoader(assets);
  file.setPath("models/");
  file.setMimeType("application/json").setResponseType("json");
  const tree: any = file.load("tree.json");
  result.FileLoader = [tree.height, file.responseType, file.mimeType, requests[0]];
  const image = { width: 4, height: 3, complete: true };
  cache.add("image:shared/maps/tile", image);
  const images = new THREE.ImageLoader(assets);
  images.setPath("maps/");
  result.ImageLoader = [images.load("tile") === image, requests[1]];
  const bitmap = new THREE.ImageBitmapLoader(assets);
  bitmap.setOptions({ imageOrientation: "flipY" });
  cache.add("image-bitmap:shared/tile", image);
  result.ImageBitmapLoader = [
    bitmap.load("tile") === image,
    bitmap.options.imageOrientation,
    requests[2]
  ];
  const textures = new THREE.TextureLoader(assets);
  textures.setPath("maps/");
  const tex = textures.load("tile");
  result.TextureLoader = [requests[3], tex.mapping, tex.wrapS];
  const cubes = new THREE.CubeTextureLoader(assets);
  cubes.setPath("maps/");
  const cube = cubes.load(["tile", "tile", "tile", "tile", "tile", "tile"]);
  result.CubeTextureLoader = [requests.length, requests[9], cube.mapping, cube.flipY];
  const raw = new THREE.DataTextureLoader(assets);
  raw.setPath("data/").setRequestHeader({ Accept: "application/octet-stream" });
  result.DataTextureLoader = [
    raw.manager.resolveURL(raw.path + "density"),
    raw.requestHeader.Accept
  ];
  const compressed = new THREE.CompressedTextureLoader(assets);
  compressed.setPath("mips/").setWithCredentials(true);
  result.CompressedTextureLoader = [
    compressed.manager.resolveURL(compressed.path + "atlas.dds"),
    compressed.withCredentials
  ];
  const audio = new THREE.AudioLoader(assets);
  audio
    .setPath("sfx/")
    .setResourcePath("media/")
    .setRequestHeader({ Accept: "audio/wav" });
  result.AudioLoader = [
    audio.manager.resolveURL(audio.path + "step.wav"),
    audio.resourcePath,
    audio.requestHeader.Accept
  ];
  const parser = new THREE.AnimationLoader();
  const clips = parser.parse([
    {
      name: "slide",
      duration: -1,
      fps: 24,
      tracks: [
        { name: ".position[x]", type: "number", times: [0, 48], values: [0, 16] }
      ]
    }
  ]);
  result.AnimationLoader = [
    clips[0].duration,
    clips[0].tracks[0].createInterpolant().evaluate(0.5)[0],
    clips[0].name
  ];
  const geo = new THREE.BufferGeometryLoader().parse({
    data: {
      index: { type: "Uint16Array", array: [0, 1, 2] },
      attributes: {
        position: {
          type: "Float32Array",
          itemSize: 3,
          array: [0, 0, 0, 1, 0, 0, 0, 1, 0]
        }
      }
    }
  });
  geo.translate(2, 3, 4);
  const index: any = geo.getIndex();
  result.BufferGeometryLoader = [
    geo.getAttribute("position").getY(2),
    index.getX(1),
    geo.getAttribute("position").count
  ];
  const material: any = new THREE.MaterialLoader().parse({
    type: "MeshPhongMaterial",
    color: 0x5522ff,
    opacity: 0.25,
    transparent: true,
    shininess: 37
  });
  result.MaterialLoader = [
    material.color.getHexString(),
    material.opacity,
    material.shininess,
    material.transparent
  ];
  const scene = new THREE.ObjectLoader().parse({
    object: {
      type: "Scene",
      uuid: "scene",
      children: [{ type: "Group", uuid: "child", position: [5, 6, 7], name: "leaf" }]
    }
  });
  const children: any = scene.children;
  result.ObjectLoader = [
    children[0].position.toArray(),
    children[0].name,
    children[0].parent === scene
  ];
  cache.clear();
  cache.enabled = false;
  return result;
}
