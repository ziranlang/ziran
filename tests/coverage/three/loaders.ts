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
  result["LoaderUtils.extractUrlBase"] = [
    THREE.LoaderUtils.extractUrlBase("plain"),
    THREE.LoaderUtils.extractUrlBase("folder/a/scene")
  ];
  result["LoaderUtils.resolveURL"] = [
    THREE.LoaderUtils.resolveURL("/maps/soil", "HTTPS://ziran-lang.org/scenes/"),
    THREE.LoaderUtils.resolveURL("data:text/plain,value", "local/"),
    THREE.LoaderUtils.resolveURL("data:draft", "local/"),
    THREE.LoaderUtils.resolveURL("//ziran-lang.org/map", "local/"),
    THREE.LoaderUtils.resolveURL("blob:local", "local/")
  ];
  const trace: string[] = [];
  manager.onStart = (url: string, done: number, total: number) => {
    trace.push("start/" + url + "/" + done + "/" + total);
  };
  manager.onProgress = (url: string, done: number, total: number) => {
    trace.push("progress/" + url + "/" + done + "/" + total);
    if (url === "root") {
      manager.itemStart("child");
    }
  };
  manager.onLoad = () => {
    trace.push("complete");
  };
  manager.itemStart("root");
  result["LoadingManager.instance.itemStart"] = trace.slice();
  manager.itemEnd("root");
  result["LoadingManager.instance.itemEnd"] = trace.slice();
  manager.itemError("child");
  result["LoadingManager.instance.itemError"] = error;
  manager.itemEnd("child");
  result["LoadingManager.instance.onStart"] = [started, trace[0]];
  result["LoadingManager.instance.onProgress"] = [loaded, trace[1], trace[2]];
  result["LoadingManager.instance.onError"] = error;
  result["LoadingManager.instance.onLoad"] = [ended, trace];
  result["LoadingManager.instance.setURLModifier"] =
    manager.setURLModifier((url: string) => "map/" + url) === manager;
  result["LoadingManager.instance.resolveURL"] = manager.resolveURL("sample");
  const pattern = /\.xyz$/gi;
  const other = /scene/;
  result["LoadingManager.instance.addHandler"] =
    manager.addHandler(pattern, file).addHandler(other, images) === manager;
  result["LoadingManager.instance.getHandler"] = [
    manager.getHandler("scene.xyz") === file,
    manager.getHandler("scene.XYZ") === file,
    manager.getHandler("scene.png") === images,
    manager.getHandler("empty") === null
  ];
  result["LoadingManager.instance.removeHandler"] = [
    manager.removeHandler(pattern) === manager,
    manager.getHandler("scene.xyz") === images
  ];
  const defaultTrace: string[] = [];
  defaults.onStart = (url: string) => {
    defaultTrace.push("start/" + url);
  };
  defaults.onProgress = (url: string) => {
    defaultTrace.push("progress/" + url);
  };
  defaults.onError = (url: string) => {
    defaultTrace.push("error/" + url);
  };
  defaults.onLoad = () => {
    defaultTrace.push("complete");
  };
  defaults.itemStart("one");
  defaults.itemStart("two");
  result["DefaultLoadingManager.itemStart"] = defaultTrace.slice();
  defaults.itemEnd("two");
  result["DefaultLoadingManager.itemEnd"] = defaultTrace.slice();
  defaults.itemError("one");
  result["DefaultLoadingManager.itemError"] = defaultTrace.slice();
  defaults.itemEnd("one");
  result["DefaultLoadingManager.onStart"] = defaultTrace[0];
  result["DefaultLoadingManager.onProgress"] = [defaultTrace[1], defaultTrace[3]];
  result["DefaultLoadingManager.onError"] = defaultTrace[2];
  result["DefaultLoadingManager.onLoad"] = defaultTrace[4];
  result["DefaultLoadingManager.setURLModifier"] =
    defaults.setURLModifier((url: string) => "../../" + url) === defaults;
  result["DefaultLoadingManager.resolveURL"] = defaults.resolveURL("model");
  defaults.setURLModifier();
  result["DefaultLoadingManager.addHandler"] =
    defaults.addHandler(pattern, images) === defaults;
  result["DefaultLoadingManager.getHandler"] = [
    defaults.getHandler("file.xyz") === images,
    defaults.getHandler("file.png") === null
  ];
  result["DefaultLoadingManager.removeHandler"] = [
    defaults.removeHandler(pattern) === defaults,
    defaults.getHandler("file.xyz") === null
  ];
  const restore: any = defaults;
  restore.onStart = undefined;
  restore.onProgress = undefined;
  restore.onLoad = undefined;
  restore.onError = undefined;
  result["Loader.DEFAULT_MATERIAL_NAME"] = THREE.Loader.DEFAULT_MATERIAL_NAME;
  const headers = { Accept: "application/json" };
  result["Loader.prototype.setRequestHeader"] =
    loader.setRequestHeader(headers) === loader;
  result["Loader.prototype.setPath"] = loader.setPath("objects/") === loader;
  result["Loader.prototype.setResourcePath"] =
    loader.setResourcePath("assets/") === loader;
  result["Loader.prototype.setWithCredentials"] =
    loader.setWithCredentials(false) === loader;
  result["Loader.prototype.setCrossOrigin"] =
    loader.setCrossOrigin("anonymous") === loader;
  result["Loader.instance.manager"] = loader.manager === defaults;
  result["Loader.instance.crossOrigin"] = loader.crossOrigin;
  result["Loader.instance.path"] = loader.path;
  result["Loader.instance.resourcePath"] = loader.resourcePath;
  result["Loader.instance.withCredentials"] = loader.withCredentials;
  result["Loader.instance.requestHeader"] = [
    loader.requestHeader === headers,
    loader.requestHeader.Accept
  ];
  result["FileLoader.prototype.setMimeType"] = file.setMimeType("text/plain") === file;
  result["FileLoader.prototype.setResponseType"] =
    file.setResponseType("text") === file;
  result["FileLoader.instance.mimeType"] = file.mimeType;
  result["FileLoader.instance.responseType"] = file.responseType;
  const secondImage = { width: 8, height: 4, complete: true };
  cache.add("file:shared/models/info.txt", "oak");
  cache.add("image:shared/maps/leaf", secondImage);
  cache.add("image-bitmap:shared/leaf", secondImage);
  result["FileLoader.prototype.load"] = [
    file.load("info.txt"),
    requests[requests.length - 1]
  ];
  result["ImageLoader.prototype.load"] = [
    images.load("leaf") === secondImage,
    requests[requests.length - 1]
  ];
  result["ImageBitmapLoader.prototype.load"] = [
    bitmap.load("leaf") === secondImage,
    requests[requests.length - 1]
  ];
  result["ImageBitmapLoader.instance.isImageBitmapLoader"] = bitmap.isImageBitmapLoader;
  result["ImageBitmapLoader.prototype.setOptions"] =
    bitmap.setOptions({ premultiplyAlpha: "none" }) === bitmap;
  result["ImageBitmapLoader.instance.options"] = bitmap.options.premultiplyAlpha;
  result["TextureLoader.prototype.load"] = [tex.mapping, tex.wrapS, requests[3]];
  result["CubeTextureLoader.prototype.load"] = [
    cube.mapping,
    cube.flipY,
    requests.slice(4, 10)
  ];
  result["AnimationLoader.prototype.parse"] = [
    clips[0].tracks[0].times[1],
    clips[0].duration
  ];
  result["BufferGeometryLoader.prototype.parse"] = [
    geo.getAttribute("position").getX(1),
    index.getX(2)
  ];
  const parserMaterial = new THREE.MaterialLoader();
  const materialAPI: any = THREE.MaterialLoader;
  const textureMap = { oak: tex };
  result["MaterialLoader.createMaterialFromType"] =
    materialAPI.createMaterialFromType("MeshPhongMaterial").shininess;
  result["MaterialLoader.prototype.createMaterialFromType"] =
    parserMaterial.createMaterialFromType("LineDashedMaterial").type;
  result["MaterialLoader.prototype.setTextures"] =
    parserMaterial.setTextures(textureMap) === parserMaterial;
  result["MaterialLoader.instance.textures"] = parserMaterial.textures === textureMap;
  const oak: any = {
    uuid: "oak-id",
    type: "MeshPhongMaterial",
    map: "oak",
    color: 0x334455,
    shininess: 9
  };
  const restored: any = parserMaterial.parse(oak);
  result["MaterialLoader.prototype.parse"] = [
    restored.map === tex,
    oak.map,
    restored.color.getHexString(),
    restored.shininess
  ];
  const reader = new THREE.ObjectLoader();
  const library: any = reader.parseMaterials(
    [oak, { uuid: "oak-id", type: "MeshPhongMaterial", shininess: 3 }],
    textureMap
  );
  result["ObjectLoader.prototype.parseMaterials"] = [
    library["oak-id"].map === tex,
    library["oak-id"].shininess
  ];
  const animations = [
    {
      uuid: "turn-id",
      name: "turn",
      duration: -1,
      fps: 2,
      tracks: [{ name: ".rotation[y]", type: "number", times: [0, 8], values: [0, 2] }]
    }
  ];
  const byName = reader.parseAnimations(animations);
  result["ObjectLoader.prototype.parseAnimations"] = [
    byName["turn-id"].name,
    byName["turn-id"].duration
  ];
  const node = {
    uuid: "pivot",
    type: "Group",
    animations: ["turn-id"],
    position: [1, 2, 3]
  };
  // r180 accepts textures before animations. The declaration lists four arguments.
  const sceneParser: any = reader;
  const resources = {
    geometries: [
      {
        type: "BoxGeometry",
        uuid: "box",
        name: "crate",
        width: 2,
        height: 4,
        depth: 3,
        userData: { id: 9 }
      },
      {
        type: "BufferGeometry",
        uuid: "edge",
        data: {
          attributes: {
            position: { type: "Float32Array", itemSize: 3, array: [0, 1, 2, 3, 4, 5] }
          },
          index: { type: "Uint16Array", array: [1, 0] },
          groups: [{ start: 0, count: 2, materialIndex: 3 }]
        }
      }
    ],
    images: [
      {
        uuid: "pixels",
        url: { type: "Uint8Array", width: 1, height: 1, data: [12, 259, -1, 128] }
      },
      { uuid: "blank", url: {} }
    ],
    textures: [
      {
        uuid: "ink",
        image: "pixels",
        name: "ink map",
        wrap: [1000, 1002],
        repeat: [2, 3],
        offset: [0.5, 0.25],
        rotation: 0.75,
        channel: 1,
        flipY: true
      },
      { uuid: "paper", image: "pixels" },
      { uuid: "empty", image: "blank" }
    ],
    materials: [{ uuid: "paint", type: "MeshBasicMaterial", map: "ink" }],
    object: {
      type: "Group",
      uuid: "root",
      children: [
        { type: "Mesh", uuid: "left", geometry: "box", material: "paint" },
        { type: "Mesh", uuid: "right", geometry: "box", material: "paint" }
      ]
    }
  };
  const parts = sceneParser.parseGeometries(resources.geometries, {});
  result["ObjectLoader.prototype.parseGeometries"] = [
    parts.box.name,
    parts.box.parameters.width,
    parts.box.userData.id,
    parts.edge.uuid,
    parts.edge.getAttribute("position").getZ(1),
    parts.edge.getIndex().getX(0),
    parts.edge.groups[0].materialIndex
  ];
  const sources = sceneParser.parseImages(resources.images);
  const pixel = sources.pixels.data;
  result["ObjectLoader.prototype.parseImages"] = [
    sources.pixels.isSource,
    pixel.width,
    pixel.height,
    pixel.data[1],
    pixel.data[2],
    pixel.data !== resources.images[0].url.data,
    sources.blank.data === null
  ];
  const maps = sceneParser.parseTextures(resources.textures, sources);
  const pair = sceneParser.parse(resources).children;
  result["ObjectLoader.prototype.parseTextures"] = [
    maps.ink.isDataTexture,
    maps.ink.name,
    maps.ink.image === pixel,
    maps.ink.source === maps.paper.source,
    maps.ink.version,
    maps.empty.version,
    maps.ink.wrapS,
    maps.ink.wrapT,
    maps.ink.repeat.toArray(),
    maps.ink.offset.toArray(),
    maps.ink.rotation,
    maps.ink.channel,
    maps.ink.flipY,
    pair[0].geometry === pair[1].geometry,
    pair[0].material === pair[1].material,
    pair[0].material.map.image.data[0]
  ];
  const pivot = sceneParser.parseObject(node, {}, {}, {}, byName);
  result["ObjectLoader.prototype.parseObject"] = [
    pivot.uuid,
    pivot.position.toArray(),
    pivot.animations[0] === byName["turn-id"]
  ];
  const loadedScene = reader.parse({
    object: { uuid: "root", type: "Scene", children: [node] },
    animations
  });
  result["ObjectLoader.prototype.parse"] = [
    loadedScene.children[0].animations[0].uuid,
    loadedScene.children[0].parent === loadedScene
  ];
  const keys = Object.keys(cache.files);
  result["Cache.files"] = keys.includes("image:shared/maps/tile");
  result["Cache.remove"] = [
    keys.includes("palette"),
    cache.get("palette") === undefined
  ];
  result["Cache.get"] = cache.get("image:shared/maps/tile") === image;
  cache.add("other", image);
  result["Cache.add"] = cache.get("other") === image;
  cache.clear();
  result["Cache.clear"] = Object.keys(cache.files).length;
  cache.enabled = false;
  cache.add("disabled", image);
  result["Cache.enabled"] = [
    cache.enabled,
    cache.get("disabled") === undefined,
    Object.keys(cache.files).length
  ];
  function cancellation(owner: any, key: string) {
    const original = owner[key];
    const events: string[] = [];
    const clean = original.signal.aborted;
    original.signal.addEventListener("abort", (event: any) => {
      events.push(event.type);
    });
    const self = owner.abort() === owner;
    original.abort();
    return [
      clean,
      self,
      original.signal.aborted,
      original.signal.reason.name,
      events,
      owner[key] !== original,
      owner[key].signal.aborted
    ];
  }
  function managerAbort(owner: any, prefix: string) {
    const controller = owner.abortController;
    controller.abort("cancel import");
    result[prefix + "abortController"] = [
      controller.signal.aborted,
      controller.signal.reason
    ];
    owner.abort();
    result[prefix + "abort"] = cancellation(owner, "abortController");
  }
  managerAbort(manager, "LoadingManager.instance.");
  managerAbort(defaults, "DefaultLoadingManager.");
  result["FileLoader.prototype.abort"] = cancellation(file, "_abortController");
  result["ImageBitmapLoader.prototype.abort"] = cancellation(
    bitmap,
    "_abortController"
  );
  const baseLoader: any = loader;
  let calls = 0;
  result["Loader.prototype.load"] = [
    baseLoader.load("unused", () => {
      calls++;
    }) === undefined,
    calls
  ];
  result["Loader.prototype.parse"] = baseLoader.parse({ id: 2 }) === undefined;
  result["Loader.prototype.abort"] = [
    baseLoader.abort() === loader,
    baseLoader.manager === defaults
  ];
  const importer: any = reader;
  const profile: any = new THREE.Shape();
  profile.moveTo(2, 1);
  profile.lineTo(3, 5);
  profile.lineTo(-1, 2);
  profile.closePath();
  const paths = importer.parseShapes([profile.toJSON()]);
  result["ObjectLoader.prototype.parseShapes"] = [
    Object.keys(paths).length,
    paths[profile.uuid] !== profile,
    paths[profile.uuid].getPoints().map((p: any) => p.toArray())
  ];
  const rootRig = new THREE.Group(),
    joint: any = new THREE.Bone(),
    tip: any = new THREE.Bone();
  rootRig.add(joint);
  joint.add(tip);
  const rigData = {
    uuid: "rig",
    bones: [tip.uuid, joint.uuid],
    boneInverses: [
      new THREE.Matrix4().makeTranslation(4, 2, 1).toArray(),
      new THREE.Matrix4().makeScale(1, 2, 3).toArray()
    ]
  };
  const boneMap: any = {};
  boneMap[tip.uuid] = tip;
  boneMap[joint.uuid] = joint;
  const restoredRig: any = new THREE.Skeleton();
  result["Skeleton.prototype.fromJSON"] = [
    restoredRig.fromJSON(rigData, boneMap) === restoredRig,
    restoredRig.uuid,
    restoredRig.bones[0] === tip,
    restoredRig.boneInverses[1].toArray(),
    restoredRig.boneMatrices.length
  ];
  const rigs = importer.parseSkeletons([rigData], rootRig);
  result["ObjectLoader.prototype.parseSkeletons"] = [
    Object.keys(rigs),
    rigs.rig.bones[1] === joint,
    rigs.rig.bones[0] === tip,
    rigs.rig.boneInverses[0].toArray()
  ];
  const skin: any = new THREE.SkinnedMesh(
    new THREE.BufferGeometry(),
    new THREE.MeshBasicMaterial()
  );
  skin.skeleton = "rig";
  skin.bindMatrix.makeTranslation(3, 2, 1);
  rootRig.add(skin);
  importer.bindSkeletons(rootRig, rigs);
  result["ObjectLoader.prototype.bindSkeletons"] = [
    skin.skeleton === rigs.rig,
    skin.bindMatrixInverse.toArray().map((n: number) => n + 0)
  ];
  const spotTarget: any = new THREE.SpotLight(),
    sunTarget: any = new THREE.DirectionalLight();
  spotTarget.target = tip.uuid;
  sunTarget.target = "absent";
  rootRig.add(spotTarget, sunTarget);
  importer.bindLightTargets(rootRig);
  result["ObjectLoader.prototype.bindLightTargets"] = [
    spotTarget.target === tip,
    sunTarget.target.isObject3D,
    sunTarget.target.parent === null
  ];
  return result;
}
