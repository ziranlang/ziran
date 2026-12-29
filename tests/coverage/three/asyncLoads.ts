import { THREE } from "./reference.ts";

export async function asyncLoads() {
  const result: any = {};
  const cache = THREE.Cache;
  cache.enabled = true;
  const scene = {
    metadata: { type: "Object" },
    object: {
      uuid: "stage",
      type: "Group",
      position: [2, 3, 4],
      children: [{ uuid: "leaf", type: "Object3D", name: "child" }]
    }
  };
  const geometry = {
    data: {
      attributes: {
        position: { type: "Float32Array", itemSize: 3, array: [3, 4, 5, 6, 7, 8] }
      }
    }
  };
  const clips = [
    {
      name: "jump",
      duration: -1,
      tracks: [{ type: "number", name: ".position[y]", times: [0, 2], values: [1, 7] }]
    }
  ];
  cache.add("file:assets/stage.json", JSON.stringify(scene));
  cache.add("file:assets/edge", JSON.stringify(geometry));
  cache.add("file:assets/clip", JSON.stringify(clips));
  cache.add(
    "file:assets/mat",
    JSON.stringify({ type: "MeshPhongMaterial", name: "stone", shininess: 17 })
  );
  cache.add("file:assets/invalid", "{bad");
  const bytes = [128, 160, 64, 0];
  cache.add("file:assets/data", bytes);
  function load(loader: any, key: string) {
    let immediate = true;
    let returned: any;
    return new Promise<any>((resolve, reject) => {
      loader.setPath("assets/");
      returned = loader.load(
        key,
        (value: any, extra: any) =>
          resolve({
            value,
            extra,
            immediate,
            same: returned === value,
            empty: returned === undefined
          }),
        undefined,
        reject
      );
      immediate = false;
    });
  }
  const anim = await load(new THREE.AnimationLoader(), "clip");
  result["AnimationLoader.prototype.load"] = [
    anim.immediate,
    anim.empty,
    anim.value[0].duration,
    anim.value[0].tracks[0].createInterpolant().evaluate(1)[0]
  ];
  const mesh = await load(new THREE.BufferGeometryLoader(), "edge");
  result["BufferGeometryLoader.prototype.load"] = [
    mesh.immediate,
    mesh.empty,
    mesh.value.getAttribute("position").getY(1)
  ];
  const paint = await load(new THREE.MaterialLoader(), "mat");
  result["MaterialLoader.prototype.load"] = [
    paint.empty,
    paint.value.type,
    paint.value.name,
    paint.value.shininess
  ];
  const reader = new THREE.ObjectLoader();
  const stage = await load(reader, "stage.json");
  result["ObjectLoader.prototype.load"] = [
    stage.immediate,
    stage.empty,
    stage.value.position.toArray(),
    stage.value.children[0].name,
    reader.resourcePath
  ];
  const raw: any = new THREE.DataTextureLoader();
  raw.parse = (data: any) => ({
    width: 2,
    height: 2,
    data,
    wrapS: 1000,
    flipY: true,
    format: 1028,
    type: 1009,
    anisotropy: 2
  });
  const tile = await load(raw, "data");
  result["DataTextureLoader.prototype.load"] = [
    tile.same,
    tile.immediate,
    tile.value.image.data === tile.extra.data,
    tile.value.image.data[1],
    tile.value.image.height,
    tile.value.flipY,
    tile.value.format,
    tile.value.wrapS,
    tile.value.magFilter,
    tile.value.version
  ];
  const packed: any = new THREE.CompressedTextureLoader();
  packed.parse = (data: any, include: boolean) => ({
    width: 4,
    height: 4,
    format: 33776,
    mipmapCount: 1,
    mipmaps: include ? [{ data, width: 4, height: 4 }] : []
  });
  const mip = await load(packed, "data");
  result["CompressedTextureLoader.prototype.load"] = [
    mip.same,
    mip.immediate,
    mip.value.mipmaps[0].data[2],
    mip.value.image.width,
    mip.value.minFilter,
    mip.value.format,
    mip.value.version
  ];
  // A mono unsigned PCM host exercises the public decoder boundary. Decoding
  // consumes the input, so the cached bytes must remain available for reuse.
  const audioAPI: any = THREE.AudioContext;
  audioAPI.setContext({
    decodeAudioData: (input: number[], done: any) => {
      const samples = input.map((v: number) => (v - 128) / 128);
      input[0] = 0;
      const buffer = { length: samples.length, getChannelData: () => samples };
      done(buffer);
      return Promise.resolve(buffer);
    }
  });
  const track = await load(new THREE.AudioLoader(), "data");
  result["AudioLoader.prototype.load"] = [
    track.empty,
    track.immediate,
    track.value.length,
    track.value.getChannelData(0),
    bytes[0]
  ];
  const generic = new THREE.AnimationLoader();
  generic.setPath("assets/");
  const loaded = await generic.loadAsync("clip");
  let rejected = false;
  try {
    await generic.loadAsync("invalid");
  } catch {
    rejected = true;
  }
  result["Loader.prototype.loadAsync"] = [loaded[0].name, loaded[0].duration, rejected];
  const other = new THREE.ObjectLoader();
  const root = await other.loadAsync("assets/stage.json");
  result["ObjectLoader.prototype.loadAsync"] = [
    root.uuid,
    root.children[0].parent === root,
    other.resourcePath
  ];
  const restored = await other.parseAsync(scene);
  result["ObjectLoader.prototype.parseAsync"] = [
    restored !== root,
    restored.position.toArray(),
    restored.children[0].uuid
  ];
  const images: any = await (other as any).parseImagesAsync([
    { uuid: "mask", url: { width: 2, height: 1, type: "Uint8Array", data: [-1, 256] } }
  ]);
  result["ObjectLoader.prototype.parseImagesAsync"] = [
    images.mask.isSource,
    images.mask.data.width,
    images.mask.data.data[0],
    images.mask.data.data[1]
  ];
  cache.clear();
  cache.enabled = false;
  return result;
}
